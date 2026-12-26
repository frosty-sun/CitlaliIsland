#include "plugin.h"

namespace citlali::rt
{
struct PadDetector::Impl
{
    struct XInputApi
    {
        HMODULE module = nullptr;
        DWORD(WINAPI* keystroke)(DWORD, DWORD, PXINPUT_KEYSTROKE) = nullptr;
    };

    Impl(const RuntimeLog& log_value, WindowRouter& window_value)
        : log(log_value), window(window_value)
    {
    }

    ~Impl()
    {
        stop();
    }

    bool load_xinput()
    {
        constexpr const char* kLibraries[] = { "XInputUap.dll", "XInput1_4.dll", "XInput1_3.dll" };
        for (const char* name : kLibraries)
        {
            xinput.module = LoadLibraryA(name);
            if (xinput.module)
                break;
        }
        if (!xinput.module)
        {
            log.line("[Gamepad] XInput unavailable");
            return false;
        }

        xinput.keystroke = reinterpret_cast<decltype(xinput.keystroke)>(
            GetProcAddress(xinput.module, "XInputGetKeystroke"));
        if (!xinput.keystroke)
        {
            FreeLibrary(xinput.module);
            xinput = {};
            return false;
        }
        return true;
    }

    bool start()
    {
        if (worker.joinable())
            return true;
        if (!load_xinput())
            return false;
        closing.store(false);
        worker = std::thread(&Impl::run, this);
        return true;
    }

    void stop()
    {
        closing.store(true);
        active.store(false);
        if (worker.joinable())
            worker.join();
        if (xinput.module)
            FreeLibrary(xinput.module);
        xinput = {};
    }

    void watch_enabled(bool value)
    {
        const bool previous = active.exchange(value);
        if (previous == value)
            return;
        if (value && !worker.joinable())
            start();
    }

    bool pad_activity() const
    {
        if (!xinput.keystroke)
            return false;
        XINPUT_KEYSTROKE stroke{};
        xinput.keystroke(XUSER_INDEX_ANY, 0, &stroke);
        return stroke.VirtualKey != 0;
    }

    bool consume(uint32_t mask)
    {
        return (pending.fetch_and(~mask) & mask) != 0;
    }

    void switch_mode(bool gamepad)
    {
        if (pad_mode == gamepad)
            return;
        pad_mode = gamepad;
        window.notify_device(gamepad);
    }

    void run()
    {
        while (!closing.load())
        {
            const ULONGLONG now = GetTickCount64();
            if (!active.load() || now <= quiet_until.load())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            if (pad_activity())
                pad_stamp = now;
            if (consume(kKeyboardBit) || consume(kMouseBit))
                desktop_stamp = now;

            if (pad_stamp > desktop_stamp + kModeDelayMs)
            {
                switch_mode(true);
            }
            else if (desktop_stamp > pad_stamp + kModeDelayMs)
                switch_mode(false);

            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }

    void handle_message(UINT message, WPARAM wparam, LPARAM lparam)
    {
        if (!active.load())
            return;

        const ULONGLONG now = GetTickCount64();
        const bool quiet = now <= quiet_until.load();
        if (message == WM_KILLFOCUS)
        {
            quiet_until.store(MAXULONGLONG);
            return;
        }
        if (message == WM_SETFOCUS)
        {
            quiet_until.store(now + kModeDelayMs);
            return;
        }
        if (message == WM_WINDOWPOSCHANGING)
        {
            if (quiet_until.load() != MAXULONGLONG)
                quiet_until.store(now + kModeDelayMs);
            return;
        }
        if (message == WM_MOUSEMOVE)
        {
            if (cursor != lparam)
            {
                cursor = lparam;
                if (!quiet)
                    pending.fetch_or(kMouseBit);
            }
            return;
        }
        if (message == WM_KEYDOWN)
        {
            if (!chat_open.load() && !quiet)
                pending.fetch_or(kKeyboardBit);
            return;
        }

        const bool button =
            message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN
            || message == WM_MBUTTONDOWN || message == WM_XBUTTONDOWN
            || message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL;
        if (button && !quiet)
            pending.fetch_or(kMouseBit);
        (void)wparam;
    }

    const RuntimeLog& log;
    WindowRouter& window;
    std::atomic<bool> closing{ false };
    std::atomic<bool> active{ false };
    std::thread worker;
    XInputApi xinput;
    bool pad_mode = false;
    std::atomic<bool> chat_open{ false };
    std::atomic<uint32_t> pending{ 0 };
    std::atomic<ULONGLONG> quiet_until{ 0 };
    LPARAM cursor = 0;
    ULONGLONG pad_stamp = 0;
    ULONGLONG desktop_stamp = 0;

    static constexpr uint32_t kKeyboardBit = 1u << 0;
    static constexpr uint32_t kMouseBit = 1u << 1;
    static constexpr DWORD kModeDelayMs = 500;
};

PadDetector::PadDetector(const RuntimeLog& log, WindowRouter& window)
    : impl_(std::make_unique<Impl>(log, window))
{
}

PadDetector::~PadDetector() = default;

bool PadDetector::start()
{
    return impl_->start();
}

void PadDetector::stop()
{
    impl_->stop();
}

void PadDetector::set_enabled(bool enabled)
{
    impl_->watch_enabled(enabled);
}

void PadDetector::set_chat_open(bool open)
{
    impl_->chat_open.store(open);
}

bool PadDetector::enabled() const noexcept
{
    return impl_->active.load();
}

void PadDetector::on_window_message(UINT message, WPARAM wparam, LPARAM lparam)
{
    impl_->handle_message(message, wparam, lparam);
}
}
