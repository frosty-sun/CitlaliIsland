#include "plugin.h"

namespace citlali::rt
{
namespace
{
constexpr ULONGLONG kMaxLogBytes = 1536 * 1024;
constexpr wchar_t kLogFileName[] = L"island.log";

std::wstring config_directory(const wchar_t* config_path)
{
    if (!config_path || config_path[0] == 0)
        return {};
    std::wstring path(config_path);
    const std::size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
        return {};
    return path.substr(0, slash);
}

std::string timestamp_prefix()
{
    SYSTEMTIME time{};
    GetLocalTime(&time);
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "[%02u:%02u:%02u.%03u] ",
        static_cast<unsigned>(time.wHour),
        static_cast<unsigned>(time.wMinute),
        static_cast<unsigned>(time.wSecond),
        static_cast<unsigned>(time.wMilliseconds));
    return buffer;
}

void append_utf8(std::string& out, const wchar_t* text)
{
    if (!text || text[0] == 0)
        return;
    const int length = static_cast<int>(std::wcslen(text));
    if (length <= 0)
        return;
    const int needed = WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
        return;
    const std::size_t offset = out.size();
    out.resize(offset + static_cast<std::size_t>(needed));
    WideCharToMultiByte(CP_UTF8, 0, text, length, out.data() + offset, needed, nullptr, nullptr);
}
}

RuntimeLog::~RuntimeLog()
{
    close_file();
}

void RuntimeLog::open_file(const wchar_t* config_path)
{
    std::lock_guard<std::mutex> lock(file_mutex_);
    if (file_)
    {
        CloseHandle(static_cast<HANDLE>(file_));
        file_ = nullptr;
    }

    const std::wstring dir = config_directory(config_path);
    if (dir.empty())
        return;
    const std::wstring path = dir + L"\\" + kLogFileName;

    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes))
    {
        const ULONGLONG size = (static_cast<ULONGLONG>(attributes.nFileSizeHigh) << 32)
            | attributes.nFileSizeLow;
        if (size >= kMaxLogBytes)
        {
            const std::wstring old_path = path + L".old";
            MoveFileExW(path.c_str(), old_path.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
    }

    const HANDLE handle = CreateFileW(path.c_str(), FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return;
    file_ = handle;
}

void RuntimeLog::close_file()
{
    std::lock_guard<std::mutex> lock(file_mutex_);
    if (file_)
    {
        CloseHandle(static_cast<HANDLE>(file_));
        file_ = nullptr;
    }
}

void RuntimeLog::write_file(std::string_view text) const
{
    std::lock_guard<std::mutex> lock(file_mutex_);
    if (!file_)
        return;

    std::string line;
    line.reserve(text.size() + 32);
    line += timestamp_prefix();
    line.append(text.data(), text.size());
    line += "\r\n";
    DWORD written = 0;
    WriteFile(static_cast<HANDLE>(file_), line.data(),
        static_cast<DWORD>(line.size()), &written, nullptr);
}

void RuntimeLog::event(std::string_view text) const
{
    write_file(text);
}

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
    write_file(text);
}

void RuntimeLog::wide(const wchar_t* text) const
{
    if (!enabled() || !text)
        return;
    std::wcout << text << L'\n';
    std::wcout.flush();
    std::string utf8;
    append_utf8(utf8, text);
    write_file(utf8);
}

void RuntimeLog::managed(const void* string) const
{
    if (!enabled() || !string)
        return;
    const wchar_t* text = managed::string_text(string);
    std::wcout << text << L'\n';
    std::wcout.flush();
    std::string utf8;
    append_utf8(utf8, text);
    write_file(utf8);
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
    write_file(std::string_view(message, capped));
}
}
