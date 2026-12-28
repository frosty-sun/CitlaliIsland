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
    contract::SharedHeader& header,
    const rt::GameImage& image,
    const rt::RuntimeLog& log,
    rt::WindowRouter& window,
    rt::PadDetector& pad,
    rt::SceneGuard& scene,
    client::GameBridge& bridge)
    : state_{ config, image, log, window, pad, scene, bridge }
    , header_(header)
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

void Engine::reload_config(bool force)
{
    const DWORD revision = header_.config_revision;
    if (!force && revision == loaded_revision_)
        return;

    contract::SharedConfig next = state_.config;
    std::string error;
    if (!rt::load_plugin_config(header_.config_path, next, error))
    {
        // 记录已见修订号，避免文件缺失时每帧重复报错
        loaded_revision_ = revision;
        state_.log.format("[Config] reload failed: %s", error.c_str());
        return;
    }
    // 宿主运行时状态与偏移表不来自 JSON，保持现状
    next.offsets = state_.config.offsets;
    next.uid = state_.config.uid;
    next.global_server = state_.config.global_server;
    next.host_supplies_offsets = state_.config.host_supplies_offsets;
    state_.config = next;
    loaded_revision_ = revision;
}

void Engine::initialize()
{
    self_ = this;
    reload_config(true);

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
    }

    autopickup_.init();
    install_update_hook();
    if (state_.config.enable_enhancements)
        install_master_hooks();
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
    install(contract::Slot::SetWaterMaskUID, reinterpret_cast<void*>(&Engine::watermark_hook), &watermark_trampoline_, "SetWaterMaskUID");
}

void Engine::install_update_hook()
{
    if (update_trampoline_ != nullptr)
        return;
    const DWORD rva = state_.config.offsets[contract::Slot::GameUpdate];
    if (rva == 0)
        return;
    void* target = state_.image.at(rva);
    if (!target)
        return;
    const MH_STATUS status = MH_CreateHook(
        target, reinterpret_cast<void*>(&Engine::update_hook), &update_trampoline_);
    if (status != MH_OK)
        state_.log.format("[Hook] GameUpdate install failed: %d", static_cast<int>(status));
}

void Engine::dispatch()
{
    camera_.tick_dive();
    camera_.tick_fog();
    render_.tick_fps();
    gameplay_.tick_fast_dialog();
    interface_.tick_quest_banner();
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
    engine->reload_config(false);
    // 若 GameUpdate Hook 已安装，由它负责每帧 dispatch，避免重复执行。
    if (!engine->update_trampoline_)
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
    engine->header_.uid = uid;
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

    // 每帧检查配置修订号，使界面上的修改在游戏运行中即时生效。
    engine->state_.update_seen = true;
    engine->reload_config(false);
    // GameUpdate 特征码存在时作为主帧驱动，部分功能特征码失效也不影响其余功能。
    engine->dispatch();
}

void __fastcall Engine::watermark_hook(void* self, void* text, bool flag)
{
    Engine* engine = self_;
    if (!engine)
        return;

    engine->state_.scene.update(text);

    // 自定义 UID 文本：替换画面右下角水印文字，原文字仍用于场景检测。
    void* display = text;
    const contract::SharedConfig& config = engine->state_.config;
    if (config.enable_custom_uid_text && config.custom_uid_text[0] != 0)
    {
        if (void* custom = engine->state_.bridge.intern_text(config.custom_uid_text))
            display = custom;
    }

    if (engine->watermark_trampoline_)
        rt::call_original<WatermarkFn>(engine->watermark_trampoline_, self, display, flag);

    engine->hide_watermark();
}
}
