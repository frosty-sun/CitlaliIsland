#include "plugin.h"

namespace citlali::mod
{
namespace
{
using BannerFn = void (*)(void*);
using ProfileFn = void (*)(void*);
using ClockConfirmFn = void (*)(void*);
using ButtonFn = void (*)(void*);
using MapCheckFn = bool (*)(void*);
using PaimonConfigFn = void (*)(void*);
using SetActiveFn = void (*)(void*, bool);

bool readable_pointer(const void* pointer) noexcept
{
    if (!pointer)
        return false;

    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(pointer, &info, sizeof(info)) == 0)
        return false;
    if (info.State != MEM_COMMIT)
        return false;
    return (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) == 0;
}

void* try_find_node(const client::GameBridge& bridge, const char* path)
{
    __try
    {
        return bridge.find_node(path);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}

bool try_node_active(const client::GameBridge& bridge, void* node)
{
    __try
    {
        return bridge.node_active(node);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

void try_set_inactive(const client::GameBridge& bridge, void* node)
{
    __try
    {
        bridge.set_node_active(node, false);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}
}

InterfaceModule* InterfaceModule::self_ = nullptr;

void trace_quest_banner(const ModuleState& state, const char* format, ...)
{
    if (!state.config.verbose_log)
        return;

    char message[256];
    va_list args;
    va_start(args, format);
    std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);

    state.log.format("[QuestBanner] %s", message);

    char temp[MAX_PATH]{};
    const DWORD length = GetTempPathA(MAX_PATH, temp);
    if (length == 0 || length >= MAX_PATH)
        return;
    std::string path(temp);
    path += "citlali-island-banner.log";
    FILE* file = nullptr;
    if (fopen_s(&file, path.c_str(), "a") != 0 || !file)
        return;
    SYSTEMTIME time{};
    GetLocalTime(&time);
    std::fprintf(file, "[%02u:%02u:%02u.%03u] %s\n",
        static_cast<unsigned>(time.wHour),
        static_cast<unsigned>(time.wMinute),
        static_cast<unsigned>(time.wSecond),
        static_cast<unsigned>(time.wMilliseconds),
        message);
    std::fclose(file);
}

void InterfaceModule::init_quest_banner()
{
    self_ = this;
    const DWORD rva = state_.config.offsets[contract::Slot::QuestBanner];
    void* target = state_.image.at(rva);
    MH_STATUS status = MH_ERROR_NOT_INITIALIZED;
    if (target)
    {
        status = MH_CreateHook(
            target,
            reinterpret_cast<void*>(&InterfaceModule::on_quest_banner),
            &quest_trampoline_);
    }
    trace_quest_banner(state_,
        "init rva=0x%lX target=%p status=%d trampoline=%p",
        rva,
        target,
        static_cast<int>(status),
        quest_trampoline_);
}

void InterfaceModule::init_profile_page()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::SetupPlayerProfilePage]);
    rt::install_hook(target, &InterfaceModule::on_profile_page, &profile_trampoline_, state_.log, "SetupPlayerProfilePage");
}

void InterfaceModule::init_clock_speed()
{
    self_ = this;
    if (const void* found = rt::Signature(client::sig::text(client::sig::Id::ClockClosePage)).search(state_.image))
        close_clock_page_fn_ = const_cast<void*>(found);

    void* target = state_.image.at(state_.config.offsets[contract::Slot::InLevelClockPageOk]);
    rt::install_hook(target, &InterfaceModule::on_clock_confirm, &clock_trampoline_, state_.log, "InLevelClockPageOk");
}

void InterfaceModule::init_weak_map()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::CheckCanOpenMap]);
    rt::install_hook(target, &InterfaceModule::on_check_map, &map_trampoline_, state_.log, "CheckCanOpenMap");
}

void InterfaceModule::init_legacy_paimon()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::SetupPaimonConfig]);
    rt::install_hook(target, &InterfaceModule::on_paimon_config, &paimon_config_trampoline_, state_.log, "SetupPaimonConfig");
}

