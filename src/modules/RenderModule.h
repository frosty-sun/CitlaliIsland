#pragma once

#define CITLALI_DAMAGE_CALL_ARGS \
    void* self, int type, int damage_type, int show_type, float damage, \
    void* text, void* world_pos, void* attackee, int reaction, \
    bool show_critical, float scale, bool self_hit, bool critical, \
    float duration, const void* method

namespace citlali::mod
{
class RenderModule
{
public:
    explicit RenderModule(ModuleState& state) : state_(state) {}

    void init_fps();
    void init_grass();
    void init_damage_text();

    void tick_fps();

private:
    static int __fastcall on_get_fps();
    static void __fastcall on_set_active(void* object, bool active);
    static void __fastcall on_damage_text(CITLALI_DAMAGE_CALL_ARGS);

    ModuleState& state_;
    void* fps_trampoline_ = nullptr;
    void* active_trampoline_ = nullptr;
    void* damage_trampoline_ = nullptr;
    bool last_guarded_ = false;
    ULONGLONG last_banner_hint_log_ = 0;
    static RenderModule* self_;
};
}
