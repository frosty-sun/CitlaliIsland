#pragma once

namespace citlali::rt
{
class RuntimeLog;

// Tracks whether the UID watermark contains a Beyond (千星奇域) GUID and
// suppresses most client hooks while guarded, unless the UID is whitelisted.
class SceneGuard
{
public:
    explicit SceneGuard(const RuntimeLog& log) : log_(log) {}

    bool guarded() const noexcept { return guarded_.load(); }

    // Returns true when the current scene becomes guarded.
    bool update(const void* watermark_text);

private:
    static bool is_whitelisted(const wchar_t* text) noexcept;
    static void recolor(const void* watermark_text) noexcept;

    const RuntimeLog& log_;
    std::atomic<bool> guarded_{ false };
};
}
