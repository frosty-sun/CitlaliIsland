#pragma once

namespace citlali::mod
{
class GameplayModule
{
public:
    explicit GameplayModule(ModuleState& state) : state_(state) {}

    void init_resin_filter();
    void init_fast_dialog();
    void init_team_progress();
    void init_combine();
    void init_catherine();

    void tick_fast_dialog();
    void tick_combine();
    void tick_artifact_lock();

private:
    enum class ArtifactClickStage : uint8_t
    {
        None,
        MoveCursor,
        ButtonDown,
        ButtonUp,
    };

    static void __fastcall on_resin_setup(void* self);
    static void __fastcall on_open_team();
    static void __fastcall on_combine_entry(void* self);
    static bool __fastcall on_catherine_daily(void* self, int32_t index, const void* method);
    static void __fastcall on_catherine_entry(void* self);
    static void __fastcall on_catherine_ctor(void* self, void* method);

    bool open_craft(bool require_can_enter);
    bool open_catherine_dialog();
    bool open_exploration_page();
    bool bag_page_active();
    bool find_artifact_lock_button(POINT& screen_point) const;
    bool can_redirect() const noexcept;
    bool next_call_is_odd() noexcept;
    void forward_catherine_entry(void* self);
    void capture_dialog_system(void* self);

    ModuleState& state_;
    void* resin_trampoline_ = nullptr;
    void* team_trampoline_ = nullptr;
    void* combine_trampoline_ = nullptr;
    void* catherine_entry_trampoline_ = nullptr;
    void* catherine_ctor_trampoline_ = nullptr;
    rt::PatchStorage dialog_patch_;
    bool dialog_patch_on_ = false;

    bool redirecting_ = false;
    void* dialog_system_ = nullptr;
    uint32_t call_counter_ = 0;
    ArtifactClickStage artifact_stage_ = ArtifactClickStage::None;
    ULONGLONG artifact_deadline_ = 0;
    POINT artifact_saved_cursor_{};
    static GameplayModule* self_;
};
}
