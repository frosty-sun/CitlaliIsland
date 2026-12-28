#pragma once

namespace citlali::rt
{
class GameImage;
}

namespace citlali::client
{
// Bound game function table plus small wrappers for Unity/IL2CPP calls.
class GameBridge
{
public:
    explicit GameBridge(const rt::GameImage& image) : image_(image) {}

    void bind(const contract::OffsetTable& offsets);
    void prepare_actor_api(bool global_build);
    void set_input_context(void* static_fields, unsigned int instance_offset);

    void* intern_text(const char* utf8) const;
    void* find_node(const char* path) const;
    bool node_active(void* node) const;
    const wchar_t* node_name(void* node) const;
    void set_node_active(void* node, bool active) const;
    void* find_component(void* node, const char* type_name) const;
    void set_text(void* component, void* text) const;
    void* text_value(void* component) const;
    void select_device(managed::InputDevice device) const;
    void* paimon_receiver() const;

    void* fn_find_string = nullptr;
    void* fn_find_node = nullptr;
    void* fn_set_active = nullptr;
    void* fn_get_active = nullptr;
    void* fn_object_name = nullptr;
    void* fn_input_touch = nullptr;
    void* fn_input_mouse = nullptr;
    void* fn_input_pad = nullptr;
    void* fn_craft_partner = nullptr;
    void* fn_can_enter = nullptr;
    void* fn_team_advanced = nullptr;
    void* fn_paimon_appear = nullptr;
    void* fn_set_fps = nullptr;
    void* fn_set_fog = nullptr;
    void* fn_catherine_dialog = nullptr;
    void* fn_exploration = nullptr;
    void* fn_get_component = nullptr;
    void* fn_set_text = nullptr;

private:
    void call_input_switch(void* function, managed::InputDevice device) const;

    const rt::GameImage& image_;
    void* actor_global_ = nullptr;
    void* fn_get_global_actor_ = nullptr;
    void* fn_get_paimon_entity_ = nullptr;
    void* fn_get_actor_by_entity_ = nullptr;
    DWORD actor_global_offset_ = 0;

    void* input_static_fields_ = nullptr;
    unsigned int input_instance_offset_ = 0;
};
}
