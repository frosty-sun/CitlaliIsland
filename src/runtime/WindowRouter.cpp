#include "plugin.h"

namespace citlali::rt
{
namespace
{
constexpr UINT kObservedInput[] = {
    WM_KEYDOWN,
    WM_KILLFOCUS,
    WM_SETFOCUS,
    WM_WINDOWPOSCHANGING,
    WM_MOUSEMOVE,
    WM_LBUTTONDOWN,
    WM_LBUTTONUP,
    WM_RBUTTONDOWN,
    WM_RBUTTONUP,
    WM_MBUTTONDOWN,
    WM_MBUTTONUP,
    WM_XBUTTONDOWN,
    WM_XBUTTONUP,
    WM_MOUSEWHEEL,
    WM_MOUSEHWHEEL,
};

bool observed_input(UINT message) noexcept
{
    return std::any_of(std::begin(kObservedInput), std::end(kObservedInput),
        [message](UINT item) { return item == message; });
}
}

WindowRouter* WindowRouter::active_ = nullptr;

WindowRouter::WindowRouter(const contract::SharedConfig& config, const RuntimeLog& log)
    : config_(config)
    , log_(log)
{
}

WindowRouter::~WindowRouter()
{
    detach();
}

void WindowRouter::ensure_installed()
{
    if (window_ != nullptr)
        return;

    HWND candidate = find_unity_window();
    if (candidate == nullptr)
    {
        log_.line("[Window] Unity main window not found during initialization");
        return;
    }

    window_ = candidate;
    attach(window_);
}

void WindowRouter::notify_device(bool gamepad)
{
    if (window_ != nullptr)
        PostMessageW(window_, gamepad ? kPadActivatedMessage : kMouseActivatedMessage, 0, 0);
}

bool WindowRouter::attach(HWND window)
{
    if (window == nullptr || attached_)
        return false;

    SetLastError(0);
    const LONG_PTR previous = SetWindowLongPtrW(
        window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&WindowRouter::replacement_proc));
    if (previous == 0 && GetLastError() != 0)
    {
        log_.format("[Window] Failed to replace window procedure: %lu", GetLastError());
        return false;
    }

    original_proc_ = reinterpret_cast<WNDPROC>(previous);
    active_ = this;
    attached_ = true;
    log_.line("[Window] Window procedure installed");
    return true;
}

bool WindowRouter::detach()
{
    if (window_ == nullptr || !attached_)
        return false;

    const LONG_PTR current = GetWindowLongPtrW(window_, GWLP_WNDPROC);
    if (current == reinterpret_cast<LONG_PTR>(&WindowRouter::replacement_proc))
        SetWindowLongPtrW(window_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(original_proc_));

    if (active_ == this)
        active_ = nullptr;
    attached_ = false;
    log_.line("[Window] Window procedure restored");
    return true;
}

void WindowRouter::forward_original(
    HWND window, UINT message, WPARAM wparam, LPARAM lparam, LRESULT& result)
{
    if (original_proc_ != nullptr)
    {
        result = CallWindowProcW(original_proc_, window, message, wparam, lparam);
    }
    else
    {
        result = DefWindowProcW(window, message, wparam, lparam);
    }
}

LRESULT CALLBACK WindowRouter::replacement_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    WindowRouter* router = active_;
    if (router == nullptr)
        return DefWindowProcW(window, message, wparam, lparam);
    return router->dispatch(window, message, wparam, lparam);
}

LRESULT WindowRouter::dispatch(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == kPadActivatedMessage || message == kMouseActivatedMessage)
    {
        if (callbacks_.device != nullptr)
        {
            const bool gamepad = message == kPadActivatedMessage;
            const managed::InputDevice target = gamepad
                ? managed::InputDevice::Joypad
                : managed::InputDevice::KeyboardWithMouse;
            callbacks_.device(callbacks_.context, target);
        }
        return 0;
    }

    if (message == WM_CLOSE || message == WM_DESTROY)
    {
        log_.line(message == WM_CLOSE
            ? "[Window] WM_CLOSE received, initiating shutdown"
            : "[Window] WM_DESTROY received, terminating process");
        if (pad_ != nullptr)
            pad_->stop();
        LRESULT ignored = 0;
        if (message == WM_CLOSE)
        {
            forward_original(window, message, wparam, lparam, ignored);
        }
        else
        {
            TerminateProcess(GetCurrentProcess(), 0);
        }
        ExitProcess(0);
        return 0;
    }

    if (message == WM_KEYDOWN && (lparam & (1LL << 30)) == 0)
    {
        const WORD key = LOWORD(wparam);
        if (config_.craft_hotkey != 0 && key == config_.craft_hotkey && callbacks_.craft != nullptr)
            callbacks_.craft(callbacks_.context);
        if (config_.artifact_lock_hotkey != 0
            && key == config_.artifact_lock_hotkey
            && callbacks_.artifact_lock != nullptr)
        {
            callbacks_.artifact_lock(callbacks_.context);
        }
    }

    if (observed_input(message) && callbacks_.raw_message != nullptr)
        callbacks_.raw_message(callbacks_.context, message, wparam, lparam);

    LRESULT result = 0;
    forward_original(window, message, wparam, lparam, result);
    return result;
}

HWND WindowRouter::find_unity_window()
{
    HWND found = nullptr;
    EnumWindows(&WindowRouter::find_window_proc, reinterpret_cast<LPARAM>(&found));
    return found;
}

BOOL CALLBACK WindowRouter::find_window_proc(HWND window, LPARAM context)
{
    if (!IsWindowVisible(window))
        return TRUE;

    wchar_t class_name[128]{};
    if (GetClassNameW(window, class_name, 128) == 0)
        return TRUE;
    if (!std::wcsstr(class_name, L"Unity"))
        return TRUE;
    if (GetWindowTextLengthW(window) == 0)
        return TRUE;

    *reinterpret_cast<HWND*>(context) = window;
    return FALSE;
}
}
