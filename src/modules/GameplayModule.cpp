#include "plugin.h"

namespace citlali::mod
{
namespace
{
using ResinSetupFn = void (*)(void*);
using CanEnterFn = bool (*)();
using OpenTeamFn = void (*)();
using OpenTeamAdvancedFn = void (*)(bool);
using CombineEntryFn = void (*)(void*);
using CombinePartnerFn = bool (*)(void*, void*, void*, void*, void*, const void*);
using CatherineEntryFn = void (*)(void*);
using CatherineDailyFn = bool (*)(void*, int32_t, const void*);
using CatherineDialogFn = bool (*)(void*, int32_t);
using CatherineCtorFn = void (*)(void*, void*);
using ExplorationFn = bool (*)(void*, void*);

struct RedirectFlag
{
    bool& flag;
    explicit RedirectFlag(bool& value) noexcept : flag(value) { flag = true; }
    ~RedirectFlag() { flag = false; }
};
}

GameplayModule* GameplayModule::self_ = nullptr;

void GameplayModule::init_resin_filter()
{
    self_ = this;
    if (state_.config.offsets[contract::Slot::SetupResinList] == 0
        || state_.config.offsets[contract::Slot::ResinList] == 0)
    {
        return;
    }

    void* target = state_.image.at(state_.config.offsets[contract::Slot::SetupResinList]);
    rt::install_hook(target, &GameplayModule::on_resin_setup, &resin_trampoline_, state_.log, "SetupResinList");
}

void GameplayModule::init_fast_dialog()
{
    const DWORD rva = state_.config.offsets[contract::Slot::FastSkipTalk];
    if (rva == 0)
        return;

    void* site = state_.image.at(rva);
    if (!site)
        return;

    const auto* code = static_cast<const uint8_t*>(site);
    const std::size_t patch_len = code[0] == 0x76 ? 2 : 6;
    static constexpr uint8_t kNopBytes[] = { 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 };
    dialog_patch_ = rt::make_patch(site, kNopBytes, patch_len);
    dialog_patch_on_ = state_.config.fast_dialog;
    rt::write_patch(dialog_patch_, dialog_patch_on_);
}

void GameplayModule::init_team_progress()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::OpenTeam]);
    rt::install_hook(target, &GameplayModule::on_open_team, &team_trampoline_, state_.log, "OpenTeam");
}

void GameplayModule::init_combine()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::CombineEntry]);
    rt::install_hook(target, &GameplayModule::on_combine_entry, &combine_trampoline_, state_.log, "CombineEntry");
}

void GameplayModule::init_catherine()
{
    self_ = this;
    const contract::OffsetTable& offsets = state_.config.offsets;
    const DWORD entry_rva = offsets[contract::Slot::CatherineEntry];
    const DWORD dialog_rva = offsets[contract::Slot::CatherineOpenDialog];
    const bool shared_entry = entry_rva != 0 && entry_rva == dialog_rva;

    if (shared_entry)
    {
        void* target = state_.image.at(entry_rva);
        rt::install_hook(target, &GameplayModule::on_catherine_daily, &catherine_entry_trampoline_, state_.log, "CatherineDaily");
    }
    else if (entry_rva != 0)
    {
        void* target = state_.image.at(entry_rva);
        rt::install_hook(target, &GameplayModule::on_catherine_entry, &catherine_entry_trampoline_, state_.log, "CatherineEntry");
    }

    const DWORD ctor_rva = offsets[contract::Slot::CatherineDialogCtor];
    if (ctor_rva != 0 && !shared_entry)
    {
        void* target = state_.image.at(ctor_rva);
        rt::install_hook(target, &GameplayModule::on_catherine_ctor, &catherine_ctor_trampoline_, state_.log, "CatherineDialogCtor");
    }
}

void GameplayModule::tick_fast_dialog()
{
    if (!dialog_patch_.ready())
        return;

    const bool next_state = state_.config.fast_dialog;
    if (next_state == dialog_patch_on_)
        return;

    dialog_patch_on_ = next_state;
    rt::write_patch(dialog_patch_, next_state);
}

void GameplayModule::tick_combine()
{
    if (state_.craft_pending.exchange(false))
        open_craft(true);
}

bool GameplayModule::open_craft(bool require_can_enter)
{
    if (require_can_enter)
    {
        if (!state_.bridge.fn_can_enter)
            return false;
        if (!rt::call_fn<CanEnterFn>(state_.bridge.fn_can_enter))
            return false;
    }

    if (!state_.bridge.fn_find_string || !state_.bridge.fn_craft_partner)
        return false;

    void* page_name = state_.bridge.intern_text(client::data::kCraftPage);
    if (!page_name)
        return false;

    return rt::call_fn<CombinePartnerFn>(
        state_.bridge.fn_craft_partner,
        page_name, nullptr, nullptr, nullptr, nullptr, nullptr);
}

