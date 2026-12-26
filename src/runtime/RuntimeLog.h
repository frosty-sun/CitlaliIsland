#pragma once

namespace citlali::contract
{
struct SharedConfig;
}

namespace citlali::rt
{
// Output is enabled only when the launcher turns on verbose_log.
class RuntimeLog
{
public:
    explicit RuntimeLog(const contract::SharedConfig& config) : config_(config) {}

    void line(std::string_view text) const;
    void wide(const wchar_t* text) const;
    void managed(const void* string) const;
    void format(const char* format, ...) const;

private:
    bool enabled() const noexcept;

    const contract::SharedConfig& config_;
};
}
