#include "plugin.h"

namespace citlali::rt
{
bool RuntimeLog::enabled() const noexcept
{
    return config_.verbose_log;
}

void RuntimeLog::line(std::string_view text) const
{
    if (!enabled())
        return;
    std::cout.write(text.data(), static_cast<std::streamsize>(text.size()));
    std::cout.put('\n');
    std::cout.flush();
}

void RuntimeLog::wide(const wchar_t* text) const
{
    if (!enabled() || !text)
        return;
    std::wcout << text << L'\n';
    std::wcout.flush();
}

void RuntimeLog::managed(const void* string) const
{
    if (!enabled() || !string)
        return;
    std::wcout << managed::string_text(string) << L'\n';
    std::wcout.flush();
}

void RuntimeLog::format(const char* format, ...) const
{
    if (!enabled())
        return;

    char message[512];
    va_list list;
    va_start(list, format);
    const int size = std::vsnprintf(message, sizeof(message), format, list);
    va_end(list);
    if (size <= 0)
        return;
    const std::size_t capped = static_cast<std::size_t>(size) < sizeof(message)
        ? static_cast<std::size_t>(size)
        : sizeof(message) - 1;
    std::cout.write(message, static_cast<std::streamsize>(capped));
    std::cout.put('\n');
    std::cout.flush();
}
}
