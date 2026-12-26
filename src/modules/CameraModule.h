#pragma once

namespace citlali::mod
{
class CameraModule
{
public:
    explicit CameraModule(ModuleState& state) : state_(state) {}

    void init_perspective();
    void init_dive();
    void init_camera_move();

    void tick_dive();
    void tick_fog();

private:
    static void __fastcall on_perspective(void* self, bool shown);
    static void __fastcall on_dive(void* self, float value);
    static bool __fastcall on_camera_move(void* self, void* event_data);

    ModuleState& state_;
    void* perspective_trampoline_ = nullptr;
    void* dive_trampoline_ = nullptr;
    void* camera_trampoline_ = nullptr;
    rt::PatchStorage dive_patch_;
    static CameraModule* self_;
};
}
