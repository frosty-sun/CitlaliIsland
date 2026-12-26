#pragma once

namespace citlali::managed
{
// Raw field offsets of the IL2CPP runtime objects touched by the plugin.
// Using offsets instead of mirrored struct definitions keeps the interop layer
// independent from generated game headers.
inline constexpr std::size_t kStringCharsOffset = 0x14;
inline constexpr std::size_t kArrayLengthOffset = 0x18;
inline constexpr std::size_t kArrayPayloadOffset = 0x20;
inline constexpr std::size_t kListArrayOffset = 0x10;
inline constexpr std::size_t kListSizeOffset = 0x18;
inline constexpr std::size_t kListVersionOffset = 0x1C;

inline constexpr std::size_t kPaimonEntrySize = 0x28;
inline constexpr std::size_t kPaimonEntryTypeOffset = 0x00;
inline constexpr std::size_t kPaimonTeyvatFieldOffset = 0x20;
inline constexpr int32_t kPaimonEntryBeyondMall = 38;
inline constexpr int32_t kPaimonEntryBeyondRecommended = 41;
inline constexpr int32_t kTeyvatListMain = 1;
inline constexpr int32_t kTeyvatListUgcFold = 2;

enum class InputDevice : std::int32_t
{
    TouchScreen = 0,
    KeyboardWithTouch = 1,
    KeyboardWithMouse = 2,
    Joypad = 3,
};

inline const wchar_t* string_text(const void* string) noexcept
{
    if (!string)
        return nullptr;
    return reinterpret_cast<const wchar_t*>(
        static_cast<const uint8_t*>(string) + kStringCharsOffset);
}

inline bool string_contains(const void* string, const wchar_t* needle) noexcept
{
    const wchar_t* text = string_text(string);
    return text && needle && std::wcsstr(text, needle) != nullptr;
}

inline void* list_array(const void* list) noexcept
{
    return *reinterpret_cast<void* const*>(
        static_cast<const uint8_t*>(list) + kListArrayOffset);
}

inline int list_size(const void* list) noexcept
{
    return *reinterpret_cast<const int*>(
        static_cast<const uint8_t*>(list) + kListSizeOffset);
}

inline void set_list_size(void* list, int size) noexcept
{
    *reinterpret_cast<int*>(static_cast<uint8_t*>(list) + kListSizeOffset) = size;
}

inline int list_version(const void* list) noexcept
{
    return *reinterpret_cast<const int*>(
        static_cast<const uint8_t*>(list) + kListVersionOffset);
}

inline void set_list_version(void* list, int version) noexcept
{
    *reinterpret_cast<int*>(static_cast<uint8_t*>(list) + kListVersionOffset) = version;
}

inline void* read_pointer(const void* base, std::size_t offset) noexcept
{
    void* value = nullptr;
    std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
    return value;
}

inline void* read_pointer(const void* object) noexcept
{
    return object ? read_pointer(object, 0) : nullptr;
}

inline uint8_t* array_payload(void* array) noexcept
{
    return static_cast<uint8_t*>(array) + kArrayPayloadOffset;
}

inline std::size_t array_capacity(const void* array) noexcept
{
    return *reinterpret_cast<const std::size_t*>(
        static_cast<const uint8_t*>(array) + kArrayLengthOffset);
}

template <typename T>
inline T read_value(const uint8_t* address) noexcept
{
    T value{};
    std::memcpy(&value, address, sizeof(T));
    return value;
}

template <typename T>
inline void write_value(uint8_t* address, T value) noexcept
{
    std::memcpy(address, &value, sizeof(T));
}

// Managed List<T>.RemoveAll semantics implemented directly over the runtime
// layout so element access does not depend on layout mirror classes.
template <typename T, typename DropPredicate>
void remove_from_list(void* list, DropPredicate&& should_drop)
{
    if (!list)
        return;

    void* array = list_array(list);
    const int count = list_size(list);
    if (!array || count <= 0 || static_cast<std::size_t>(count) > array_capacity(array))
        return;

    uint8_t* elements = array_payload(array);
    int kept = 0;
    for (int index = 0; index < count; ++index)
    {
        uint8_t* source = elements + static_cast<std::size_t>(index) * sizeof(T);
        const T item = read_value<T>(source);
        if (should_drop(item))
            continue;
        if (kept != index)
        {
            std::memcpy(
                elements + static_cast<std::size_t>(kept) * sizeof(T),
                source,
                sizeof(T));
        }
        ++kept;
    }

    if (kept == count)
        return;

    for (int index = kept; index < count; ++index)
        std::memset(elements + static_cast<std::size_t>(index) * sizeof(T), 0, sizeof(T));

    set_list_size(list, kept);
    set_list_version(list, list_version(list) + 1);
}
}
