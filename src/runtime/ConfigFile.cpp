#include "plugin.h"

#include <cctype>
#include <cstdlib>

namespace citlali::rt
{
namespace
{
struct Value
{
    enum class Kind
    {
        Null,
        Bool,
        Number,
        String,
    };

    Kind kind = Kind::Null;
    bool boolean = false;
    double number = 0.0;
    std::string text;
};

class Parser
{
public:
    explicit Parser(std::string_view input) : text_(input) {}

    void skip_whitespace()
    {
        while (pos_ < text_.size())
        {
            const char ch = text_[pos_];
            if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r')
                ++pos_;
            else
                break;
        }
    }

    char peek() const noexcept
    {
        return pos_ < text_.size() ? text_[pos_] : '\0';
    }

    bool consume(char expected) noexcept
    {
        if (peek() != expected)
            return false;
        ++pos_;
        return true;
    }

    bool parse_string(std::string& out)
    {
        skip_whitespace();
        if (!consume('"'))
            return false;
        out.clear();
        while (pos_ < text_.size())
        {
            char ch = text_[pos_++];
            if (ch == '"')
                return true;
            if (ch != '\\')
            {
                out.push_back(ch);
                continue;
            }
            if (pos_ >= text_.size())
                return false;
            const char escaped = text_[pos_++];
            switch (escaped)
            {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u':
            {
                unsigned codepoint = 0;
                if (!parse_hex4(codepoint))
                    return false;
                if (codepoint >= 0xD800 && codepoint <= 0xDBFF)
                {
                    if (pos_ + 1 < text_.size() && text_[pos_] == '\\' && text_[pos_ + 1] == 'u')
                    {
                        pos_ += 2;
                        unsigned low = 0;
                        if (!parse_hex4(low))
                            return false;
                        if (low >= 0xDC00 && low <= 0xDFFF)
                            codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
                    }
                }
                append_utf8(out, codepoint);
                break;
            }
            default:
                return false;
            }
        }
        return false;
    }

