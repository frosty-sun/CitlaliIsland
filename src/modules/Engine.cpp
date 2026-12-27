#include "plugin.h"

namespace citlali::mod
{
namespace
{
using FovFn = void (*)(void*, float);
using UidFn = void (*)(void*, uint32_t);
using UpdateFn = void (*)(void*);
using WatermarkFn = void (*)(void*, void*, bool);
}

Engine* Engine::self_ = nullptr;

Engine::Engine(
    contract::SharedConfig& config,
    const rt::GameImage& image,
    const rt::RuntimeLog& log,
    rt::WindowRouter& window,
    rt::PadDetector& pad,
    rt::SceneGuard& scene,
    client::GameBridge& bridge)
    : state_{ config, image, log, window, pad, scene, bridge }
    , camera_(state_)
    , render_(state_)
    , interface_(state_)
    , gameplay_(state_)
    , companion_(state_)
    , input_(state_)
    , autopickup_(state_)
{
    window.set_callbacks(rt::WindowRouter::Callbacks{
        this,
        [](void* context)
        {
            static_cast<Engine*>(context)->state_.craft_pending.store(true);
        },
        [](void* context)
        {
            static_cast<Engine*>(context)->state_.artifact_lock_pending.store(true);
        },
        [](void* context, UINT message, WPARAM wparam, LPARAM lparam)
        {
            static_cast<Engine*>(context)->state_.pad.on_window_message(message, wparam, lparam);
        },
        [](void* context, managed::InputDevice device)
        {
            static_cast<Engine*>(context)->state_.bridge.select_device(device);
        },
    });
    window.pair_pad(&state_.pad);
}

void Engine::initialize()
{
    self_ = this;

    if (state_.config.enable_enhancements)
    {
        camera_.init_perspective();
        camera_.init_dive();
        camera_.init_camera_move();
        render_.init_fps();
        render_.init_grass();
        render_.init_damage_text();
        interface_.init_quest_banner();
        interface_.init_profile_page();
        interface_.init_clock_speed();
        interface_.init_weak_map();
        interface_.init_legacy_paimon();
        gameplay_.init_resin_filter();
        gameplay_.init_fast_dialog();
        gameplay_.init_team_progress();
        companion_.init();
        gameplay_.init_combine();
        gameplay_.init_catherine();
        install_master_hooks();
    }

    autopickup_.init();
}

void Engine::install_master_hooks()
{
    auto install = [this](contract::Slot slot, void* detour, void** trampoline, const char* tag)
    {
        const DWORD rva = state_.config.offsets[slot];
        if (rva == 0)
            return;
        void* target = state_.image.at(rva);
        if (!target)
            return;
        const MH_STATUS status = MH_CreateHook(target, detour, trampoline);
        if (status != MH_OK)
            state_.log.format("[Hook] %s install failed: %d", tag, static_cast<int>(status));
    };

    install(contract::Slot::SetFov, reinterpret_cast<void*>(&Engine::fov_hook), &fov_trampoline_, "SetFov");
    install(contract::Slot::SetUid, reinterpret_cast<void*>(&Engine::uid_hook), &uid_trampoline_, "SetUid");
    install(contract::Slot::GameUpdate, reinterpret_cast<void*>(&Engine::update_hook), &update_trampoline_, "GameUpdate");
    install(contract::Slot::SetWaterMaskUID, reinterpret_cast<void*>(&Engine::watermark_hook), &watermark_trampoline_, "SetWaterMaskUID");
}

void Engine::dispatch()
{
    camera_.tick_dive();
    camera_.tick_fog();
    render_.tick_fps();
    gameplay_.tick_fast_dialog();
    companion_.tick();
    input_.tick_touch();
    input_.tick_pad_switch();
    gameplay_.tick_combine();
    gameplay_.tick_artifact_lock();
}

void Engine::hide_watermark()
{
    interface_.hide_uid_watermark();
}

void __fastcall Engine::fov_hook(void* self, float fov)
{
    Engine* engine = self_;
    if (!engine)
        return;

    engine->state_.update_seen = true;
    engine->dispatch();

    if (fov > 30.0f && engine->state_.config.fov_override && !engine->state_.scene.guarded())
        fov = engine->state_.config.fov_value;

    if (engine->fov_trampoline_)
        rt::call_original<FovFn>(engine->fov_trampoline_, self, fov);
}

void __fastcall Engine::uid_hook(void* self, uint32_t uid)
{
    Engine* engine = self_;
    if (!engine)
        return;

    engine->state_.config.uid = uid;
    if (engine->uid_trampoline_)
        rt::call_original<UidFn>(engine->uid_trampoline_, self, uid);
}

void __fastcall Engine::update_hook(void* self)
{
    Engine* engine = self_;
    if (!engine)
        return;

    if (engine->state_.window.handle() == nullptr)
        engine->state_.window.ensure_installed();

    if (engine->update_trampoline_)
        rt::call_original<UpdateFn>(engine->update_trampoline_, self);
}

void __fastcall Engine::watermark_hook(void* self, void* text, bool flag)
{
    Engine* engine = self_;
    if (!engine)
        return;

    engine->state_.scene.update(text);

    if (engine->watermark_trampoline_)
        rt::call_original<WatermarkFn>(engine->watermark_trampoline_, self, text, flag);

    engine->hide_watermark();
}
}
