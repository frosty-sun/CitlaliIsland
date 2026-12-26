#include "plugin.h"

namespace citlali::mod
{
namespace
{
using PerspectiveFn = void (*)(void*, bool);
using DiveFn = void (*)(void*, float);
using FogFn = void (*)(bool);
using CameraMoveFn = bool (*)(void*, void*);
}

CameraModule* CameraModule::self_ = nullptr;

void CameraModule::init_perspective()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::PlayerPerspective]);
    rt::install_hook(target, &CameraModule::on_perspective, &perspective_trampoline_, state_.log, "Perspective");
}

void CameraModule::init_dive()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::PlayerDiveMosaic]);
    if (!target)
        return;

    if (!rt::looks_like_call(target))
    {
        rt::install_hook(target, &CameraModule::on_dive, &dive_trampoline_, state_.log, "DiveMosaic");
        return;
    }

    static constexpr std::uint8_t kReturnZero[] = { 0xB8, 0x00, 0x00, 0x00, 0x00 };
    dive_patch_ = rt::make_patch(target, kReturnZero, sizeof(kReturnZero));
    state_.log.line("[DiveMosaic] call site patched with return zero");
}

void CameraModule::init_camera_move()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::CameraMove]);
    rt::install_hook(target, &CameraModule::on_camera_move, &camera_trampoline_, state_.log, "CameraMove");
}

void CameraModule::tick_dive()
{
    rt::write_patch(dive_patch_, state_.config.hide_dive_mosaic);
}

void CameraModule::tick_fog()
{
    if (!state_.config.hide_fog || !state_.bridge.fn_set_fog)
        return;
    rt::call_fn<FogFn>(state_.bridge.fn_set_fog, state_.config.hide_fog == FALSE);
}

void __fastcall CameraModule::on_perspective(void* self, bool shown)
{
    CameraModule* module = self_;
    if (!module)
        return;

    if (module->state_.blocked(module->state_.config.lock_perspective))
        return;

    if (module->perspective_trampoline_)
        rt::call_original<PerspectiveFn>(module->perspective_trampoline_, self, shown);
}

void __fastcall CameraModule::on_dive(void* self, float value)
{
    CameraModule* module = self_;
    if (!module)
        return;

    if (module->state_.config.hide_dive_mosaic)
        return;

    if (module->dive_trampoline_)
        rt::call_original<DiveFn>(module->dive_trampoline_, self, value);
}

bool __fastcall CameraModule::on_camera_move(void* self, void* event_data)
{
    CameraModule* module = self_;
    if (!module)
        return true;

    if (module->state_.blocked(module->state_.config.lock_camera))
        return true;

    if (module->camera_trampoline_)
        return rt::call_original<CameraMoveFn>(module->camera_trampoline_, self, event_data);
    return true;
}
}
