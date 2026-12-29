#pragma once

#include <mutex>

namespace citlali::contract
{
struct SharedConfig;
}

namespace citlali::rt
{
// Output is enabled only when the launcher turns on verbose_log.
// Regardless of verbose_log, every line is appended to `<config dir>\island.log`
// once `open_file` has been called so the toolbox diagnostics page can show it.
class RuntimeLog
{
public:
    explicit RuntimeLog(const contract::SharedConfig& config) : config_(config) {}
    ~RuntimeLog();

    RuntimeLog(const RuntimeLog&) = delete;
    RuntimeLog& operator=(const RuntimeLog&) = delete;

    /// 打开与插件配置文件同目录的 island.log（追加写入；旧日志过大时轮转为 .old）。
    void open_file(const wchar_t* config_path);
    void close_file();

    /// 无论是否开启调试日志都会写入日志文件，用于启动摘要与警告。
    void event(std::string_view text) const;

    void line(std::string_view text) const;
    void wide(const wchar_t* text) const;
    void managed(const void* string) const;
    void format(const char* format, ...) const;

private:
    bool enabled() const noexcept;
    void write_file(std::string_view text) const;

    const contract::SharedConfig& config_;
    mutable std::mutex file_mutex_;
    void* file_ = nullptr;
};
}