bool GameplayModule::can_redirect() const noexcept
{
    return !redirecting_ && state_.blocked(state_.config.route_catherine);
}

bool GameplayModule::next_call_is_odd() noexcept
{
    ++call_counter_;
    return (call_counter_ & 1u) != 0u;
}

void GameplayModule::forward_catherine_entry(void* self)
{
    if (catherine_entry_trampoline_)
        rt::call_original<CatherineEntryFn>(catherine_entry_trampoline_, self);
}

bool GameplayModule::open_catherine_dialog()
{
    if (!dialog_system_)
    {
        return false;
    }

    void* function = state_.bridge.fn_catherine_dialog;
    if (!function)
        return false;

    __try
    {
        rt::call_fn<CatherineDialogFn>(function, dialog_system_, 0);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool GameplayModule::open_exploration_page()
{
    void* function = state_.bridge.fn_exploration;
    if (!function || !state_.bridge.fn_find_string)
        return false;

    void* page_id = state_.bridge.intern_text(client::data::kExplorationPage);
    if (!page_id)
        return false;

    __try
    {
        return rt::call_fn<ExplorationFn>(function, nullptr, page_id);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

void GameplayModule::capture_dialog_system(void* self)
{
    if (!self || dialog_system_)
        return;
    dialog_system_ = self;
}

void __fastcall GameplayModule::on_resin_setup(void* self)
{
    GameplayModule* module = self_;
    if (!module)
        return;

    if (module->resin_trampoline_)
        rt::call_original<ResinSetupFn>(module->resin_trampoline_, self);

    void* list = managed::read_pointer(
        self, module->state_.config.offsets[contract::Slot::ResinList]);
    if (!list)
        return;

    struct ResinRule
    {
        uint32_t id;
        BOOL keep;
    };
    const contract::SharedConfig& config = module->state_.config;
    const ResinRule rules[] = {
        { 106, config.keep_resin_106 },
        { 201, config.keep_resin_201 },
        { 107009, config.keep_resin_107009 },
        { 107012, config.keep_resin_107012 },
        { 220007, config.keep_resin_220007 },
    };

    managed::remove_from_list<uint64_t>(list, [&rules](uint64_t item)
    {
        const uint32_t high = static_cast<uint32_t>(item >> 32);
        const uint32_t low = static_cast<uint32_t>(item);
        for (const ResinRule& rule : rules)
        {
            if (!rule.keep && (high == rule.id || low == rule.id))
                return true;
        }
        return false;
    });
}

void __fastcall GameplayModule::on_open_team()
{
    GameplayModule* module = self_;
    if (!module)
        return;

    const bool can_try_skip = module->state_.blocked(module->state_.config.skip_team_progress)
        && module->state_.bridge.fn_can_enter
        && module->state_.bridge.fn_team_advanced;
    if (can_try_skip && rt::call_fn<CanEnterFn>(module->state_.bridge.fn_can_enter))
    {
        rt::call_fn<OpenTeamAdvancedFn>(module->state_.bridge.fn_team_advanced, false);
        return;
    }

    if (module->team_trampoline_)
        rt::call_original<OpenTeamFn>(module->team_trampoline_);
}

void __fastcall GameplayModule::on_combine_entry(void* self)
{
    GameplayModule* module = self_;
    if (!module)
        return;

    const bool redirected = module->state_.blocked(module->state_.config.route_combine)
        && module->open_craft(false);
    if (redirected)
        return;

    if (module->combine_trampoline_)
        rt::call_original<CombineEntryFn>(module->combine_trampoline_, self);
}

bool __fastcall GameplayModule::on_catherine_daily(void* self, int32_t index, const void* method)
{
    GameplayModule* module = self_;
    if (!module || !module->catherine_entry_trampoline_)
        return false;

    if (module->can_redirect())
    {
        const bool odd = module->next_call_is_odd();
        if (!odd)
        {
            RedirectFlag scope(module->redirecting_);
            if (module->open_exploration_page())
                return false;
        }
    }

    return rt::call_original<CatherineDailyFn>(
        module->catherine_entry_trampoline_, self, index, method);
}

void __fastcall GameplayModule::on_catherine_entry(void* self)
{
    GameplayModule* module = self_;
    if (!module)
        return;

    const bool odd = module->next_call_is_odd();
    if (module->can_redirect())
    {
        RedirectFlag scope(module->redirecting_);
        const bool handled = odd ? module->open_catherine_dialog() : module->open_exploration_page();
        if (handled)
            return;
    }

    module->forward_catherine_entry(self);
}

void __fastcall GameplayModule::on_catherine_ctor(void* self, void* method)
{
    GameplayModule* module = self_;
    if (!module)
        return;

    module->capture_dialog_system(self);
    if (module->catherine_ctor_trampoline_)
        rt::call_original<CatherineCtorFn>(module->catherine_ctor_trampoline_, self, method);
}
}