    bool parse_scalar(Value& out)
    {
        skip_whitespace();
        const char ch = peek();
        if (ch == '"')
        {
            out.kind = Value::Kind::String;
            return parse_string(out.text);
        }
        if (ch == 't' && text_.substr(pos_, 4) == "true")
        {
            pos_ += 4;
            out.kind = Value::Kind::Bool;
            out.boolean = true;
            return true;
        }
        if (ch == 'f' && text_.substr(pos_, 5) == "false")
        {
            pos_ += 5;
            out.kind = Value::Kind::Bool;
            out.boolean = false;
            return true;
        }
        if (ch == 'n' && text_.substr(pos_, 4) == "null")
        {
            pos_ += 4;
            out.kind = Value::Kind::Null;
            return true;
        }
        const std::size_t begin = pos_;
        while (pos_ < text_.size())
        {
            const unsigned char c = static_cast<unsigned char>(text_[pos_]);
            if (std::isdigit(c) || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E')
                ++pos_;
            else
                break;
        }
        if (pos_ == begin)
            return false;
        const std::string number_text(text_.substr(begin, pos_ - begin));
        char* end = nullptr;
        const double number = std::strtod(number_text.c_str(), &end);
        if (end == number_text.c_str() || *end != '\0')
            return false;
        out.kind = Value::Kind::Number;
        out.number = number;
        return true;
    }

    bool skip_value()
    {
        skip_whitespace();
        const char ch = peek();
        if (ch == '{' || ch == '[')
        {
            const char open = ch;
            const char close = ch == '{' ? '}' : ']';
            ++pos_;
            skip_whitespace();
            if (consume(close))
                return true;
            while (true)
            {
                if (open == '{')
                {
                    std::string ignored_key;
                    if (!parse_string(ignored_key))
                        return false;
                    skip_whitespace();
                    if (!consume(':'))
                        return false;
                }
                if (!skip_value())
                    return false;
                skip_whitespace();
                if (consume(','))
                {
                    skip_whitespace();
                    continue;
                }
                if (consume(close))
                    return true;
                return false;
            }
        }
        Value ignored;
        return parse_scalar(ignored);
    }

private:
    bool parse_hex4(unsigned& out)
    {
        if (pos_ + 4 > text_.size())
            return false;
        unsigned value = 0;
        for (int index = 0; index < 4; ++index)
        {
            const char ch = text_[pos_++];
            value <<= 4;
            if (ch >= '0' && ch <= '9')
                value |= static_cast<unsigned>(ch - '0');
            else if (ch >= 'a' && ch <= 'f')
                value |= static_cast<unsigned>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F')
                value |= static_cast<unsigned>(ch - 'A' + 10);
            else
                return false;
        }
        out = value;
        return true;
    }

    static void append_utf8(std::string& out, unsigned codepoint)
    {
        if (codepoint <= 0x7F)
        {
            out.push_back(static_cast<char>(codepoint));
        }
        else if (codepoint <= 0x7FF)
        {
            out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
        else if (codepoint <= 0xFFFF)
        {
            out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
        else
        {
            out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
    }

    std::string_view text_;
    std::size_t pos_ = 0;
};

bool as_bool(const Value& value, bool& out)
{
    switch (value.kind)
    {
    case Value::Kind::Bool:
        out = value.boolean;
        return true;
    case Value::Kind::Number:
        out = value.number != 0.0;
        return true;
    case Value::Kind::String:
        if (value.text == "1" || value.text == "true" || value.text == "True" || value.text == "TRUE")
        {
            out = true;
            return true;
        }
        if (value.text == "0" || value.text == "false" || value.text == "False" || value.text == "FALSE")
        {
            out = false;
            return true;
        }
        return false;
    default:
        return false;
    }
}

bool as_number(const Value& value, double& out)
{
    switch (value.kind)
    {
    case Value::Kind::Number:
        out = value.number;
        return true;
    case Value::Kind::Bool:
        out = value.boolean ? 1.0 : 0.0;
        return true;
    case Value::Kind::String:
    {
        char* end = nullptr;
        const double parsed = std::strtod(value.text.c_str(), &end);
        if (end == value.text.c_str() || *end != '\0')
            return false;
        out = parsed;
        return true;
    }
    default:
        return false;
    }
}

void apply_key(contract::SharedConfig& config, const std::string& key, const Value& value)
{
    const auto set_bool = [&value](BOOL& field)
    {
        bool parsed = false;
        if (as_bool(value, parsed))
            field = parsed ? TRUE : FALSE;
    };
    const auto set_dword = [&value](DWORD& field)
    {
        double parsed = 0.0;
        if (as_number(value, parsed))
            field = parsed <= 0.0 ? 0 : static_cast<DWORD>(parsed);
    };
    const auto set_string = [&value](char* field, std::size_t capacity)
    {
        if (value.kind != Value::Kind::String || capacity == 0)
            return;
        const std::size_t length = value.text.size() < capacity - 1 ? value.text.size() : capacity - 1;
        value.text.copy(field, length);
        field[length] = '\0';
    };

    if (key == "enable_enhancements")
        set_bool(config.enable_enhancements);
    else if (key == "fov_enabled")
        set_bool(config.fov_override);
    else if (key == "target_fov")
    {
        double parsed = 0.0;
        if (as_number(value, parsed))
            config.fov_value = static_cast<FLOAT>(parsed);
    }
    else if (key == "disable_player_perspective")
        set_bool(config.lock_perspective);
    else if (key == "disable_player_dive_mosaic")
        set_bool(config.hide_dive_mosaic);
    else if (key == "disable_fog")
        set_bool(config.hide_fog);
    else if (key == "hide_grass")
        set_bool(config.hide_grass);
    else if (key == "disable_show_damage_text")
        set_bool(config.hide_damage_numbers);
    else if (key == "disable_event_camera_move")
        set_bool(config.lock_camera);
    else if (key == "fps_enabled")
        set_bool(config.fps_override);
    else if (key == "target_fps")
        set_dword(config.target_fps);
    else if (key == "remove_open_team_progress")
        set_bool(config.skip_team_progress);
    else if (key == "hide_quest_banner")
        set_bool(config.hide_quest_banner);
    else if (key == "display_paimon")
        set_bool(config.keep_paimon_visible);
    else if (key == "hide_player_info")
        set_bool(config.hide_profile_details);
    else if (key == "fast_skip_talk")
        set_bool(config.fast_dialog);
    else if (key == "enable_in_level_clock_page_speed_up")
        set_bool(config.fast_clock_skip);
    else if (key == "gamepad_hot_switch_enabled")
        set_bool(config.pad_auto_switch);
    else if (key == "redirect_combine_entry")
        set_bool(config.route_combine);
    else if (key == "combine_menu_hotkey")
        set_dword(config.craft_hotkey);
    else if (key == "artifact_lock_hotkey")
        set_dword(config.artifact_lock_hotkey);
    else if (key == "redirect_catherine")
        set_bool(config.route_catherine);
    else if (key == "weak_map_check")
        set_bool(config.block_map_open);
    else if (key == "legacy_paimon_menu")
        set_bool(config.legacy_paimon_menu);
    else if (key == "debug_mode")
        set_bool(config.verbose_log);
    else if (key == "resin_original")
        set_bool(config.keep_resin_106);
    else if (key == "resin_primogem")
        set_bool(config.keep_resin_201);
    else if (key == "resin_fragile")
        set_bool(config.keep_resin_107009);
    else if (key == "resin_transient")
        set_bool(config.keep_resin_107012);
    else if (key == "resin_condensed")
        set_bool(config.keep_resin_220007);
    else if (key == "using_touch_screen")
        set_bool(config.touch_input);
    else if (key == "autopickup_enabled")
        set_bool(config.autopickup_enabled);
    else if (key == "autopickup_star1")
        set_bool(config.autopickup_star1);
    else if (key == "autopickup_star2")
        set_bool(config.autopickup_star2);
    else if (key == "autopickup_star3")
        set_bool(config.autopickup_star3);
    else if (key == "autopickup_star4")
        set_bool(config.autopickup_star4);
    else if (key == "autopickup_artifact")
        set_bool(config.autopickup_artifact);
    else if (key == "autopickup_collectible")
        set_bool(config.autopickup_collectible);
    else if (key == "autopickup_preset")
        set_dword(config.autopickup_preset);
    else if (key == "autopickup_blacklist1")
        set_string(config.autopickup_blacklist1, sizeof(config.autopickup_blacklist1));
    else if (key == "autopickup_blacklist2")
        set_string(config.autopickup_blacklist2, sizeof(config.autopickup_blacklist2));
    else if (key == "autopickup_blacklist3")
        set_string(config.autopickup_blacklist3, sizeof(config.autopickup_blacklist3));
    else if (key == "enable_custom_uid_text")
        set_bool(config.enable_custom_uid_text);
    else if (key == "custom_uid_text")
        set_string(config.custom_uid_text, sizeof(config.custom_uid_text));
}

bool parse_values(Parser& parser, contract::SharedConfig& config, std::string& error)
{
    parser.skip_whitespace();
    if (!parser.consume('{'))
    {
        error = "values must be an object";
        return false;
    }
    parser.skip_whitespace();
    if (parser.consume('}'))
        return true;
    while (true)
    {
        std::string key;
        if (!parser.parse_string(key))
        {
            error = "invalid key in values";
            return false;
        }
        parser.skip_whitespace();
        if (!parser.consume(':'))
        {
            error = "expected ':' in values";
            return false;
        }
        Value value;
        if (!parser.parse_scalar(value))
        {
            error = "invalid value for key: " + key;
            return false;
        }
        apply_key(config, key, value);
        parser.skip_whitespace();
        if (parser.consume(','))
        {
            parser.skip_whitespace();
            continue;
        }
        if (parser.consume('}'))
            return true;
        error = "expected ',' or '}' in values";
        return false;
    }
}
}

bool load_plugin_config(const wchar_t* path, contract::SharedConfig& config, std::string& error)
{
    if (!path || path[0] == 0)
    {
        error = "config path is empty";
        return false;
    }
    const HANDLE file = CreateFileW(path, GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        error = "failed to open config file";
        return false;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > (1 << 20))
    {
        CloseHandle(file);
        error = "invalid config file size";
        return false;
    }
    std::string text(static_cast<std::size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    const BOOL ok = ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read, nullptr);
    CloseHandle(file);
    if (!ok || read != static_cast<DWORD>(text.size()))
    {
        error = "failed to read config file";
        return false;
    }
    text.resize(read);

    Parser parser(text);
    parser.skip_whitespace();
    if (!parser.consume('{'))
    {
        error = "config root must be an object";
        return false;
    }
    parser.skip_whitespace();
    if (!parser.consume('}'))
    {
        while (true)
        {
            std::string key;
            if (!parser.parse_string(key))
            {
                error = "invalid key in config";
                return false;
            }
            parser.skip_whitespace();
            if (!parser.consume(':'))
            {
                error = "expected ':' in config";
                return false;
            }
            parser.skip_whitespace();
            if (key == "values")
            {
                if (!parse_values(parser, config, error))
                    return false;
            }
            else if (!parser.skip_value())
            {
                error = "invalid value in config";
                return false;
            }
            parser.skip_whitespace();
            if (parser.consume(','))
            {
                parser.skip_whitespace();
                continue;
            }
            if (parser.consume('}'))
                return true;
            error = "expected ',' or '}' in config";
            return false;
        }
    }
    return true;
}
}
