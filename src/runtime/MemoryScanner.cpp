#include "plugin.h"

namespace citlali::rt
{
namespace
{
constexpr uint8_t kWildcard = 0x00;
constexpr uint8_t kLiteral = 0xFF;

bool decode_token(std::string_view token, uint8_t& value, uint8_t& mask) noexcept
{
    if (token == "?" || token == "??")
    {
        value = 0;
        mask = kWildcard;
        return true;
    }
    if (token.empty())
        return false;

    unsigned parsed = 0;
    for (char ch : token)
    {
        unsigned digit = 0;
        if (ch >= '0' && ch <= '9')
        {
            digit = static_cast<unsigned>(ch - '0');
        }
        else if (ch >= 'a' && ch <= 'f')
        {
            digit = static_cast<unsigned>(ch - 'a' + 10);
        }
        else if (ch >= 'A' && ch <= 'F')
        {
            digit = static_cast<unsigned>(ch - 'A' + 10);
        }
        else
        {
            return false;
        }
        parsed = (parsed << 4) | digit;
    }

    value = static_cast<uint8_t>(parsed);
    mask = kLiteral;
    return true;
}

bool readable(const MEMORY_BASIC_INFORMATION& info) noexcept
{
    constexpr DWORD kReadable = PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_READWRITE | PAGE_READONLY;
    const bool committed = info.State == MEM_COMMIT;
    const bool safe = (info.Protect & PAGE_GUARD) == 0;
    return committed && safe && (info.Protect & kReadable) != 0;
}

std::span<const uint8_t> clamp_region(const MEMORY_BASIC_INFORMATION& info, uintptr_t low, uintptr_t high) noexcept
{
    const uintptr_t begin = reinterpret_cast<uintptr_t>(info.BaseAddress);
    const uintptr_t end = begin + info.RegionSize;
    const uintptr_t first = begin > low ? begin : low;
    const uintptr_t last = end < high ? end : high;
    if (last <= first)
    {
        return {};
    }
    return { reinterpret_cast<const uint8_t*>(first), static_cast<std::size_t>(last - first) };
}

const uint8_t* find_pattern(
    std::span<const uint8_t> haystack,
    std::span<const uint8_t> needle) noexcept
{
    if (needle.empty())
        return haystack.data();
    if (haystack.size() < needle.size())
        return nullptr;

    std::size_t position = 0;
    const std::size_t last_start = haystack.size() - needle.size();
    while (position <= last_start)
    {
        const auto* base = haystack.data() + position;
        const std::size_t searchable = last_start - position + 1;
        const void* first = std::memchr(base, needle[0], searchable);
        if (!first)
            return nullptr;
        const auto* hit = static_cast<const uint8_t*>(first);
        if (needle.size() == 1 || std::memcmp(hit + 1, needle.data() + 1, needle.size() - 1) == 0)
            return hit;
        position = static_cast<std::size_t>(hit - haystack.data()) + 1;
    }
    return nullptr;
}
}

Signature::Signature(std::string_view text)
{
    std::size_t cursor = 0;
    while (cursor < text.size())
    {
        while (cursor < text.size() && text[cursor] == ' ')
            ++cursor;
        if (cursor >= text.size())
            break;
        const std::size_t begin = cursor;
        while (cursor < text.size() && text[cursor] != ' ')
            ++cursor;

        uint8_t value = 0;
        uint8_t mask = 0;
        if (!decode_token(text.substr(begin, cursor - begin), value, mask))
        {
            value = 0;
            mask = kWildcard;
        }
        bytes_.push_back(value);
        mask_.push_back(mask);
    }

    std::size_t best_start = 0;
    std::size_t best_count = 0;
    std::size_t current_start = 0;
    std::size_t current_count = 0;
    mask_.push_back(kWildcard);
    for (std::size_t index = 0; index < mask_.size(); ++index)
    {
        if (mask_[index] == kLiteral)
        {
            if (current_count == 0)
                current_start = index;
            ++current_count;
            continue;
        }
        if (current_count > best_count)
        {
            best_start = current_start;
            best_count = current_count;
        }
        current_count = 0;
    }
    mask_.pop_back();

    anchor_offset_ = best_start;
    if (best_count != 0)
    {
        anchor_.assign(bytes_.begin() + static_cast<std::ptrdiff_t>(best_start),
            bytes_.begin() + static_cast<std::ptrdiff_t>(best_start + best_count));
    }
}

bool Signature::matches_at(std::span<const uint8_t> region, std::size_t offset) const noexcept
{
    const uint8_t* candidate = region.data() + offset;
    for (std::size_t index = 0; index < bytes_.size(); ++index)
    {
        if (mask_[index] != 0 && candidate[index] != bytes_[index])
            return false;
    }
    return true;
}

const uint8_t* Signature::search_region(std::span<const uint8_t> region) const noexcept
{
    if (region.size() < bytes_.size())
        return nullptr;

    const std::size_t length = bytes_.size();
    if (anchor_.empty())
    {
        for (std::size_t offset = 0; offset + length <= region.size(); ++offset)
        {
            if (matches_at(region, offset))
                return region.data() + offset;
        }
        return nullptr;
    }

    std::size_t from = 0;
    const std::size_t anchor_length = anchor_.size();
    while (from + anchor_length <= region.size())
    {
        const uint8_t* hit = find_pattern(
            region.subspan(from), std::span<const uint8_t>(anchor_.data(), anchor_length));
        if (!hit)
            break;
        const std::size_t hit_offset = static_cast<std::size_t>(hit - region.data());
        if (hit_offset >= anchor_offset_)
        {
            const std::size_t candidate = hit_offset - anchor_offset_;
            if (candidate + length <= region.size() && matches_at(region, candidate))
                return hit - anchor_offset_;
        }
        from = hit_offset + 1;
    }
    return nullptr;
}

const void* Signature::search(const GameImage& image) const
{
    if (bytes_.empty() || !image.ready() || image.span() == 0)
        return nullptr;

    const uintptr_t low = image.base();
    const uintptr_t high = low + image.span();
    for (uintptr_t cursor = low; cursor < high;)
    {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<LPCVOID>(cursor), &info, sizeof(info)))
            break;

        const uintptr_t next = reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize;
        if (readable(info))
        {
            const std::span<const uint8_t> region = clamp_region(info, low, high);
            if (const uint8_t* found = search_region(region))
                return found;
        }

        if (next <= cursor)
            break;
        cursor = next;
    }
    return nullptr;
}

void* follow_relative(const void* instruction, int displacement_offset, int instruction_size)
{
    if (!instruction)
        return nullptr;

    int32_t delta = 0;
    __try
    {
        std::memcpy(&delta,
            static_cast<const uint8_t*>(instruction) + displacement_offset,
            sizeof(delta));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }

    intptr_t target = reinterpret_cast<intptr_t>(instruction) + instruction_size;
    target += static_cast<intptr_t>(delta);
    return reinterpret_cast<void*>(target);
}

DWORD read_dword(const void* base, std::ptrdiff_t displacement)
{
    if (!base)
        return 0;

    DWORD value = 0;
    __try
    {
        const auto* address = static_cast<const uint8_t*>(base) + displacement;
        std::memcpy(&value, address, sizeof(value));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    return value;
}

bool looks_like_call(const void* address)
{
    return address && *static_cast<const uint8_t*>(address) == 0xE8;
}
}
