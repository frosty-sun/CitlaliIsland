#pragma once

namespace citlali::mod
{
class InputModule
{
public:
    explicit InputModule(ModuleState& state) : state_(state) {}

    void tick_touch();
    void tick_pad_switch();

private:
    ModuleState& state_;
    bool touch_requested_ = false;
    bool pad_started_ = false;
    ULONGLONG last_chat_check_ = 0;
    static constexpr ULONGLONG kChatCheckIntervalMs = 1000;
};
}
