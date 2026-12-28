#include "plugin.h"

namespace citlali::mod
{
namespace
{
using FpsReadFn = int (*)();
using FpsWriteFn = int (*)(int);
using SetActiveFn = void (*)(void*, bool);
using DamageFn = void (*)(CITLALI_DAMAGE_CALL_ARGS);

const wchar_t* try_node_name(const client::GameBridge& bridge, void* node)
{
    __try
    {
        return bridge.node_name(node);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}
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
    if (!module)
        return;

    const bool hide_grass = module->state_.config.hide_grass != 0;
    const bool hide_banner = module->state_.config.hide_quest_banner != 0;
    if (active
        && (hide_grass || hide_banner)
        && module->state_.bridge.fn_object_name)
    {
        const wchar_t* name = try_node_name(module->state_.bridge, object);
        if (name)
        {
            if (hide_grass
                && !module->state_.scene.guarded()
                && std::wcsstr(name, L"_Grass_") != nullptr)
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

            if (hide_banner)
            {
                if (std::wcsstr(name, L"QuestBanner") != nullptr)
                {
                    // 先照常激活再立即隐藏：保留游戏自身的启用/禁用回调，同时避免本帧显示。
                    if (module->active_trampoline_)
                    {
                        rt::call_original<SetActiveFn>(module->active_trampoline_, object, true);
                        rt::call_original<SetActiveFn>(module->active_trampoline_, object, false);
                    }
                    module->state_.banner_hide_request.store(true);
                    const ULONGLONG now = GetTickCount64();
                    if (now - module->last_banner_hint_log_ >= 500)
                    {
                        module->last_banner_hint_log_ = now;
                        trace_quest_banner(
                            module->state_,
                            "set-active suppress banner=%p name=%ls",
                            object,
                            name);
                    }
                    return;
                }

                if (std::wcsstr(name, L"InLevelMapPage") != nullptr
                    || std::wcsstr(name, L"GrpPointTips") != nullptr
                    || std::wcsstr(name, L"GrpMap") != nullptr
                    || std::wcsstr(name, L"MapPage") != nullptr)
                {
                    module->state_.banner_hide_request.store(true);
                    const ULONGLONG now = GetTickCount64();
                    if (now - module->last_banner_hint_log_ >= 500)
                    {
                        module->last_banner_hint_log_ = now;
                        trace_quest_banner(module->state_, "set-active hint name=%ls", name);
                    }
                }
            }
        }
    }

    if (module->active_trampoline_)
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
