#include "plugin.h"

namespace citlali::client
{
namespace
{
using FindStringFn = void* (*)(const char*);
using FindNodeFn = void* (*)(void*);
using SetActiveFn = void (*)(void*, bool);
using GetActiveFn = bool (*)(void*);
using GetNameFn = void* (*)(void*);
using GetComponentFn = void* (*)(void*, void*, const void*);
using SetTextFn = void (*)(void*, void*, const void*);
using InputSwitchFn = void (*)(void*, managed::InputDevice, bool, const void*);

struct Binding
{
    contract::Slot slot;
    void* GameBridge::* field;
};
}

void GameBridge::bind(const contract::OffsetTable& offsets)
{
    constexpr Binding kBindings[] = {
        { contract::Slot::FindString, &GameBridge::fn_find_string },
        { contract::Slot::FindObject, &GameBridge::fn_find_node },
        { contract::Slot::ObjectActive, &GameBridge::fn_set_active },
        { contract::Slot::IsObjectActive, &GameBridge::fn_get_active },
        { contract::Slot::GetName, &GameBridge::fn_object_name },
        { contract::Slot::TouchInput, &GameBridge::fn_input_touch },
        { contract::Slot::KeyboardMouseInput, &GameBridge::fn_input_mouse },
        { contract::Slot::JoypadInput, &GameBridge::fn_input_pad },
        { contract::Slot::CombineEntryPartner, &GameBridge::fn_craft_partner },
        { contract::Slot::CheckEnter, &GameBridge::fn_can_enter },
        { contract::Slot::OpenTeamAdvanced, &GameBridge::fn_team_advanced },
        { contract::Slot::AvatarPaimonAppear, &GameBridge::fn_paimon_appear },
        { contract::Slot::SetFps, &GameBridge::fn_set_fps },
        { contract::Slot::SetFog, &GameBridge::fn_set_fog },
        { contract::Slot::CatherineOpenDialog, &GameBridge::fn_catherine_dialog },
        { contract::Slot::ExplorationEntry, &GameBridge::fn_exploration },
        { contract::Slot::GetComponent, &GameBridge::fn_get_component },
        { contract::Slot::SetText, &GameBridge::fn_set_text },
    };

    for (const Binding& binding : kBindings)
        this->*binding.field = image_.at(offsets[binding.slot]);
}

void GameBridge::set_input_context(void* static_fields, unsigned int instance_offset)
{
    input_static_fields_ = static_fields;
    input_instance_offset_ = instance_offset;
}

void* GameBridge::intern_text(const char* utf8) const
{
    if (!fn_find_string || !utf8)
        return nullptr;
    return rt::call_fn<FindStringFn>(fn_find_string, utf8);
}

void* GameBridge::find_node(const char* path) const
{
    if (!fn_find_string || !fn_find_node || !path)
        return nullptr;

    void* managed_path = rt::call_fn<FindStringFn>(fn_find_string, path);
    if (!managed_path)
        return nullptr;
    return rt::call_fn<FindNodeFn>(fn_find_node, managed_path);
}

bool GameBridge::node_active(void* node) const
{
    if (!fn_get_active || !node)
        return false;
    return rt::call_fn<GetActiveFn>(fn_get_active, node);
}

const wchar_t* GameBridge::node_name(void* node) const
{
    if (!fn_object_name || !node)
        return nullptr;
    void* string = rt::call_fn<GetNameFn>(fn_object_name, node);
    return managed::string_text(string);
}

void GameBridge::set_node_active(void* node, bool active) const
{
    if (!fn_set_active || !node)
        return;
    rt::call_fn<SetActiveFn>(fn_set_active, node, active);
}

void* GameBridge::find_component(void* node, const char* type_name) const
{
    if (!fn_get_component || !node || !type_name)
        return nullptr;
    void* managed = intern_text(type_name);
    if (!managed)
        return nullptr;
    return rt::call_fn<GetComponentFn>(fn_get_component, node, managed, nullptr);
}

void GameBridge::set_text(void* component, void* text) const
{
    if (!fn_set_text || !component)
        return;
    rt::call_fn<SetTextFn>(fn_set_text, component, text, nullptr);
}

void* GameBridge::text_value(void* component) const
{
    if (!component)
        return nullptr;
    // UnityEngine.UI.Text 的文本字段位于对象偏移 0xE0（与 SetText 特征码一致）。
    return managed::read_pointer(component, 0xE0);
}

void GameBridge::select_device(managed::InputDevice device) const
{
    void* function = nullptr;
    switch (device)
    {
    case managed::InputDevice::TouchScreen:
        function = fn_input_touch;
        break;
    case managed::InputDevice::KeyboardWithMouse:
        function = fn_input_mouse;
        break;
    case managed::InputDevice::Joypad:
        function = fn_input_pad;
        break;
    default:
        return;
    }
    call_input_switch(function, device);
}

void GameBridge::call_input_switch(void* function, managed::InputDevice device) const
{
    if (!function || !input_static_fields_ || input_instance_offset_ == 0)
        return;

    __try
    {
        auto* fields = static_cast<uint8_t*>(managed::read_pointer(input_static_fields_));
        if (!fields)
            return;
        void* instance = managed::read_pointer(fields, input_instance_offset_);
        if (instance)
            rt::call_fn<InputSwitchFn>(function, instance, device, false, nullptr);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

void GameBridge::prepare_actor_api(bool global_build)
{
    if (!global_build)
    {
        const void* site = rt::Signature(sig::text(sig::Id::ActorGlobalCall)).search(image_);
        if (site)
        {
            actor_global_ = rt::follow_relative(const_cast<void*>(site), 3, 7);
            actor_global_offset_ = rt::read_dword(site, 19);
            fn_get_global_actor_ = rt::follow_relative(
                const_cast<uint8_t*>(static_cast<const uint8_t*>(site)) + 28, 1, 5);
        }
        return;
    }

    const void* site = rt::Signature(sig::text(sig::Id::ActorAccessOversea)).search(image_);
    if (site)
    {
        actor_global_ = rt::follow_relative(const_cast<void*>(site), 3, 7);
        actor_global_offset_ = rt::read_dword(site, 10);
    }

    fn_get_paimon_entity_ = const_cast<void*>(rt::Signature(sig::text(sig::Id::PaimonEntityOversea)).search(image_));
    fn_get_actor_by_entity_ = const_cast<void*>(rt::Signature(sig::text(sig::Id::ActorByEntity)).search(image_));
}

void* GameBridge::paimon_receiver() const
{
    if (!actor_global_)
        return nullptr;

    auto* fields = static_cast<uint8_t*>(managed::read_pointer(actor_global_));
    if (!fields)
        return nullptr;

    void* manager = managed::read_pointer(fields, actor_global_offset_);
    if (!manager)
        return nullptr;

    if (fn_get_global_actor_)
        return rt::call_fn<void* (*)(void*)>(fn_get_global_actor_, manager);

    if (!fn_get_paimon_entity_ || !fn_get_actor_by_entity_)
        return nullptr;

    void* entity = rt::call_fn<void* (*)(const void*)>(fn_get_paimon_entity_, nullptr);
    if (!entity)
        return nullptr;
    return rt::call_fn<void* (*)(void*, void*, const void*)>(
        fn_get_actor_by_entity_, manager, entity, nullptr);
}
}
