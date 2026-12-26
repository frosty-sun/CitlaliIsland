#pragma once

namespace citlali::rt
{
class RuntimeLog;
class WindowRouter;

// Watches XInput and desktop input, then requests input-device switching.
class PadDetector
{
public:
    PadDetector(const RuntimeLog& log, WindowRouter& window);
    ~PadDetector();

    PadDetector(const PadDetector&) = delete;
    PadDetector& operator=(const PadDetector&) = delete;

    bool start();
    void stop();
    void set_enabled(bool enabled);
    void set_chat_open(bool open);
    bool enabled() const noexcept;

    void on_window_message(UINT message, WPARAM wparam, LPARAM lparam);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
