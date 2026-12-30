#pragma once

namespace citlali::contract
{
struct SharedConfig;
struct SharedHeader;
}

namespace citlali::rt
{
class GameImage;
class RuntimeLog;
class WindowRouter;
class PadDetector;
class SceneGuard;
}

namespace citlali::client
{
class GameBridge;
}

namespace citlali::mod
{
// Installs master detours, owns all feature modules and drives their ticks.
class Engine
{
public:
    Engine(
        contract::SharedConfig& config,
        contract::SharedHeader& header,
        const rt::GameImage& image,
        const rt::RuntimeLog& log,
        rt::WindowRouter& window,
        rt::PadDetector& pad,
        rt::SceneGuard& scene,
        client::GameBridge& bridge);

    void initialize();
    /// 从 JSON 配置文件重新加载业务配置；force=false 时仅在修订号变化时加载。
    void reload_config(bool force);
    void dispatch();
    void hide_watermark();

private:
    static void __fastcall fov_hook(void* self, float fov);
    static void __fastcall uid_hook(void* self, uint32_t uid);
    static void __fastcall update_hook(void* self);
    static void __fastcall watermark_hook(void* self, void* text, bool flag);

    void install_master_hooks();
    void install_update_hook();

    ModuleState state_;
    contract::SharedHeader& header_;
    CameraModule camera_;
    RenderModule render_;
    InterfaceModule interface_;
    GameplayModule gameplay_;
    CompanionModule companion_;
    InputModule input_;
    AutopickupModule autopickup_;
    BuffHudModule buff_hud_;

    void* fov_trampoline_ = nullptr;
    void* uid_trampoline_ = nullptr;
    void* update_trampoline_ = nullptr;
    void* watermark_trampoline_ = nullptr;
    DWORD loaded_revision_ = 0;

    static Engine* self_;
};
}
