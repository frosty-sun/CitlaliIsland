#include "plugin.h"

#ifndef CITLALI_ISLAND_VERSION
#define CITLALI_ISLAND_VERSION "unknown"
#endif

namespace citlali::app
{
namespace
{
constexpr std::uint32_t kSchema = 1;

void append_escaped(std::string& out, std::string_view value)
{
    out.push_back('"');
    for (const char ch : value)
    {
        const unsigned char code = static_cast<unsigned char>(ch);
        switch (ch)
        {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (code < 0x20)
            {
                char buffer[8]{};
                std::snprintf(buffer, sizeof(buffer), "\\u%04X", static_cast<unsigned>(code));
                out += buffer;
            }
            else
            {
                out.push_back(ch);
            }
            break;
        }
    }
    out.push_back('"');
}

void append_bool(std::string& out, bool value)
{
    out += value ? "true" : "false";
}

std::string format_rva(DWORD rva)
{
    char buffer[16]{};
    std::snprintf(buffer, sizeof(buffer), "0x%08lX", static_cast<unsigned long>(rva));
    return buffer;
}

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

std::string local_timestamp()
{
    SYSTEMTIME time{};
    GetLocalTime(&time);
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "%04u-%02u-%02u %02u:%02u:%02u",
        static_cast<unsigned>(time.wYear),
        static_cast<unsigned>(time.wMonth),
        static_cast<unsigned>(time.wDay),
        static_cast<unsigned>(time.wHour),
        static_cast<unsigned>(time.wMinute),
        static_cast<unsigned>(time.wSecond));
    return buffer;
}
}

bool write_diagnostics(const DiagnosticsInput& input)
{
    const std::wstring directory = config_directory(input.header.config_path);
    if (directory.empty())
        return false;

    const contract::SharedConfig& config = input.config;
    const client::OffsetReport& report = input.report;

    std::string json;
    json.reserve(16384);
    json += "{\n";
    json += "  \"schema\": " + std::to_string(kSchema) + ",\n";
    json += "  \"plugin_version\": ";
    append_escaped(json, CITLALI_ISLAND_VERSION);
    json += ",\n";
    json += "  \"timestamp\": ";
    append_escaped(json, local_timestamp());
    json += ",\n";
    json += "  \"state\": "
        + std::to_string(static_cast<unsigned long>(static_cast<DWORD>(input.header.state))) + ",\n";

    json += "  \"game\": {\n";
    json += "    \"exe\": ";
    append_escaped(json, input.image.global_build() ? "GenshinImpact.exe" : "YuanShen.exe");
    json += ",\n";
    json += "    \"global_build\": ";
    append_bool(json, input.image.global_build());
    json += "\n  },\n";

    json += "  \"enhancements_enabled\": ";
    append_bool(json, config.enable_enhancements != FALSE);
    json += ",\n";
    json += "  \"autopickup_enabled\": ";
    append_bool(json, config.autopickup_enabled != FALSE);
    json += ",\n";
    json += "  \"host_supplies_offsets\": ";
    append_bool(json, config.host_supplies_offsets != FALSE);
    json += ",\n";
    json += "  \"debug_mode\": ";
    append_bool(json, config.verbose_log != FALSE);
    json += ",\n";
    json += "  \"hooks_enabled\": ";
    append_bool(json, input.hooks_enabled);
    json += ",\n";
    json += "  \"error\": ";
    append_escaped(json, input.error ? input.error : "");
    json += ",\n";

    json += "  \"offset_slots\": [\n";
    for (std::size_t index = 0; index < contract::kSlotCount; ++index)
    {
        const client::SlotResolution& slot = report.slots[index];
        json += "    {\"slot\": " + std::to_string(index) + ", \"name\": ";
        append_escaped(json, contract::slot_name(static_cast<contract::Slot>(index)));
        json += ", \"rva\": ";
        append_escaped(json, format_rva(slot.rva));
        json += ", \"resolved\": ";
        append_bool(json, slot.resolved);
        json += "}";
        if (index + 1 < contract::kSlotCount)
            json += ",";
        json += "\n";
    }
    json += "  ],\n";

    json += "  \"signatures\": [\n";
    for (std::size_t index = 0; index < report.signatures.size(); ++index)
    {
        const client::SignatureResolution& signature = report.signatures[index];
        const auto id = static_cast<client::sig::Id>(index);
        json += "    {\"id\": " + std::to_string(index) + ", \"name\": ";
        append_escaped(json, client::sig::name(id));
        json += ", \"used\": ";
        append_bool(json, signature.used);
        json += ", \"matched\": ";
        append_bool(json, signature.matched);
        json += ", \"rva\": ";
        append_escaped(json, format_rva(signature.rva));
        json += "}";
        if (index + 1 < report.signatures.size())
            json += ",";
        json += "\n";
    }
    json += "  ],\n";

    json += "  \"warnings\": [";
    for (std::size_t index = 0; index < report.warnings.size(); ++index)
    {
        if (index != 0)
            json += ", ";
        append_escaped(json, report.warnings[index]);
    }
    json += "]\n}\n";

    const std::wstring path = directory + L"\\island-diagnostics.json";
    const std::wstring temp = path + L".tmp";
    const HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const BOOL ok = WriteFile(file, json.data(), static_cast<DWORD>(json.size()), &written, nullptr);
    CloseHandle(file);
    if (!ok || written != static_cast<DWORD>(json.size()))
    {
        DeleteFileW(temp.c_str());
        return false;
    }
    if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DeleteFileW(temp.c_str());
        return false;
    }
    return true;
}
}
