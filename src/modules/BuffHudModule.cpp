#include "plugin.h"
#include "modules/BuffHudModule.h"
#include <unordered_set>

namespace citlali::mod
{
namespace
{
using RefreshFn = void (__fastcall*)(void*, int, int);
using InitFn = void (__fastcall*)(void*, void*);
using IconInit2Fn = void (__fastcall*)(void*, void*, int, int);
using IconInit3Fn = void (__fastcall*)(void*, void*, int, int, int);
using HashFn = int (__fastcall*)(void*);
using GetPropFn = bool (__fastcall*)(void*, int, float*);
using StringNewFn = void* (__fastcall*)(const char*);
using CloneFn = void* (__fastcall*)(void*, void*, bool, void*);
using GetTransformFn = void* (__fastcall*)(void*, void*);
using GetParentFn = void* (__fastcall*)(void*, void*);
using FindTransformFn = void* (__fastcall*)(void*, void*, void*);
using GetGameObjectFn = void* (__fastcall*)(void*, void*);
using SetActiveFn = void (__fastcall*)(void*, bool, void*);
using SetEnabledFn = void (__fastcall*)(void*, bool, void*);
using SetTextFn = void (__fastcall*)(void*, void*, void*);
using SetFontSizeFn = void (__fastcall*)(void*, int, void*);
using SetColorFn = void (__fastcall*)(void*, const void*, void*);
using SetRaycastFn = void (__fastcall*)(void*, bool, void*);
using SetVec3Fn = void (__fastcall*)(void*, const void*, void*);
using ComponentByNameFn = void* (__fastcall*)(void*, void*, void*);
using GetterFn = void* (__fastcall*)(void*, void*);

struct Vec2
{
    float x, y;
};
using SetVec2StructFn = void (__fastcall*)(void*, Vec2, void*);

struct Vec3
{
    float x, y, z;
};
using TransformPointFn = Vec3* (__fastcall*)(Vec3*, void*, const Vec3*, void*);

struct Rect
{
    float x, y, width, height;
};
using GetRectFn = Rect* (__fastcall*)(Rect*, void*, void*);

struct Rgba
{
    float r, g, b, a;
};

// 功能暂停开发：默认关闭，且暂不提供用户开关。保留实现代码，后续需要时再启用。
constexpr bool kBuffHudEnabled = false;

// 7.3 CN (YuanShen.exe) RVAs, verified in the probe sessions.
constexpr DWORD kRvaBuffInfoRefresh = 0xC77B100;
constexpr DWORD kRvaBuffInfoInit = 0xC77C370;
constexpr DWORD kRvaBuffIconInit2 = 0xC750800;
constexpr DWORD kRvaBuffIconInit3 = 0xC750FF0;
constexpr DWORD kRvaPropHash = 0xA9B9450;
constexpr DWORD kRvaPropGet = 0xDB8C100;
constexpr DWORD kRvaStringNew = 0x14C13930;
constexpr DWORD kRvaClone = 0x150E5740;
constexpr DWORD kRvaGetTransform = 0x150ED6D0;
constexpr DWORD kRvaGetParent = 0x150E6CC0;
constexpr DWORD kRvaFindTransform = 0x4CF520;
constexpr DWORD kRvaGetGameObject = 0x150ED6F0;
constexpr DWORD kRvaSetActive = 0x4C95C0;
constexpr DWORD kRvaSetEnabled = 0x150C3800;
constexpr DWORD kRvaSetText = 0x151A6040;
constexpr DWORD kRvaSetFontSize = 0x151A6530;
constexpr DWORD kRvaSetColor = 0x151A8470;
constexpr DWORD kRvaSetRaycast = 0x151A85C0;
constexpr DWORD kRvaSetAnchorMin = 0x150E59B0;
constexpr DWORD kRvaSetAnchorMax = 0x150E5A20;
constexpr DWORD kRvaSetPivot = 0x150E5CA0;
constexpr DWORD kRvaSetAnchoredPosition3D = 0x150E5B30;
constexpr DWORD kRvaSetSize = 0x150E5C30;
constexpr DWORD kRvaComponentByName = 0x4CABC0;
constexpr DWORD kRvaGetRect = 0x150E5930;
constexpr DWORD kRvaTransformPoint = 0x150E9E00;
constexpr DWORD kRvaInverseTransformPoint = 0x150E9EE0;
// MonoInLevelGameInfo getters (dump.cs, CN 7.3).
constexpr DWORD kRvaGameInfoGetHpBarRoot = 0xDA47D50;
constexpr DWORD kRvaGameInfoGetBuffRoot = 0xDA48150;

std::string WideToUtf8(const wchar_t* text)
{
    if (!text || !*text)
        return {};
    const int length = static_cast<int>(std::wcslen(text));
    const int needed = WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
        return {};
    std::string out(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, length, out.data(), needed, nullptr, nullptr);
    return out;
}

void LogEvent(const ModuleState& state, const char* format, ...);
void* SafeGetTransform(GetTransformFn fn, void* component);
void* SafeGetParent(GetParentFn fn, void* transform);
void* SafeGetGameObject(GetGameObjectFn fn, void* component);
const wchar_t* SafeNodeName(const client::GameBridge* bridge, void* gameObject);

void LogChain(BuffHudModule* module, const char* tag, void* component)
{
    if (!module || !component)
        return;
    const rt::GameImage& image = module->state().image;
    const auto get_transform = reinterpret_cast<GetTransformFn>(image.at(kRvaGetTransform));
    const auto get_parent = reinterpret_cast<GetParentFn>(image.at(kRvaGetParent));
    const auto get_go = reinterpret_cast<GetGameObjectFn>(image.at(kRvaGetGameObject));
    void* cursor = SafeGetTransform(get_transform, component);
    LogEvent(module->state(), "[BuffHud] chain:%s start component=%p transform=%p", tag, component, cursor);
    for (int depth = 0; depth < 6 && cursor; ++depth)
    {
        void* go = SafeGetGameObject(get_go, cursor);
        const wchar_t* wide_name = SafeNodeName(&module->state().bridge, go);
        const std::string node_name = WideToUtf8(wide_name);
        LogEvent(module->state(), "[BuffHud] chain:%s[%d] transform=%p go=%p name=%s", tag, depth, cursor, go,
            node_name.empty() ? "?" : node_name.c_str());
        cursor = SafeGetParent(get_parent, cursor);
    }
}

void LogEvent(const ModuleState& state, const char* format, ...)
{
    char message[512]{};
    va_list args;
    va_start(args, format);
    const int written = std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (written > 0)
        state.log.event(message);
}

bool SafeRead(const void* source, void* destination, std::size_t size)
{
    if (!source || !destination || size == 0)
        return false;
    __try
    {
        std::memcpy(destination, source, size);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

template <typename T>
T Read(const void* object, std::size_t offset, T fallback = T{})
{
    T value = fallback;
    if (object)
        SafeRead(static_cast<const uint8_t*>(object) + offset, &value, sizeof(T));
    return value;
}

bool Alive(const void* object)
{
    return object && Read<void*>(object, 0x10) != nullptr;
}

int SafeHash(HashFn fn, void* descriptor)
{
    int key = 0;
    __try { key = fn(descriptor); }
    __except (EXCEPTION_EXECUTE_HANDLER) { key = 0; }
    return key;
}

bool SafeGetProp(GetPropFn fn, void* pd, int key, float* out)
{
    bool ok = false;
    __try { ok = fn(pd, key, out); }
    __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    return ok;
}

void* SafeGetTransform(GetTransformFn fn, void* component)
{
    void* result = nullptr;
    __try { result = fn(component, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { result = nullptr; }
    return result;
}

const wchar_t* SafeNodeName(const client::GameBridge* bridge, void* gameObject)
{
    if (!bridge || !gameObject)
        return nullptr;
    const wchar_t* result = nullptr;
    __try { result = bridge->node_name(gameObject); }
    __except (EXCEPTION_EXECUTE_HANDLER) { result = nullptr; }
    return result;
}

void* SafeFindTransform(FindTransformFn fn, void* transform, void* name)
{
    void* result = nullptr;
    if (!fn || !transform || !name)
        return nullptr;
    __try { result = fn(transform, name, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { result = nullptr; }
    return result;
}

void* SafeGetParent(GetParentFn fn, void* transform)
{
    void* result = nullptr;
    if (!fn || !transform)
        return nullptr;
    __try { result = fn(transform, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { result = nullptr; }
    return result;
}

void* SafeGetGameObject(GetGameObjectFn fn, void* component)
{
    void* result = nullptr;
    __try { result = fn(component, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { result = nullptr; }
    return result;
}

void* SafeClone(CloneFn fn, void* original, void* parent)
{
    void* result = nullptr;
    __try { result = fn(original, parent, false, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { result = nullptr; }
    return result;
}

void* SafeStringNew(StringNewFn fn, const char* text)
{
    void* result = nullptr;
    __try { result = fn(text); }
    __except (EXCEPTION_EXECUTE_HANDLER) { result = nullptr; }
    return result;
}

void* SafeComponentByName(ComponentByNameFn fn, void* game_object, void* name)
{
    void* result = nullptr;
    if (!fn || !game_object || !name)
        return nullptr;
    __try { result = fn(game_object, name, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { result = nullptr; }
    return result;
}

void* SafeGetter(GetterFn fn, void* object)
{
    void* result = nullptr;
    if (!fn || !object)
        return nullptr;
    __try { result = fn(object, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { result = nullptr; }
    return result;
}

Rect SafeGetRect(GetRectFn fn, void* transform)
{
    Rect result{};
    if (!fn || !transform)
        return result;
    __try { fn(&result, transform, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { result = Rect{}; }
    return result;
}

bool SafeTransformPoint(TransformPointFn fn, Vec3* out, void* transform, const Vec3* in)
{
    if (!fn || !out || !transform || !in)
        return false;
    bool ok = false;
    __try
    {
        fn(out, transform, in, nullptr);
        ok = true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    return ok;
}

void SafeSetActive(SetActiveFn fn, void* object, bool active)
{
    if (!fn || !object)
        return;
    __try { fn(object, active, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void SafeSetEnabled(SetEnabledFn fn, void* component, bool enabled)
{
    if (!fn || !component)
        return;
    __try { fn(component, enabled, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void SafeSetText(SetTextFn fn, void* component, void* text)
{
    if (!fn || !component || !text)
        return;
    __try { fn(component, text, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void SafeSetColor(SetColorFn fn, void* component, const Rgba* color)
{
    if (!fn || !component || !color)
        return;
    __try { fn(component, color, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void SafeSetRaycast(SetRaycastFn fn, void* component, bool enabled)
{
    if (!fn || !component)
        return;
    __try { fn(component, enabled, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void SafeSetVec2(SetVec2StructFn fn, void* transform, Vec2 value)
{
    if (!fn || !transform)
        return;
    __try { fn(transform, value, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void SafeSetVec3(SetVec3Fn fn, void* transform, const float* value)
{
    if (!fn || !transform || !value)
        return;
    __try { fn(transform, value, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

std::string ReadManagedString(void* object)
{
    if (!object)
        return {};
    int32_t length = 0;
    if (!SafeRead(static_cast<const uint8_t*>(object) + 0x10, &length, sizeof(length)))
        return {};
    if (length <= 0 || length > 128)
        return {};
    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    if (!SafeRead(static_cast<const uint8_t*>(object) + 0x14, wide.data(),
            static_cast<std::size_t>(length) * sizeof(wchar_t)))
        return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
        return {};
    std::string utf8(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, utf8.data(), needed, nullptr, nullptr);
    return utf8;
}

void* ListItem(void* list, int index)
{
    if (!list || index < 0 || index >= 256)
        return nullptr;
    const int32_t size = Read<int32_t>(list, 0x18, 0);
    void* items = Read<void*>(list, 0x10, nullptr);
    if (!items || size <= 0 || index >= size)
        return nullptr;
    const int32_t length = Read<int32_t>(items, 0x18, 0);
    if (index >= length)
        return nullptr;
    return Read<void*>(items, 0x20 + static_cast<std::size_t>(index) * sizeof(void*), nullptr);
}

std::atomic<void*> g_buff_info{ nullptr };
std::atomic<void*> g_icon_template{ nullptr };
}

BuffHudModule* BuffHudModule::self_ = nullptr;

ModuleState& BuffHudModule::state()
{
    return state_;
}

void BuffHudModule::init()
{
    if (!kBuffHudEnabled)
        return;
    self_ = this;
    if (state_.config.global_server)
        return;

    const rt::GameImage& image = state_.image;
    void* refresh = image.at(kRvaBuffInfoRefresh);
    if (!refresh)
    {
        state_.log.event("[BuffHud] RefreshValue RVA missing; HUD disabled");
        return;
    }
    const MH_STATUS s1 = MH_CreateHook(refresh, reinterpret_cast<void*>(&BuffHudModule::on_buff_info_refresh),
        &refresh_trampoline_);
    if (s1 != MH_OK)
    {
        LogEvent(state_, "[BuffHud] RefreshValue hook failed: %d", static_cast<int>(s1));
        return;
    }
    if (void* init_value = image.at(kRvaBuffInfoInit))
        MH_CreateHook(init_value, reinterpret_cast<void*>(&BuffHudModule::on_buff_info_init), &init_trampoline_);
    if (void* init2 = image.at(kRvaBuffIconInit2))
        MH_CreateHook(init2, reinterpret_cast<void*>(&BuffHudModule::on_buff_icon_init2), &init2_trampoline_);
    if (void* init3 = image.at(kRvaBuffIconInit3))
        MH_CreateHook(init3, reinterpret_cast<void*>(&BuffHudModule::on_buff_icon_init3), &init3_trampoline_);
    ready_ = true;
    state_.log.event("[BuffHud] initialized (CN 7.3)");
}

bool IsPlayerBuffInfo(BuffHudModule* module, void* self, bool& is_boss)
{
    is_boss = false;
    bool is_main = false;
    if (!module || !self)
        return false;
    const rt::GameImage& image = module->state().image;
    const auto get_transform = reinterpret_cast<GetTransformFn>(image.at(kRvaGetTransform));
    const auto get_parent = reinterpret_cast<GetParentFn>(image.at(kRvaGetParent));
    const auto get_go = reinterpret_cast<GetGameObjectFn>(image.at(kRvaGetGameObject));
    void* cursor = SafeGetTransform(get_transform, self);
    for (int depth = 0; depth < 7 && cursor; ++depth)
    {
        void* go = SafeGetGameObject(get_go, cursor);
        const wchar_t* wide_name = SafeNodeName(&module->state().bridge, go);
        const std::string name = WideToUtf8(wide_name);
        if (name == "BossHPBar" || name == "BossHPBar(Clone)" || name == "TopVerticalLayout" ||
            name == "TeamBtn(Clone)" || name == "TeamBtnContainer")
            is_boss = true;
        if (name == "GameInfo")
            is_main = true;
        cursor = SafeGetParent(get_parent, cursor);
    }
    return !is_boss && is_main;
}

void __fastcall BuffHudModule::on_buff_info_refresh(void* self, int entity_id, int flag)
{
    BuffHudModule* module = self_;
    if (!module)
        return;
    bool is_boss = false;
    if (IsPlayerBuffInfo(module, self, is_boss))
    {
        g_buff_info.store(self);
        static std::unordered_set<void*> seen_selfs;
        if (seen_selfs.find(self) == seen_selfs.end() && seen_selfs.size() < 8)
        {
            seen_selfs.insert(self);
            LogEvent(module->state_, "[BuffHud] RefreshValue(main) self=%p target=%p", self,
                Read<void*>(self, 0xA0, nullptr));
        }
    }
    else if (self && is_boss)
    {
        static bool logged_boss = false;
        if (!logged_boss)
        {
            logged_boss = true;
            LogEvent(module->state_, "[BuffHud] ignore boss buffinfo self=%p", self);
        }
    }
    if (module->refresh_trampoline_)
        rt::call_original<RefreshFn>(module->refresh_trampoline_, self, entity_id, flag);
}

void __fastcall BuffHudModule::on_buff_info_init(void* self, void* target)
{
    BuffHudModule* module = self_;
    if (!module)
        return;
    if (module->init_trampoline_)
        rt::call_original<InitFn>(module->init_trampoline_, self, target);
    bool is_boss = false;
    if (IsPlayerBuffInfo(module, self, is_boss))
    {
        g_buff_info.store(self);
        static bool logged = false;
        if (!logged)
        {
            logged = true;
            LogEvent(module->state_, "[BuffHud] InitValue(main) self=%p target=%p", self, target);
        }
    }
}

void __fastcall BuffHudModule::on_buff_icon_init2(void* self, void* data, int a, int b)
{
    BuffHudModule* module = self_;
    if (!module)
        return;
    if (self)
    {
        void* text = Read<void*>(self, 0x30, nullptr);
        g_icon_template.store(text);
        static int logged = 0;
        if (logged < 2)
        {
            ++logged;
            LogEvent(module->state_, "[BuffHud] icon init2 self=%p text=%p", self, text);
            LogChain(module, "icon2", self);
        }
    }
    if (module->init2_trampoline_)
        rt::call_original<IconInit2Fn>(module->init2_trampoline_, self, data, a, b);
}

void __fastcall BuffHudModule::on_buff_icon_init3(void* self, void* data, int a, int b, int c)
{
    BuffHudModule* module = self_;
    if (!module)
        return;
    if (self)
    {
        void* text = Read<void*>(self, 0x30, nullptr);
        g_icon_template.store(text);
        static int logged = 0;
        if (logged < 2)
        {
            ++logged;
            LogEvent(module->state_, "[BuffHud] icon init3 self=%p text=%p", self, text);
            LogChain(module, "icon3", self);
        }
    }
    if (module->init3_trampoline_)
        rt::call_original<IconInit3Fn>(module->init3_trampoline_, self, data, a, b, c);
}

int BuffHudModule::property_key(const char* name)
{
    const auto found = property_keys_.find(name);
    if (found != property_keys_.end())
        return found->second;
    const auto hash_fn = reinterpret_cast<HashFn>(state_.image.at(kRvaPropHash));
    if (!hash_fn || !name || !*name)
        return 0;
    struct alignas(8) FakeDescriptor
    {
        uint8_t pad[0x10];
        int32_t length;
        wchar_t text[96];
    } descriptor{};
    const int wide_len = MultiByteToWideChar(CP_UTF8, 0, name, -1, descriptor.text, 95);
    if (wide_len <= 1)
        return 0;
    descriptor.length = wide_len - 1;
    const int key = SafeHash(hash_fn, &descriptor);
    property_keys_.emplace(name, key);
    return key;
}

bool BuffHudModule::read_property(void* pd, const char* name, float& value)
{
    if (!pd)
        return false;
    const int key = property_key(name);
    if (key == 0)
        return false;
    const auto get_fn = reinterpret_cast<GetPropFn>(state_.image.at(kRvaPropGet));
    if (!get_fn)
        return false;
    float result = 0.0f;
    if (!SafeGetProp(get_fn, pd, key, &result))
        return false;
    value = result;
    return true;
}

void BuffHudModule::reset_overlay()
{
    if (overlay_text_ && Alive(overlay_text_))
    {
        const auto get_go = reinterpret_cast<GetGameObjectFn>(state_.image.at(kRvaGetGameObject));
        const auto set_active = reinterpret_cast<SetActiveFn>(state_.image.at(kRvaSetActive));
        if (get_go && set_active)
        {
            void* go = SafeGetGameObject(get_go, overlay_text_);
            if (Alive(go))
                SafeSetActive(set_active, go, false);
        }
    }
    overlay_text_ = nullptr;
    overlay_transform_ = nullptr;
    overlay_parent_ = nullptr;
    last_text_.clear();
}

namespace
{
bool BoundsInParent(const rt::GameImage& image, void* target, void* parent, Rect& out)
{
    const auto get_rect = reinterpret_cast<GetRectFn>(image.at(kRvaGetRect));
    const auto transform_point = reinterpret_cast<TransformPointFn>(image.at(kRvaTransformPoint));
    const auto inverse_point = reinterpret_cast<TransformPointFn>(image.at(kRvaInverseTransformPoint));
    const Rect r = SafeGetRect(get_rect, target);
    if (!(r.width > 0.0f && r.height > 0.0f))
        return false;
    float min_x = 0.0f, min_y = 0.0f, max_x = 0.0f, max_y = 0.0f;
    for (int i = 0; i < 4; ++i)
    {
        const Vec3 local{ r.x + ((i & 1) ? r.width : 0.0f), r.y + ((i & 2) ? r.height : 0.0f), 0.0f };
        Vec3 world{}, in_parent{};
        if (!SafeTransformPoint(transform_point, &world, target, &local) ||
            !SafeTransformPoint(inverse_point, &in_parent, parent, &world))
            return false;
        if (i == 0)
        {
            min_x = max_x = in_parent.x;
            min_y = max_y = in_parent.y;
        }
        else
        {
            if (in_parent.x < min_x) min_x = in_parent.x;
            if (in_parent.x > max_x) max_x = in_parent.x;
            if (in_parent.y < min_y) min_y = in_parent.y;
            if (in_parent.y > max_y) max_y = in_parent.y;
        }
    }
    out = Rect{ min_x, min_y, max_x - min_x, max_y - min_y };
    return out.width > 0.0f && out.height > 0.0f;
}

void PlaceOverlayBelowHpBar(BuffHudModule* module, void* overlay_transform, void* buff_info, const char* tag)
{
    if (!module || !overlay_transform || !buff_info)
        return;
    const rt::GameImage& image = module->state().image;
    const auto get_transform = reinterpret_cast<GetTransformFn>(image.at(kRvaGetTransform));
    const auto get_parent = reinterpret_cast<GetParentFn>(image.at(kRvaGetParent));
    const auto get_go = reinterpret_cast<GetGameObjectFn>(image.at(kRvaGetGameObject));
    const auto set_anchor_min = reinterpret_cast<SetVec2StructFn>(image.at(kRvaSetAnchorMin));
    const auto set_anchor_max = reinterpret_cast<SetVec2StructFn>(image.at(kRvaSetAnchorMax));
    const auto set_pivot = reinterpret_cast<SetVec2StructFn>(image.at(kRvaSetPivot));
    const auto set_pos = reinterpret_cast<SetVec3Fn>(image.at(kRvaSetAnchoredPosition3D));
    const auto set_size = reinterpret_cast<SetVec2StructFn>(image.at(kRvaSetSize));
    const auto get_rect = reinterpret_cast<GetRectFn>(image.at(kRvaGetRect));
    const auto component_by_name = reinterpret_cast<ComponentByNameFn>(image.at(kRvaComponentByName));
    const auto string_new = reinterpret_cast<StringNewFn>(image.at(kRvaStringNew));
    const auto get_hp_root = reinterpret_cast<GetterFn>(image.at(kRvaGameInfoGetHpBarRoot));
    const auto get_buff_root = reinterpret_cast<GetterFn>(image.at(kRvaGameInfoGetBuffRoot));

    void* buff_element = SafeGetTransform(get_transform, buff_info);
    void* layout = SafeGetParent(get_parent, buff_element);
    void* game_info = SafeGetParent(get_parent, layout);
    void* page = SafeGetParent(get_parent, game_info);
    void* parent = Alive(page) ? page : (Alive(game_info) ? game_info : (Alive(layout) ? layout : buff_element));
    if (!Alive(parent))
        return;

    void* info_comp = nullptr;
    void* game_info_go = SafeGetGameObject(get_go, game_info);
    if (game_info_go && component_by_name && string_new)
    {
        void* type_name = SafeStringNew(string_new, "MonoInLevelGameInfo");
        info_comp = SafeComponentByName(component_by_name, game_info_go, type_name);
    }
    if (!info_comp && game_info_go)
        info_comp = module->state().bridge.find_component(game_info_go, "MonoInLevelGameInfo");
    void* hp_root = SafeGetter(get_hp_root, info_comp);
    void* buff_root = SafeGetter(get_buff_root, info_comp);

    constexpr float kWidth = 560.0f;
    constexpr float kHeight = 40.0f;
    constexpr float kGap = 4.0f;
    Rect hp_rect{};
    const bool have_hp = Alive(hp_root) && BoundsInParent(image, hp_root, parent, hp_rect);
    Rect buff_rect{};
    const bool have_buff = Alive(buff_root) && BoundsInParent(image, buff_root, parent, buff_rect);
    if (!have_hp)
    {
        // Fallback: place below the native buff icon root.
        if (have_buff)
            hp_rect = buff_rect;
        else if (!BoundsInParent(image, buff_element, parent, hp_rect))
            return;
    }
    const Rect parent_rect = SafeGetRect(get_rect, parent);
    const float parent_cx = parent_rect.x + parent_rect.width * 0.5f;
    const float parent_cy = parent_rect.y + parent_rect.height * 0.5f;
    const float center_x = hp_rect.x + hp_rect.width * 0.5f;
    const float center_y = hp_rect.y - kGap - kHeight * 0.5f;
    SafeSetVec2(set_anchor_min, overlay_transform, Vec2{ 0.5f, 0.5f });
    SafeSetVec2(set_anchor_max, overlay_transform, Vec2{ 0.5f, 0.5f });
    SafeSetVec2(set_pivot, overlay_transform, Vec2{ 0.5f, 0.5f });
    SafeSetVec2(set_size, overlay_transform, Vec2{ kWidth, kHeight });
    const float pos[3] = { center_x - parent_cx, center_y - parent_cy, 0.0f };
    SafeSetVec3(set_pos, overlay_transform, pos);

    static int place_logs = 0;
    if (place_logs < 6)
    {
        ++place_logs;
        const wchar_t* parent_wide = SafeNodeName(&module->state().bridge, SafeGetGameObject(get_go, parent));
        const std::string parent_name = WideToUtf8(parent_wide);
        LogEvent(module->state(),
            "[BuffHud] place[%s] parent=%p name=%s comp=%p hpRoot=%p buffRoot=%p hpRect=(%.1f,%.1f,%.1f,%.1f) "
            "buffRect=(%.1f,%.1f,%.1f,%.1f) parentRect=(%.1f,%.1f,%.1f,%.1f) pos=(%.1f,%.1f)",
            tag, parent, parent_name.empty() ? "?" : parent_name.c_str(), info_comp, hp_root, buff_root,
            hp_rect.x, hp_rect.y, hp_rect.width, hp_rect.height,
            buff_rect.x, buff_rect.y, buff_rect.width, buff_rect.height,
            parent_rect.x, parent_rect.y, parent_rect.width, parent_rect.height, pos[0], pos[1]);
    }
}
}

void BuffHudModule::ensure_overlay()
{
    if (overlay_text_ && Alive(overlay_text_) && overlay_transform_ && Alive(overlay_transform_))
        return;
    overlay_text_ = nullptr;
    overlay_transform_ = nullptr;
    overlay_parent_ = nullptr;

    void* buff_info = g_buff_info.load();
    if (!buff_info)
        return;
    // 文本组件模板：优先用玩家槽位里的图标文本，否则用 InitData 捕获到的任意 MonoBuffIcon 文本。
    void* template_text = nullptr;
    void* slots = Read<void*>(buff_info, 0x98, nullptr);
    for (int i = 0; i < 8 && !Alive(template_text); ++i)
    {
        void* slot = ListItem(slots, i);
        if (!slot)
            continue;
        void* icon = Read<void*>(slot, 0x18, nullptr);
        if (!icon)
            continue;
        template_text = Read<void*>(icon, 0x30, nullptr);
    }
    if (!Alive(template_text))
        template_text = g_icon_template.load();
    if (!Alive(template_text))
    {
        static bool logged = false;
        if (!logged)
        {
            logged = true;
            LogEvent(state_, "[BuffHud] template missing icon=%p slots=%p", g_icon_template.load(),
                Read<void*>(buff_info, 0x98, nullptr));
        }
        return;
    }

    const rt::GameImage& image = state_.image;
    const auto get_transform = reinterpret_cast<GetTransformFn>(image.at(kRvaGetTransform));
    const auto clone = reinterpret_cast<CloneFn>(image.at(kRvaClone));
    const auto get_go = reinterpret_cast<GetGameObjectFn>(image.at(kRvaGetGameObject));
    const auto set_active = reinterpret_cast<SetActiveFn>(image.at(kRvaSetActive));
    const auto set_enabled = reinterpret_cast<SetEnabledFn>(image.at(kRvaSetEnabled));
    const auto set_color = reinterpret_cast<SetColorFn>(image.at(kRvaSetColor));
    const auto set_raycast = reinterpret_cast<SetRaycastFn>(image.at(kRvaSetRaycast));
    const auto set_anchor_min = reinterpret_cast<SetVec2StructFn>(image.at(kRvaSetAnchorMin));
    const auto set_anchor_max = reinterpret_cast<SetVec2StructFn>(image.at(kRvaSetAnchorMax));
    const auto set_pivot = reinterpret_cast<SetVec2StructFn>(image.at(kRvaSetPivot));
    const auto set_pos = reinterpret_cast<SetVec3Fn>(image.at(kRvaSetAnchoredPosition3D));
    const auto set_size = reinterpret_cast<SetVec2StructFn>(image.at(kRvaSetSize));
    if (!get_transform || !clone)
        return;

    // 挂到页面根节点（GrpMainPage）下，避开 BuffElement/Content/Layout 上的 LayoutGroup；
    // 位置由 PlaceOverlayBelowHpBar 根据 HP 条 RectTransform 计算，放在血条下方。
    const auto get_parent = reinterpret_cast<GetParentFn>(image.at(kRvaGetParent));
    void* buff_element_transform = SafeGetTransform(get_transform, buff_info);
    void* layout_transform = SafeGetParent(get_parent, buff_element_transform);
    void* game_info_transform = SafeGetParent(get_parent, layout_transform);
    void* page_transform = SafeGetParent(get_parent, game_info_transform);
    void* parent = Alive(page_transform) ? page_transform
        : (Alive(game_info_transform) ? game_info_transform
            : (Alive(layout_transform) ? layout_transform : buff_element_transform));
    const char* parent_source = Alive(page_transform) ? "grpmainpage"
        : (Alive(game_info_transform) ? "gameinfo" : "fallback");
    if (!Alive(parent))
    {
        static bool logged = false;
        if (!logged)
        {
            logged = true;
            LogEvent(state_, "[BuffHud] parent missing buffInfo=%p template=%p", buff_info, template_text);
        }
        return;
    }
    LogEvent(state_, "[BuffHud] parent=%p source=%s template=%p buffElement=%p", parent, parent_source,
        template_text, buff_element_transform);
    void* clone_text = SafeClone(clone, template_text, parent);
    if (!Alive(clone_text))
    {
        static bool logged = false;
        if (!logged)
        {
            logged = true;
            LogEvent(state_, "[BuffHud] clone failed template=%p parent=%p", template_text, parent);
        }
        return;
    }

    if (get_go && set_active)
    {
        void* go = SafeGetGameObject(get_go, clone_text);
        if (Alive(go))
            SafeSetActive(set_active, go, true);
    }
    SafeSetEnabled(set_enabled, clone_text, true);
    SafeSetRaycast(set_raycast, clone_text, false);
    if (const auto set_font_size = reinterpret_cast<SetFontSizeFn>(image.at(kRvaSetFontSize)))
    {
        if (set_font_size)
        {
            // 调用失败不影响后续显示
            set_font_size(clone_text, 24, nullptr);
        }
    }
    const Rgba white{ 1.0f, 1.0f, 1.0f, 1.0f };
    SafeSetColor(set_color, clone_text, &white);
    void* transform = SafeGetTransform(get_transform, clone_text);
    if (transform)
    {
        overlay_transform_ = transform;
        PlaceOverlayBelowHpBar(this, transform, buff_info, "create");
    }
    overlay_text_ = clone_text;
    overlay_parent_ = parent;
    LogEvent(state_, "[BuffHud] overlay created text=%p transform=%p parent=%p", clone_text, overlay_transform_, parent);
}

void BuffHudModule::update_overlay(const std::string& text)
{
    if (!overlay_text_ || !Alive(overlay_text_))
        return;
    const auto get_go = reinterpret_cast<GetGameObjectFn>(state_.image.at(kRvaGetGameObject));
    const auto set_active = reinterpret_cast<SetActiveFn>(state_.image.at(kRvaSetActive));
    if (text.empty())
    {
        if (get_go && set_active)
        {
            void* go = SafeGetGameObject(get_go, overlay_text_);
            if (Alive(go))
                SafeSetActive(set_active, go, false);
        }
        last_text_.clear();
        return;
    }
    if (text == last_text_)
        return;
    static bool text_logged = false;
    if (!text_logged && !text.empty())
    {
        text_logged = true;
        LogEvent(state_, "[BuffHud] text: %s", text.c_str());
    }
    const auto string_new = reinterpret_cast<StringNewFn>(state_.image.at(kRvaStringNew));
    const auto set_text = reinterpret_cast<SetTextFn>(state_.image.at(kRvaSetText));
    if (!string_new || !set_text)
        return;
    if (get_go && set_active)
    {
        void* go = SafeGetGameObject(get_go, overlay_text_);
        if (Alive(go))
            SafeSetActive(set_active, go, true);
    }
    void* managed = SafeStringNew(string_new, text.c_str());
    if (managed)
    {
        SafeSetText(set_text, overlay_text_, managed);
        last_text_ = text;
    }
}

void BuffHudModule::build_text(std::string& out)
{
    out.clear();
    void* buff_info = g_buff_info.load();
    if (!buff_info)
        return;
    void* target = Read<void*>(buff_info, 0xA0, nullptr);
    if (!target)
        return;
    void* comp_a = Read<void*>(target, 0x198, nullptr);
    if (!comp_a)
        return;
    void* comp_b = Read<void*>(comp_a, 0x70, nullptr);
    if (!comp_b)
        return;
    void* comp_c = Read<void*>(comp_b, 0x28, nullptr);
    if (!comp_c)
        return;
    void* mgr = Read<void*>(comp_c, 0x160, nullptr);
    if (!mgr)
        return;
    void* list = Read<void*>(mgr, 0x1B0, nullptr);
    if (!list)
        return;

    const int32_t count = Read<int32_t>(list, 0x18, 0);
    if (count <= 0 || count > 128)
        return;

    struct Entry
    {
        std::string key;
        std::string label;
        float duration = 0.0f;
        std::string detail;
    };
    struct ModRef
    {
        void* pd = nullptr;
        std::string name;
    };

    float max_hp = 0.0f;
    std::vector<ModRef> mods;
    mods.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        void* mod = ListItem(list, i);
        if (!mod)
            continue;
        ModRef ref{};
        void* cfg = Read<void*>(mod, 0x98, nullptr);
        if (cfg)
            ref.name = ReadManagedString(Read<void*>(cfg, 0xB0, nullptr));
        void* ccd = Read<void*>(mod, 0x70, nullptr);
        if (ccd)
            ref.pd = Read<void*>(ccd, 0x50, nullptr);
        if (!ref.pd)
            continue;
        float value = 0.0f;
        if (max_hp <= 0.0f && read_property(ref.pd, "FIGHT_PROP_MAX_HP", value) && value > 0.0f)
            max_hp = value;
        mods.push_back(std::move(ref));
    }

    const ULONGLONG now = GetTickCount64();
    std::unordered_map<std::string, Entry> entries;
    auto add = [&entries](const std::string& key, const std::string& label, float duration, const std::string& detail)
    {
        if (duration <= 0.0f || duration > 600.0f)
            return;
        if (entries.find(key) == entries.end())
            entries.emplace(key, Entry{ key, label, duration, detail });
    };
    auto prop = [this](void* pd, const char* name, float& value)
    {
        return read_property(pd, name, value);
    };

    // 通用分类：按 modifier 的属性/名称关键词归类为 护盾/攻击力/精通/增伤/治疗/速度，
    // 不依赖逐个 Buff 手动映射。
    static std::unordered_map<std::string, std::pair<std::string, float>> classify_cache;
    for (const ModRef& ref : mods)
    {
        const std::string& name = ref.name;
        if (name.empty())
            continue;
        std::string label;
        float duration = 0.0f;
        const auto cached = classify_cache.find(name);
        if (cached != classify_cache.end())
        {
            label = cached->second.first;
            duration = cached->second.second;
        }
        else
        {
            float v = 0.0f;
            auto nz = [&](const char* p)
            {
                float x = 0.0f;
                return prop(ref.pd, p, x) && x != 0.0f;
            };
            auto has_word = [&](const char* w) { return name.find(w) != std::string::npos; };

            if (has_word("WarmField"))
            {
                // 班尼特圈：持续时间不在 modifier 属性里，按技能固定时长处理。
                label = "攻击力";
                duration = 12.0f;
            }
            else if (prop(ref.pd, "ShieldTime", v) && v > 0.0f)
            {
                label = "护盾";
                duration = v;
            }
            else
            {
                static const char* const kDurationProps[] = {
                    "Time", "Duration", "DurationForTeam", "duration", "BuffDura", "Dura",
                    "AvatarChangeHP_Duration",
                };
                for (const char* pname : kDurationProps)
                {
                    float d = 0.0f;
                    if (prop(ref.pd, pname, d) && d > 0.5f && d <= 120.0f)
                    {
                        duration = d;
                        break;
                    }
                }
                if (duration > 0.0f)
                {
                    if (nz("AttackUpRatio") || nz("HP2ATK_Ratio2") || nz("AttackUpCache") ||
                        nz("MaxHPTransformRatio") || nz("MaxHPTransformRatioForTeam") ||
                        nz("AttackTransferRatio") || nz("ExtraAttackRatio") || nz("MaxTransRatio") ||
                        nz("Bennett_WarmField_BaseAttack") || has_word("Atk") || has_word("Attack"))
                        label = "攻击力";
                    else if (nz("MaxMasteryUp") || nz("MasteryUpCache") || nz("ElemMastery") ||
                        has_word("Mastery") || has_word("Deshret"))
                        label = "精通";
                    else if (nz("DamageRate1") || nz("OffstageRatio") || nz("ExtraDMGRatio") ||
                        nz("ElementDamageUp") || nz("ElementalBurstDMG") || nz("PermanentSkill_2_DMGRatio") ||
                        nz("AddHurtDelta") || nz("StarHurtDelta") || nz("SelfElementUp") ||
                        has_word("Damage") || has_word("Dmg") || has_word("Hurt"))
                        label = "增伤";
                    else if (nz("HPRatio") || nz("HPTreshhold") || nz("HealIntervalRatio_Max") ||
                        nz("MaxHP2HealIntervalRatio") || has_word("Heal"))
                        label = "治疗";
                    else if (has_word("Speed") || has_word("Sprint"))
                        label = "速度";
                    else if (has_word("Shield"))
                        label = "护盾";
                }
            }
            classify_cache.emplace(name, std::make_pair(label, duration));
        }
        if (label.empty() || duration <= 0.0f)
            continue;
        // 同类合并，保留剩余时间最长的一条。
        const auto existing = entries.find(label);
        if (existing == entries.end())
            entries.emplace(label, Entry{ label, label, duration, "" });
        else if (duration > existing->second.duration)
            existing->second.duration = duration;
    }

    std::vector<Entry> active;
    active.reserve(entries.size());
    for (const auto& pair : entries)
    {
        const Entry& e = pair.second;
        auto start = starts_.find(e.key);
        if (start == starts_.end())
        {
            starts_.emplace(e.key, now);
            start = starts_.find(e.key);
        }
        const float elapsed = static_cast<float>(now - start->second) / 1000.0f;
        const float remaining = e.duration - elapsed;
        if (remaining <= 0.0f)
        {
            starts_.erase(e.key);
            continue;
        }
        active.push_back(e);
        active.back().duration = remaining;
    }
    // 不因暂时看不到 modifier 就清除起始时间，避免远离/切换视角后重新计时。
    for (auto it = starts_.begin(); it != starts_.end();)
    {
        if (now - it->second > 600000ULL)
            it = starts_.erase(it);
        else
            ++it;
    }
    if (active.empty())
        return;
    static bool build_logged = false;
    if (!build_logged)
    {
        build_logged = true;
        LogEvent(state_, "[BuffHud] scan count=%d mods=%d entries=%d active=%d maxHp=%.0f", count,
            static_cast<int>(mods.size()), static_cast<int>(entries.size()), static_cast<int>(active.size()), max_hp);
    }
    std::sort(active.begin(), active.end(), [](const Entry& a, const Entry& b)
    {
        return a.duration < b.duration;
    });
    // 缩略显示：短标签 + 倒计时，保留游戏原生 Buff 图标。
    char line[128]{};
    std::string signature;
    for (std::size_t i = 0; i < active.size(); ++i)
    {
        std::snprintf(line, sizeof(line), "%s%s%.1fs", i == 0 ? "" : "  ", active[i].label.c_str(), active[i].duration);
        out += line;
        signature += active[i].key;
        signature += '|';
    }
    static std::string last_signature;
    if (signature != last_signature)
    {
        last_signature = signature;
        LogEvent(state_, "[BuffHud] entries: %s", out.c_str());
    }
}

void BuffHudModule::tick()
{
    if (!ready_)
        return;
    std::string text;
    build_text(text);
    static ULONGLONG last_nonempty = 0;
    if (!text.empty())
    {
        last_nonempty = GetTickCount64();
    }
    else if (last_nonempty != 0 && GetTickCount64() - last_nonempty < 2000 && !last_text_.empty())
    {
        // 切换角色时 modifier 列表会短暂为空，保留上一帧文本 2 秒避免闪烁消失。
        text = last_text_;
    }
    ensure_overlay();
    if (overlay_transform_ && Alive(overlay_transform_))
    {
        static ULONGLONG last_place = 0;
        const ULONGLONG now = GetTickCount64();
        if (now - last_place > 2000)
        {
            last_place = now;
            PlaceOverlayBelowHpBar(this, overlay_transform_, g_buff_info.load(), "tick");
        }
    }
    update_overlay(text);
}
}
