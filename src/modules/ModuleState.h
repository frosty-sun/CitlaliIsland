#pragma once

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
// Non-owning service bundle handed to every feature module.
struct ModuleState
{
    contract::SharedConfig& config;
    const rt::GameImage& image;
    const rt::RuntimeLog& log;
    rt::WindowRouter& window;
    rt::PadDetector& pad;
    rt::SceneGuard& scene;
    client::GameBridge& bridge;
    bool update_seen = false;
    std::atomic<bool> craft_pending{ false };
    std::atomic<bool> artifact_lock_pending{ false };
    std::atomic<bool> banner_hide_request{ false };

    bool blocked(int feature_enabled) const noexcept
    {
        return feature_enabled != 0 && !scene.guarded();
    }
};
}
