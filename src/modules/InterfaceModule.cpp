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
}

InterfaceModule* InterfaceModule::self_ = nullptr;

void InterfaceModule::init_quest_banner()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::QuestBanner]);
    rt::install_hook(target, &InterfaceModule::on_quest_banner, &quest_trampoline_, state_.log, "QuestBanner");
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
    auto* image_base = reinterpret_cast<uint8_t*>(state_.image.base());
    void* static_block = managed::read_pointer(
        image_base, state_.config.offsets[contract::Slot::EntryConfigStaticBlock]);
    void* config_object = managed::read_pointer(
        static_block, state_.config.offsets[contract::Slot::EntryConfigStaticField]);
    void* list = managed::read_pointer(
        config_object, state_.config.offsets[contract::Slot::EntryConfigListOffset]);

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

    if (!module->state_.config.hide_quest_banner || !module->state_.bridge.fn_set_active)
        return;

    if (module->state_.config.global_server)
    {
        void* banner = module->state_.bridge.find_node(client::data::kQuestBannerPath);
        if (banner)
            module->state_.bridge.set_node_active(banner, false);
        return;
    }

    void* page = managed::read_pointer(self, 0x2C0);
    if (!page)
        return;
    void* banner = managed::read_pointer(page, 0xC8);
    if (banner)
        module->state_.bridge.set_node_active(banner, false);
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

    if (module->map_trampoline_)
        return rt::call_original<MapCheckFn>(module->map_trampoline_, self);
    return false;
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