void InterfaceModule::force_hide(void* object)
{
    if (!object || !state_.bridge.fn_set_active)
        return;

    __try
    {
        rt::call_fn<SetActiveFn>(state_.bridge.fn_set_active, object, false);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

void InterfaceModule::hide_uid_watermark()
{
    if (!state_.config.hide_profile_details)
        return;
    force_hide(state_.bridge.find_node(client::data::kWatermarkUidPath));
}

void InterfaceModule::hide_profile_fields()
{
    if (!state_.config.hide_profile_details)
        return;

    force_hide(state_.bridge.find_node(client::data::kProfileUidPath));
    force_hide(state_.bridge.find_node(client::data::kProfileNamePath));
    force_hide(state_.bridge.find_node(client::data::kProfileBirthdayPath));
}

void InterfaceModule::apply_legacy_paimon_entries()
{
    const contract::OffsetTable& offsets = state_.config.offsets;
    if (offsets[contract::Slot::EntryConfigStaticBlock] == 0
        || offsets[contract::Slot::EntryConfigStaticField] == 0
        || offsets[contract::Slot::EntryConfigListOffset] == 0)
    {
        return;
    }

    auto* image_base = reinterpret_cast<uint8_t*>(state_.image.base());
    void* static_block = managed::read_pointer(
        image_base, offsets[contract::Slot::EntryConfigStaticBlock]);
    void* config_object = managed::read_pointer(
        static_block, offsets[contract::Slot::EntryConfigStaticField]);
    void* list = managed::read_pointer(
        config_object, offsets[contract::Slot::EntryConfigListOffset]);

    void* array = managed::list_array(list);
    const int count = managed::list_size(list);
    uint8_t* elements = managed::array_payload(array);
    const int32_t target_list = state_.config.legacy_paimon_menu
        ? managed::kTeyvatListUgcFold
        : managed::kTeyvatListMain;

    for (int index = 0; index < count; ++index)
    {
        uint8_t* entry = elements + static_cast<std::size_t>(index) * managed::kPaimonEntrySize;
        const int32_t entry_type = managed::read_value<int32_t>(entry + managed::kPaimonEntryTypeOffset);
        if (entry_type != managed::kPaimonEntryBeyondMall
            && entry_type != managed::kPaimonEntryBeyondRecommended)
        {
            continue;
        }
        managed::write_value<int32_t>(entry + managed::kPaimonTeyvatFieldOffset, target_list);
    }
}

void __fastcall InterfaceModule::on_quest_banner(void* self)
{
    InterfaceModule* module = self_;
    if (!module)
        return;

    if (module->quest_trampoline_)
        rt::call_original<BannerFn>(module->quest_trampoline_, self);

    const ULONGLONG now = GetTickCount64();
    if (now >= module->quest_banner_deadline_)
        module->quest_banner_logged_ = false;
    module->quest_controller_ = self;
    module->quest_banner_deadline_ = now + 5000;
    module->last_quest_path_check_ = 0;
    trace_quest_banner(module->state_, "hook fired self=%p", self);
    module->tick_quest_banner();
}

void InterfaceModule::tick_quest_banner()
{
    if (!state_.config.hide_quest_banner)
        return;

    const bool nudged = state_.banner_hide_request.exchange(false);
    const ULONGLONG now = GetTickCount64();
    if (nudged)
    {
        // SetActive 钩子发现地图/横幅相关对象被激活，立即触发一次路径查找与隐藏。
        if (quest_banner_deadline_ == 0)
            quest_banner_logged_ = false;
        quest_banner_deadline_ = now + 2500;
        last_quest_path_check_ = 0;
    }

    if (quest_banner_deadline_ != 0 && now >= quest_banner_deadline_)
    {
        quest_controller_ = nullptr;
        quest_banner_deadline_ = 0;
    }

    // 没有收到地图钩子事件时，低频轮询场景路径作为兜底，不依赖任何 Hook。
    if (quest_banner_deadline_ == 0)
    {
        if (now - last_idle_poll_ < 500)
            return;
        last_idle_poll_ = now;

        void* polled = nullptr;
        if (state_.bridge.fn_find_string && state_.bridge.fn_find_node)
            polled = try_find_node(state_.bridge, client::data::kQuestBannerPath);

        if (!polled || !readable_pointer(polled))
        {
            if (now - last_quest_banner_log_ >= 5000)
            {
                last_quest_banner_log_ = now;
                trace_quest_banner(state_,
                    "poll none find=%p/%p set_active=%p",
                    state_.bridge.fn_find_string,
                    state_.bridge.fn_find_node,
                    state_.bridge.fn_set_active);
            }
            return;
        }

        const ULONGLONG extended = now + 2500;
        if (quest_banner_deadline_ < extended)
            quest_banner_deadline_ = extended;
        const int active = try_node_active(state_.bridge, polled) ? 1 : 0;
        if (active)
            try_set_inactive(state_.bridge, polled);
        last_quest_banner_log_ = now;
        quest_banner_logged_ = true;
        trace_quest_banner(state_, "poll path=%p active=%d", polled, active);
        return;
    }

    void* page = nullptr;
    void* chain_banner = nullptr;

    if (!state_.config.global_server && quest_controller_ && readable_pointer(quest_controller_))
    {
        // CN 7.3: 地图控制器 +0x2C0 -> MonoInLevelMapPage，页对象 +0xC8 -> _questBannerGroup。
        __try
        {
            page = *reinterpret_cast<void* const*>(
                static_cast<const uint8_t*>(quest_controller_) + 0x2C0);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            page = nullptr;
        }

        if (page && readable_pointer(page))
        {
            __try
            {
                chain_banner = *reinterpret_cast<void* const*>(
                    static_cast<const uint8_t*>(page) + 0xC8);
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                chain_banner = nullptr;
            }
        }
    }

    void* banner = chain_banner;
    if (banner && !readable_pointer(banner))
        banner = nullptr;

    void* path_banner = nullptr;
    const ULONGLONG path_interval = banner ? 1000 : 200;
    if (now - last_quest_path_check_ >= path_interval)
    {
        last_quest_path_check_ = now;
        if (state_.bridge.fn_find_string && state_.bridge.fn_find_node)
        {
            path_banner = try_find_node(state_.bridge, client::data::kQuestBannerPath);
            if ((!banner || !readable_pointer(banner))
                && path_banner
                && readable_pointer(path_banner))
            {
                banner = path_banner;
            }
        }
    }

    int active = 0;
    if (banner && readable_pointer(banner))
    {
        active = try_node_active(state_.bridge, banner) ? 1 : 0;
        if (active)
            try_set_inactive(state_.bridge, banner);
    }

    // 只要场景里还能按路径找到横幅节点，就延长隐藏窗口，覆盖整个地图打开期间。
    if (path_banner && readable_pointer(path_banner))
    {
        const ULONGLONG extended = now + 1500;
        if (quest_banner_deadline_ < extended)
            quest_banner_deadline_ = extended;
    }

    if (!quest_banner_logged_ || now - last_quest_banner_log_ >= 1000)
    {
        quest_banner_logged_ = true;
        last_quest_banner_log_ = now;
        trace_quest_banner(state_,
            "tick page=%p chain=%p path=%p active=%d set_active=%p find=%p/%p",
            page,
            chain_banner,
            path_banner,
            active,
            state_.bridge.fn_set_active,
            state_.bridge.fn_find_string,
            state_.bridge.fn_find_node);
    }
}

void __fastcall InterfaceModule::on_profile_page(void* self)
{
    InterfaceModule* module = self_;
    if (!module)
        return;

    if (module->profile_trampoline_)
        rt::call_original<ProfileFn>(module->profile_trampoline_, self);

    if (module->state_.config.hide_profile_details)
        module->hide_profile_fields();
}

void __fastcall InterfaceModule::on_clock_confirm(void* self)
{
    InterfaceModule* module = self_;
    if (!module)
        return;

    void* original = module->clock_trampoline_;
    if (module->state_.config.fast_clock_skip && module->close_clock_page_fn_)
    {
        if (original)
            rt::call_fn<ClockConfirmFn>(original, self);
        rt::call_fn<ButtonFn>(module->close_clock_page_fn_, self);
        return;
    }

    if (original)
        rt::call_fn<ClockConfirmFn>(original, self);
}

bool __fastcall InterfaceModule::on_check_map(void* self)
{
    InterfaceModule* module = self_;
    if (!module)
        return false;

    if (module->state_.config.block_map_open)
        return false;

    const bool allowed = module->map_trampoline_
        ? rt::call_original<MapCheckFn>(module->map_trampoline_, self)
        : false;

    if (module->state_.config.hide_quest_banner)
    {
        const ULONGLONG now = GetTickCount64();
        if (now >= module->quest_banner_deadline_)
            module->quest_banner_logged_ = false;
        module->quest_banner_deadline_ = now + 5000;
        module->last_quest_path_check_ = 0;
        if (now - module->last_quest_banner_log_ >= 1000)
        {
            module->last_quest_banner_log_ = now;
            trace_quest_banner(module->state_,
                "map-check fired allowed=%d trampoline=%p",
                static_cast<int>(allowed),
                module->map_trampoline_);
        }
    }

    return allowed;
}

void __fastcall InterfaceModule::on_paimon_config(void* self)
{
    InterfaceModule* module = self_;
    if (!module)
        return;

    __try
    {
        module->apply_legacy_paimon_entries();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        module->state_.log.line("LegacyPaimonMenu: patch failed");
    }

    if (module->paimon_config_trampoline_)
        rt::call_original<PaimonConfigFn>(module->paimon_config_trampoline_, self);
}
}
