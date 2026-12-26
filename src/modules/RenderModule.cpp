#include "plugin.h"

namespace citlali::mod
{
namespace
{
using FpsReadFn = int (*)();
using FpsWriteFn = int (*)(int);
using SetActiveFn = void (*)(void*, bool);
using DamageFn = void (*)(CITLALI_DAMAGE_CALL_ARGS);
}

RenderModule* RenderModule::self_ = nullptr;

void RenderModule::init_fps()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::GetFps]);
    rt::install_hook(target, &RenderModule::on_get_fps, &fps_trampoline_, state_.log, "GetFps");
}

void RenderModule::init_grass()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::ObjectActive]);
    rt::install_hook(target, &RenderModule::on_set_active, &active_trampoline_, state_.log, "ObjectActive");
}

void RenderModule::init_damage_text()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::DamageText]);
    rt::install_hook(target, &RenderModule::on_damage_text, &damage_trampoline_, state_.log, "DamageText");
}

void RenderModule::tick_fps()
{
    if (!state_.config.fps_override || !state_.bridge.fn_set_fps)
        return;

    void* write_fps = state_.bridge.fn_set_fps;
    const bool guarded = state_.scene.guarded();
    if (guarded && !last_guarded_)
        state_.log.line("[EnableSetFps] fps was resisted");
    last_guarded_ = guarded;

    if (guarded)
    {
        rt::call_fn<FpsWriteFn>(write_fps, 60);
    }
    else if (state_.config.fps_override)
        rt::call_fn<FpsWriteFn>(write_fps, static_cast<int>(state_.config.target_fps));
}

int __fastcall RenderModule::on_get_fps()
{
    RenderModule* module = self_;
    if (module && module->fps_trampoline_)
    {
        const int value = rt::call_original<FpsReadFn>(module->fps_trampoline_);
        if (value >= 60)
            return 60;
        if (value >= 45)
            return 45;
        if (value >= 30)
            return 30;
        return value;
    }
    return 60;
}

void __fastcall RenderModule::on_set_active(void* object, bool active)
{
    RenderModule* module = self_;
    if (module
        && module->state_.config.hide_grass
        && !module->state_.scene.guarded()
        && active
        && module->state_.bridge.fn_object_name)
    {
        const wchar_t* name = module->state_.bridge.node_name(object);
        if (name && std::wcsstr(name, L"_Grass_") != nullptr)
        {
            for (const wchar_t* prefix : client::data::kGrassTags)
            {
                if (std::wcsstr(name, prefix) != nullptr)
                {
                    module->state_.log.wide(name);
                    return;
                }
            }
        }
    }

    if (module && module->active_trampoline_)
        rt::call_original<SetActiveFn>(module->active_trampoline_, object, active);
}

void __fastcall RenderModule::on_damage_text(CITLALI_DAMAGE_CALL_ARGS)
{
    RenderModule* module = self_;
    if (!module)
        return;

    if (module->state_.blocked(module->state_.config.hide_damage_numbers))
        return;

    if (module->damage_trampoline_)
    {
        rt::call_original<DamageFn>(
            module->damage_trampoline_,
            self, type, damage_type, show_type, damage, text, world_pos, attackee,
            reaction, show_critical, scale, self_hit, critical, duration, method);
    }
}
}
