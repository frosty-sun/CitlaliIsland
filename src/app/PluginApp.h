#pragma once

namespace citlali::app
{
class PluginApp
{
public:
    explicit PluginApp(contract::SharedConfig& config);

    bool start();
    bool hooks_ready() const noexcept { return hooks_ready_; }

    static DWORD WINAPI worker_main(LPVOID);
    static void shutdown_module();

private:
    void dump_config() const;
    void dump_offsets() const;

    contract::SharedConfig& config_;
    rt::GameImage image_;
    rt::RuntimeLog log_;
    rt::WindowRouter window_;
    rt::PadDetector pad_;
    rt::SceneGuard scene_;
    client::GameBridge bridge_;
    mod::Engine engine_;
    bool hooks_ready_ = false;
};
}
