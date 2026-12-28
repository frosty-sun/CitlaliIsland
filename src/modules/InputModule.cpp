#include "plugin.h"

namespace citlali::mod
{
void InputModule::tick_touch()
{
    if (!state_.update_seen
        || touch_requested_
        || !state_.config.touch_input
        || !state_.bridge.fn_input_touch)
    {
        return;
    }

    touch_requested_ = true;
    state_.bridge.select_device(managed::InputDevice::TouchScreen);
}

void InputModule::tick_pad_switch()
{
    // 输入设备切换特征码缺失时整个手柄热切换功能不执行。
    if (!state_.bridge.fn_input_touch
        || !state_.bridge.fn_input_mouse
        || !state_.bridge.fn_input_pad)
    {
        return;
    }

    if (state_.bridge.fn_find_string
        && state_.bridge.fn_find_node
        && state_.bridge.fn_get_active)
    {
        const ULONGLONG now = GetTickCount64();
        if (now - last_chat_check_ >= kChatCheckIntervalMs)
        {
            last_chat_check_ = now;
            void* chat = state_.bridge.find_node(client::data::kChatPath);
            const bool chatting = chat && state_.bridge.node_active(chat);
            if (chatting)
                state_.log.line("[GamepadHotSwitch] Input page active, ignoring key");
            state_.pad.set_chat_open(chatting);
        }
    }

    if (!pad_started_ && state_.config.pad_auto_switch)
    {
        pad_started_ = true;
        if (!state_.pad.start())
        {
            state_.log.line("[GamepadHotSwitch] Failed to initialize");
            return;
        }
        state_.pad.set_enabled(true);
        state_.log.line("[GamepadHotSwitch] Initialized and enabled");
    }
    else if (pad_started_ && !state_.config.pad_auto_switch)
    {
        state_.pad.set_enabled(false);
        pad_started_ = false;
        state_.log.line("[GamepadHotSwitch] Disabled");
    }

    if (pad_started_)
        state_.pad.set_enabled(state_.config.pad_auto_switch);
}
}
