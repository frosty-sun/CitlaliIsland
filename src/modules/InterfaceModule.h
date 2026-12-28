#pragma once

namespace citlali::mod
{
void trace_quest_banner(const ModuleState& state, const char* format, ...);

class InterfaceModule
{
public:
    explicit InterfaceModule(ModuleState& state) : state_(state) {}

    void init_quest_banner();
    void init_profile_page();
    void init_clock_speed();
    void init_weak_map();
    void init_legacy_paimon();

    void hide_uid_watermark();
    void tick_quest_banner();

private:
    static void __fastcall on_quest_banner(void* self);
    static void __fastcall on_profile_page(void* self);
    static void __fastcall on_clock_confirm(void* self);
    static bool __fastcall on_check_map(void* self);
    static void __fastcall on_paimon_config(void* self);

    void force_hide(void* object);
    void hide_profile_fields();
    void apply_legacy_paimon_entries();

    ModuleState& state_;
    void* quest_trampoline_ = nullptr;
    void* profile_trampoline_ = nullptr;
    void* clock_trampoline_ = nullptr;
    void* map_trampoline_ = nullptr;
    void* paimon_config_trampoline_ = nullptr;
    void* close_clock_page_fn_ = nullptr;
    void* quest_controller_ = nullptr;
    ULONGLONG quest_banner_deadline_ = 0;
    ULONGLONG last_quest_path_check_ = 0;
    ULONGLONG last_quest_banner_log_ = 0;
    ULONGLONG last_idle_poll_ = 0;
    bool quest_banner_logged_ = false;
    static InterfaceModule* self_;
};
}
