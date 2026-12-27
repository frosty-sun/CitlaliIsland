#include "plugin.h"

#include "AutopickupData.h"

namespace citlali::mod
{
namespace
{
constexpr std::size_t kNameBytes = 192;
constexpr std::size_t kMaxStringChars = 32;
constexpr std::size_t kOptionScanBytes = 0x60;
constexpr std::size_t kOptionPrimaryOffset = 0x38;
constexpr std::size_t kPickStateOffset = 0x78;
constexpr std::size_t kSelectedIndexOffset = 0xCC;
constexpr ULONGLONG kRefreshIntervalMs = 250;
constexpr DWORD kAutopickupBlacklistBytes = contract::kAutopickupBlacklistBytes;

bool readable_pointer(const void* pointer) noexcept
{
    if (!pointer)
        return false;

    const auto value = reinterpret_cast<uintptr_t>(pointer);
    if (value < 0x10000 || value > 0x7FFFFFFFFFFFULL)
        return false;

    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(pointer, &info, sizeof(info)) == 0)
        return false;
    if (info.State != MEM_COMMIT)
        return false;
    return (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) == 0;
}

// 读取 IL2CPP String（length @ +0x10, UTF-16 chars @ +0x14）并转为 UTF-8。
// 返回转换后的字节数；长度或转换结果异常时返回 0。
int il2cpp_string_to_utf8(const void* object, char* utf8, std::size_t capacity) noexcept
{
    const auto* bytes = static_cast<const uint8_t*>(object);
    int length = 0;
    std::memcpy(&length, bytes + 0x10, sizeof(length));
    if (length <= 0 || static_cast<std::size_t>(length) > kMaxStringChars)
        return 0;

    wchar_t wide[kMaxStringChars + 1]{};
    std::memcpy(wide, bytes + 0x14, static_cast<std::size_t>(length) * sizeof(wchar_t));
    wide[length] = 0;

    const int written = WideCharToMultiByte(
        CP_UTF8, 0, wide, length, utf8, static_cast<int>(capacity) - 1, nullptr, nullptr);
    if (written <= 0 || static_cast<std::size_t>(written) >= capacity)
        return 0;
    utf8[written] = 0;
    return written;
}

void copy_name(char* out, const char* source, int length) noexcept
{
    const int limit = static_cast<int>(kNameBytes - 1);
    const int count = length < limit ? length : limit;
    std::memcpy(out, source, static_cast<std::size_t>(count));
    out[count] = 0;
}

bool extract_option_name(const void* option, char* out) noexcept
{
    out[0] = 0;
    if (!option)
        return false;

    __try
    {
        const auto* bytes = static_cast<const uint8_t*>(option);
        char utf8[128]{};

        void* primary = nullptr;
        std::memcpy(&primary, bytes + kOptionPrimaryOffset, sizeof(primary));
        if (readable_pointer(primary))
        {
            const int written = il2cpp_string_to_utf8(primary, utf8, sizeof(utf8));
            if (written > 0)
            {
                copy_name(out, utf8, written);
                return true;
            }
        }

        for (std::size_t offset = 0; offset < kOptionScanBytes; offset += sizeof(void*))
        {
            void* candidate = nullptr;
            std::memcpy(&candidate, bytes + offset, sizeof(candidate));
            if (!readable_pointer(candidate))
                continue;

            const int written = il2cpp_string_to_utf8(candidate, utf8, sizeof(utf8));
            if (written <= 0)
                continue;
            if (written >= 3 && utf8[0] == 'U' && utf8[1] == 'I' && utf8[2] == '_')
                continue;

            bool has_non_ascii = false;
            for (int index = 0; index < written; ++index)
            {
                if (static_cast<unsigned char>(utf8[index]) >= 0x80)
                {
                    has_non_ascii = true;
                    break;
                }
            }
            if (!has_non_ascii)
                continue;

            copy_name(out, utf8, written);
            return true;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        out[0] = 0;
        return false;
    }
    return false;
}

bool is_blacklist_delimiter(char ch) noexcept
{
    switch (ch)
    {
    case ' ':
    case '\t':
    case '\r':
    case '\n':
    case ',':
    case ';':
    case '|':
        return true;
    default:
        return false;
    }
}

bool prefix_match(const char* input, const char* pattern) noexcept
{
    const std::size_t length = std::strlen(pattern);
    if (length == 0 || std::strncmp(input, pattern, length) != 0)
        return false;
    const char next = input[length];
    return next == '\0' || next == '-';
}
}

AutopickupModule* AutopickupModule::self_ = nullptr;

void AutopickupModule::log_sig_missing(const char* tag) const
{
    state_.log.format("[Autopickup] signature not found: %s", tag);
}

void AutopickupModule::init()
{
    self_ = this;

    const void* hook_site = rt::Signature(client::sig::text(client::sig::Id::AutoPickupHook)).search(state_.image);
    if (!hook_site)
    {
        log_sig_missing("Hook");
        return;
    }

    const void* count_site = rt::Signature(client::sig::text(client::sig::Id::AutoPickupCount)).search(state_.image);
    if (!count_site)
    {
        log_sig_missing("Count");
        return;
    }

    const void* confirm_site = rt::Signature(client::sig::text(client::sig::Id::AutoPickupConfirm)).search(state_.image);
    if (!confirm_site)
    {
        log_sig_missing("Confirm");
        return;
    }

    count_fn_ = const_cast<void*>(count_site);
    confirm_fn_ = const_cast<void*>(confirm_site);
    rt::install_hook(
        const_cast<void*>(hook_site),
        &AutopickupModule::on_interact,
        &intercept_trampoline_,
        state_.log,
        "Autopickup");
}

void AutopickupModule::refresh_if_needed()
{
    const ULONGLONG now = GetTickCount64();
    AcquireSRWLockExclusive(&lock_);
    if (initialized_ && now - last_refresh_ < kRefreshIntervalMs)
    {
        ReleaseSRWLockExclusive(&lock_);
        return;
    }
    last_refresh_ = now;

    const contract::SharedConfig& config = state_.config;
    int preset = static_cast<int>(config.autopickup_preset);
    if (preset < 1)
        preset = 1;
    if (preset > 3)
        preset = 3;

    const char* raw_blacklist = config.autopickup_blacklist1;
    if (preset == 2)
        raw_blacklist = config.autopickup_blacklist2;
    else if (preset == 3)
        raw_blacklist = config.autopickup_blacklist3;

    std::uint64_t hash = 1469598103934665603ULL;
    auto mix = [&hash](const void* data, std::size_t size)
    {
        const auto* bytes = static_cast<const uint8_t*>(data);
        for (std::size_t index = 0; index < size; ++index)
        {
            hash ^= bytes[index];
            hash *= 1099511628211ULL;
        }
    };
    const DWORD flags[] = {
        static_cast<DWORD>(config.autopickup_star1),
        static_cast<DWORD>(config.autopickup_star2),
        static_cast<DWORD>(config.autopickup_star3),
        static_cast<DWORD>(config.autopickup_star4),
        static_cast<DWORD>(config.autopickup_artifact),
        static_cast<DWORD>(config.autopickup_collectible),
        static_cast<DWORD>(preset),
    };
    mix(flags, sizeof(flags));
    mix(raw_blacklist, kAutopickupBlacklistBytes);

    if (initialized_ && hash == config_hash_)
    {
        ReleaseSRWLockExclusive(&lock_);
        return;
    }

    config_hash_ = hash;
    initialized_ = true;

    categories_.clear();
    auto append = [this](const char* const* names, std::size_t count)
    {
        categories_.insert(categories_.end(), names, names + count);
    };
    if (config.autopickup_star1)
        append(autopickup_data::kStar1Names, autopickup_data::kStar1NamesCount);
    if (config.autopickup_star2)
        append(autopickup_data::kStar2Names, autopickup_data::kStar2NamesCount);
    if (config.autopickup_star3)
        append(autopickup_data::kStar3Names, autopickup_data::kStar3NamesCount);
    if (config.autopickup_star4)
        append(autopickup_data::kStar4Names, autopickup_data::kStar4NamesCount);
    if (config.autopickup_artifact)
        append(autopickup_data::kArtifactNames, autopickup_data::kArtifactNamesCount);
    if (config.autopickup_collectible)
        append(autopickup_data::kCollectibleNames, autopickup_data::kCollectibleNamesCount);

    std::sort(categories_.begin(), categories_.end(),
        [](const char* left, const char* right) { return std::strcmp(left, right) < 0; });
    categories_.erase(
        std::unique(categories_.begin(), categories_.end(),
            [](const char* left, const char* right) { return std::strcmp(left, right) == 0; }),
        categories_.end());

    blacklist_.clear();
    const std::size_t max_length = kAutopickupBlacklistBytes > 0 ? kAutopickupBlacklistBytes - 1 : 0;
    std::size_t cursor = 0;
    while (cursor < max_length && raw_blacklist[cursor] != '\0')
    {
        while (cursor < max_length && raw_blacklist[cursor] != '\0'
            && is_blacklist_delimiter(raw_blacklist[cursor]))
        {
            ++cursor;
        }
        const std::size_t begin = cursor;
        while (cursor < max_length && raw_blacklist[cursor] != '\0'
            && !is_blacklist_delimiter(raw_blacklist[cursor]))
        {
            ++cursor;
        }
        if (cursor > begin)
            blacklist_.emplace_back(raw_blacklist + begin, cursor - begin);
    }

    ReleaseSRWLockExclusive(&lock_);
}

bool AutopickupModule::matches_pick_name(const char* name)
{
    AcquireSRWLockShared(&lock_);
    bool result = false;

    for (const std::string& entry : blacklist_)
    {
        const char* text = entry.c_str();
        if (prefix_match(name, text))
        {
            result = false;
            goto done;
        }
        for (std::size_t index = 0; index < autopickup_data::kSpecialBlacklistCount; ++index)
        {
            const auto& special = autopickup_data::kSpecialBlacklists[index];
            if (std::strcmp(text, special.name) != 0)
                continue;
            for (std::size_t member = 0; member < special.member_count; ++member)
            {
                if (prefix_match(name, special.members[member]))
                {
                    result = false;
                    goto done;
                }
            }
        }
    }

    for (const char* category : categories_)
    {
        if (std::strstr(name, category) != nullptr)
        {
            result = true;
            break;
        }
    }

done:
    ReleaseSRWLockShared(&lock_);
    return result;
}

void AutopickupModule::try_pick(void* owner)
{
    if (!owner || !count_fn_ || !confirm_fn_)
        return;
    if (!readable_pointer(owner))
        return;

    __try
    {
        void* pick_state = nullptr;
        std::memcpy(&pick_state, static_cast<const uint8_t*>(owner) + kPickStateOffset, sizeof(pick_state));
        const auto value = reinterpret_cast<uintptr_t>(pick_state);
        if (value - 0x10001ULL > 0x7FFFFFFEFFFDULL || (value & 7) != 0)
            return;

        const int count = rt::call_fn<CountFn>(count_fn_, pick_state);
        if (count <= 0)
            return;

        auto* selected = reinterpret_cast<int*>(static_cast<uint8_t*>(owner) + kSelectedIndexOffset);
        const int saved = *selected;
        *selected = count - 1;
        rt::call_fn<ConfirmFn>(confirm_fn_, owner);
        *selected = saved;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

void* __fastcall AutopickupModule::on_interact(void* self, void* option, void* third)
{
    AutopickupModule* module = self_;
    if (!module)
        return nullptr;

    thread_local bool in_hook = false;
    if (in_hook)
    {
        if (module->intercept_trampoline_)
            return rt::call_original<InteractFn>(module->intercept_trampoline_, self, option, third);
        return nullptr;
    }

    in_hook = true;

    bool should_pick = false;
    const bool active = module->state_.blocked(module->state_.config.autopickup_enabled);
    if (active)
    {
        module->refresh_if_needed();
        char name[kNameBytes]{};
        if (extract_option_name(option, name))
            should_pick = module->matches_pick_name(name);
    }

    void* result = nullptr;
    if (module->intercept_trampoline_)
        result = rt::call_original<InteractFn>(module->intercept_trampoline_, self, option, third);

    if (should_pick && module->state_.blocked(module->state_.config.autopickup_enabled))
        module->try_pick(self);

    in_hook = false;
    return result;
}
}
