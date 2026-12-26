#include "plugin.h"

namespace citlali::rt
{
bool SceneGuard::is_whitelisted(const wchar_t* text) noexcept
{
    for (const wchar_t* uid : client::data::kGuardWhitelist)
    {
        if (std::wcsstr(text, uid) != nullptr)
            return true;
    }
    return false;
}

void SceneGuard::recolor(const void* watermark_text) noexcept
{
    wchar_t* chars = const_cast<wchar_t*>(managed::string_text(watermark_text));
    if (!chars)
        return;

    const std::wstring_view source(chars);
    const std::size_t color_length = std::wcslen(client::data::kGuardedColor);
    std::size_t cursor = 0;
    while (cursor < source.size())
    {
        const std::size_t hit = source.find(client::data::kGuardedColor, cursor);
        if (hit == std::wstring_view::npos)
            break;
        std::memcpy(chars + hit, client::data::kTrustedColor, color_length * sizeof(wchar_t));
        cursor = hit + color_length;
    }
}

bool SceneGuard::update(const void* watermark_text)
{
    const bool was_guarded = guarded_.load();
    const wchar_t* chars = managed::string_text(watermark_text);
    bool next_guarded = false;

    if (chars)
    {
        const std::wstring_view text(chars);
        if (text.find(L"GUID") != std::wstring_view::npos)
        {
            next_guarded = !is_whitelisted(chars);
            if (!next_guarded)
                recolor(watermark_text);
        }
    }

    guarded_.store(next_guarded);
    if (next_guarded)
    {
        log_.line("Resist state detected");
    }
    else if (was_guarded)
        log_.line("Resist lifted");
    return next_guarded;
}
}
