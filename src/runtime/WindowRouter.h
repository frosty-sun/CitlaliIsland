#pragma once

namespace citlali::contract
{
struct SharedConfig;
}

namespace citlali::rt
{
class PadDetector;
class RuntimeLog;

// Replaces the Unity window procedure to observe raw input and custom device
// activation messages. Close/destroy messages terminate the process.
class WindowRouter
{
public:
    struct Callbacks
    {
        void* context = nullptr;
        void (*craft)(void*) = nullptr;
        void (*artifact_lock)(void*) = nullptr;
        void (*raw_message)(void*, UINT, WPARAM, LPARAM) = nullptr;
        void (*device)(void*, managed::InputDevice) = nullptr;
    };

    WindowRouter(const contract::SharedConfig& config, const RuntimeLog& log);
    ~WindowRouter();

    WindowRouter(const WindowRouter&) = delete;
    WindowRouter& operator=(const WindowRouter&) = delete;

    void set_callbacks(Callbacks callbacks) noexcept { callbacks_ = callbacks; }
    void pair_pad(PadDetector* pad) noexcept { pad_ = pad; }

    void ensure_installed();
    void notify_device(bool gamepad);
    HWND handle() const noexcept { return window_; }

    static constexpr UINT kPadActivatedMessage = WM_APP + 100;
    static constexpr UINT kMouseActivatedMessage = WM_APP + 101;

private:
    static LRESULT CALLBACK replacement_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    static BOOL CALLBACK find_window_proc(HWND window, LPARAM context);

    LRESULT dispatch(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    bool attach(HWND window);
    bool detach();
    void forward_original(HWND window, UINT message, WPARAM wparam, LPARAM lparam, LRESULT& result);
    static HWND find_unity_window();

    const contract::SharedConfig& config_;
    const RuntimeLog& log_;
    Callbacks callbacks_;
    PadDetector* pad_ = nullptr;
    HWND window_ = nullptr;
    WNDPROC original_proc_ = nullptr;
    bool attached_ = false;

    static WindowRouter* active_;
};
}
