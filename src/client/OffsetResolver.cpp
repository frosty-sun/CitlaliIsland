#include "plugin.h"

namespace citlali::client
{
namespace
{
using Slot = contract::Slot;
using SigId = sig::Id;

constexpr DWORD kMaxPlausibleRva = 0x40000000;
constexpr int kAccessScanLimit = 0x600;
constexpr int kAccessBytes = 38;
constexpr SigId kNoGlobal = SigId::Count;

const void* find_signature(const rt::GameImage& image, SigId id, OffsetReport* report)
{
    const void* hit = rt::Signature(sig::text(id)).search(image);
    if (report)
    {
        SignatureResolution& entry = report->signatures[static_cast<std::size_t>(id)];
        entry.used = true;
        if (hit)
        {
            entry.matched = true;
            if (entry.rva == 0)
                entry.rva = image.rva_of(hit);
        }
    }
    return hit;
}

void note_warning(OffsetReport* report, const char* message)
{
    if (report)
        report->warn(message);
}

const void* locate(const rt::GameImage& image, SigId local, SigId global, OffsetReport* report)
{
    const bool use_global = global != kNoGlobal && image.global_build();
    return find_signature(image, use_global ? global : local, report);
}

void scan_direct(
    const rt::GameImage& image,
    contract::OffsetTable& table,
    Slot slot,
    SigId local,
    SigId global,
    OffsetReport* report)
{
    const void* hit = locate(image, local, global, report);
    if (hit)
        table[slot] = image.rva_of(hit);
}

void scan_relative(
    const rt::GameImage& image,
    contract::OffsetTable& table,
    Slot slot,
    SigId id,
    OffsetReport* report)
{
    const void* site = find_signature(image, id, report);
    if (!site)
        return;
    void* target = rt::follow_relative(const_cast<void*>(site));
    if (target)
        table[slot] = image.rva_of(target);
}

void scan_input_switch(
    const rt::GameImage& image,
    contract::OffsetTable& table,
    GameBridge& bridge,
    Slot slot,
    SigId local,
    SigId global,
    int call_offset,
    OffsetReport* report)
{
    const void* hit = locate(image, local, global, report);
    if (!hit)
        return;

    auto* site = static_cast<uint8_t*>(const_cast<void*>(hit));
    void* context = rt::follow_relative(site, 3, 7);
    void* switch_fn = rt::follow_relative(site + call_offset);
    if (!context || !switch_fn)
        return;
    bridge.set_input_context(context, rt::read_dword(site, 10));
    table[slot] = image.rva_of(switch_fn);
}

std::optional<std::size_t> function_length(void* entry_point)
{
    uintptr_t base = 0;
    const auto address = static_cast<DWORD64>(reinterpret_cast<uintptr_t>(entry_point));
    const RUNTIME_FUNCTION* entry = RtlLookupFunctionEntry(address, &base, nullptr);
    if (!entry)
        return std::nullopt;
    if (static_cast<uintptr_t>(base + entry->BeginAddress) != reinterpret_cast<uintptr_t>(entry_point))
        return std::nullopt;
    return static_cast<std::size_t>(entry->EndAddress - entry->BeginAddress);
}

DWORD resolve_dive_call(const rt::GameImage& image, OffsetReport* report)
{
    const void* caller_hit = locate(image, SigId::DiveMosaic, SigId::DiveMosaicOversea, report);
    const void* effect_hit = find_signature(image, SigId::DisplayEffect, report);
    if (!caller_hit || !effect_hit)
        return 0;

    auto* caller = const_cast<uint8_t*>(static_cast<const uint8_t*>(caller_hit));
    void* effect = const_cast<void*>(effect_hit);
    const std::optional<std::size_t> length = function_length(caller);
    if (!length)
        return 0;

    uint8_t* cursor = caller;
    uint8_t* finish = caller + *length;
    uint8_t* last_call = nullptr;
    while (cursor + 5 <= finish)
    {
        const bool calls_effect = rt::looks_like_call(cursor)
            && rt::follow_relative(cursor, 1, 5) == effect;
        if (calls_effect)
            last_call = cursor;
        ++cursor;
    }

    return last_call ? image.rva_of(last_call) : 0;
}

bool has_bytes(const uint8_t* code, const uint8_t* bytes, std::size_t count) noexcept
{
    return std::memcmp(code, bytes, count) == 0;
}

bool is_list_field_load(const uint8_t* code, DWORD& displacement) noexcept
{
    constexpr uint8_t kLoad[3] = { 0x48, 0x8B, 0x8E };
    constexpr uint8_t kTest[3] = { 0x48, 0x85, 0xC9 };
    if (!has_bytes(code, kLoad, sizeof(kLoad)) || !has_bytes(code + 7, kTest, sizeof(kTest)))
        return false;

    const uint8_t jump = code[10];
    const bool branch = jump == 0x74 || (jump == 0x0F && code[11] == 0x84);
    if (!branch)
        return false;

    std::memcpy(&displacement, code + 3, sizeof(displacement));
    return true;
}

DWORD find_resin_field(void* function)
{
    if (!function)
        return 0;

    const auto* cursor = static_cast<const uint8_t*>(function);
    const auto* finish = cursor + 0x60;
    __try
    {
        while (cursor + 12 <= finish)
        {
            DWORD field = 0;
            if (is_list_field_load(cursor, field))
                return field;
            ++cursor;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    return 0;
}

bool is_cooldown_compare(const uint8_t* code) noexcept
{
    constexpr uint8_t kOpcode[2] = { 0x0F, 0x2E };
    if (!has_bytes(code, kOpcode, sizeof(kOpcode)) || (code[2] & 0xC0) != 0x80)
        return false;
    const uint8_t jump = code[7];
    return jump == 0x76 || (jump == 0x0F && code[8] == 0x86);
}

void* find_dialog_jump(void* function)
{
    if (!function)
        return nullptr;

    auto* cursor = static_cast<uint8_t*>(function);
    auto* finish = cursor + 0x60;
    __try
    {
        while (cursor + 9 <= finish)
        {
            if (is_cooldown_compare(cursor))
                return cursor + 7;
            ++cursor;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
    return nullptr;
}

bool is_cmp_zero_qword(const uint8_t* code) noexcept
{
    constexpr uint8_t kPattern[5] = { 0x48, 0x83, 0x78, 0x10, 0x00 };
    return has_bytes(code, kPattern, sizeof(kPattern));
}

bool is_test_rax(const uint8_t* code) noexcept
{
    constexpr uint8_t kPattern[3] = { 0x48, 0x85, 0xC0 };
    return has_bytes(code, kPattern, sizeof(kPattern));
}

bool advance_branch(const uint8_t* code, std::size_t& position) noexcept
{
    if (code[position] == 0x74)
    {
        position += 2;
        return true;
    }
    if (code[position] == 0x0F && code[position + 1] == 0x84)
    {
        position += 6;
        return true;
    }
    return false;
}

std::optional<DWORD> decode_entry_config_access(const uint8_t* code) noexcept
{
    constexpr uint8_t kStaticLoad[3] = { 0x48, 0x8B, 0x05 };
    constexpr uint8_t kFieldLoad[3] = { 0x48, 0x8B, 0x80 };
    if (!has_bytes(code, kStaticLoad, sizeof(kStaticLoad))
        || !has_bytes(code + 7, kFieldLoad, sizeof(kFieldLoad)))
    {
        return std::nullopt;
    }

    std::size_t position = 14;
    if (is_cmp_zero_qword(code + position))
    {
        position += 2;
    }
    else if (!is_test_rax(code + position))
        return std::nullopt;

    position += 3;
    if (!advance_branch(code, position))
        return std::nullopt;

    if (is_cmp_zero_qword(code + position))
    {
        position += 5;
        if (!advance_branch(code, position))
            return std::nullopt;
    }

    if (!((code[position] == 0x48 || code[position] == 0x4C)
        && code[position + 1] == 0x8B
        && (code[position + 2] & 0xC7) == 0x40))
    {
        return std::nullopt;
    }

    return static_cast<DWORD>(code[position + 3]);
}

struct EntryConfigAccess
{
    DWORD static_block = 0;
    DWORD static_field = 0;
    DWORD list_offset = 0;
};

std::optional<EntryConfigAccess> find_entry_config_access(
    const rt::GameImage& image,
    void* function)
{
    if (!function || !image.ready())
        return std::nullopt;

    const auto* cursor = static_cast<const uint8_t*>(function);
    const auto* finish = cursor + kAccessScanLimit;
    __try
    {
        while (cursor + kAccessBytes <= finish)
        {
            const std::optional<DWORD> list_field = decode_entry_config_access(cursor);
            if (list_field)
            {
                void* block_ptr = rt::follow_relative(const_cast<uint8_t*>(cursor), 3, 7);
                const DWORD block_rva = block_ptr ? image.rva_of(block_ptr) : 0;
                DWORD field = 0;
                if (block_rva != 0 && block_rva <= kMaxPlausibleRva)
                    std::memcpy(&field, cursor + 10, sizeof(field));
                if (field != 0)
                {
                    return EntryConfigAccess{ block_rva, field, *list_field };
                }
            }
            ++cursor;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return std::nullopt;
    }
    return std::nullopt;
}

void resolve_catherine(const rt::GameImage& image, contract::OffsetTable& table, OffsetReport* report)
{
    struct Rule
    {
        SigId id;
        Slot slot;
    };
    constexpr Rule kRules[] = {
        { SigId::CatherineEntry, Slot::CatherineEntry },
        { SigId::CatherineEntryOversea, Slot::CatherineEntry },
        { SigId::CatherineDialog, Slot::CatherineOpenDialog },
        { SigId::CatherineDialogOversea, Slot::CatherineOpenDialog },
        { SigId::CatherineCtor, Slot::CatherineDialogCtor },
        { SigId::CatherineCtorOversea, Slot::CatherineDialogCtor },
        { SigId::Exploration, Slot::ExplorationEntry },
        { SigId::ExplorationOversea, Slot::ExplorationEntry },
    };

    for (const Rule& rule : kRules)
    {
        if (table[rule.slot] != 0)
            continue;
        if (const void* hit = find_signature(image, rule.id, report))
            table[rule.slot] = image.rva_of(hit);
    }
}

void resolve_paimon(
    const rt::GameImage& image,
    contract::OffsetTable& table,
    const rt::RuntimeLog& log,
    OffsetReport* report)
{
    if (table[Slot::SetupPaimonConfig] == 0)
    {
        if (const void* hit = find_signature(image, SigId::PaimonConfig, report))
            table[Slot::SetupPaimonConfig] = image.rva_of(hit);
    }

    if (table[Slot::SetupPaimonConfig] == 0)
        return;

    const bool ready = table[Slot::EntryConfigStaticBlock] != 0
        && table[Slot::EntryConfigStaticField] != 0
        && table[Slot::EntryConfigListOffset] != 0;
    if (ready)
        return;

    void* setup = image.at(table[Slot::SetupPaimonConfig]);
    const std::optional<EntryConfigAccess> access = find_entry_config_access(image, setup);
    if (!access)
    {
        log.line("LegacyPaimonMenu: UIEntryConfig access not found in SetupPaimonConfig - feature disabled");
        note_warning(report, "LegacyPaimonMenu: UIEntryConfig access not found in SetupPaimonConfig - feature disabled");
        table[Slot::SetupPaimonConfig] = 0;
        return;
    }

    table[Slot::EntryConfigStaticBlock] = access->static_block;
    table[Slot::EntryConfigStaticField] = access->static_field;
    table[Slot::EntryConfigListOffset] = access->list_offset;
}

void scan_direct_table(const rt::GameImage& image, contract::OffsetTable& table, OffsetReport* report)
{
    struct Entry
    {
        Slot slot;
        SigId local;
        SigId global;
    };
    constexpr Entry kEntries[] = {
        { Slot::SetFov, SigId::Fov, kNoGlobal },
        { Slot::QuestBanner, SigId::QuestBanner, SigId::QuestBannerOversea },
        { Slot::FindObject, SigId::FindObject, kNoGlobal },
        { Slot::ObjectActive, SigId::SetActive, kNoGlobal },
        { Slot::IsObjectActive, SigId::IsActive, kNoGlobal },
        { Slot::SetUid, SigId::SetUid, kNoGlobal },
        { Slot::SetWaterMaskUID, SigId::WatermarkUid, kNoGlobal },
        { Slot::SetupPlayerProfilePage, SigId::ProfilePage, kNoGlobal },
        { Slot::CameraMove, SigId::CameraMove, kNoGlobal },
        { Slot::DamageText, SigId::DamageText, kNoGlobal },
        { Slot::FindString, SigId::FindString, kNoGlobal },
        { Slot::CombineEntryPartner, SigId::CombinePartner, SigId::CombinePartnerOversea },
        { Slot::CombineEntry, SigId::CombineEntry, kNoGlobal },
        { Slot::CheckEnter, SigId::CanEnter, kNoGlobal },
        { Slot::OpenTeamAdvanced, SigId::TeamAdvanced, kNoGlobal },
        { Slot::OpenTeam, SigId::OpenTeam, kNoGlobal },
        { Slot::GetName, SigId::ObjectName, kNoGlobal },
        { Slot::GameUpdate, SigId::Update, kNoGlobal },
        { Slot::InLevelClockPageOk, SigId::ClockConfirm, SigId::ClockConfirmOversea },
        { Slot::InLevelClockPageClose, SigId::ClockClose, SigId::ClockCloseOversea },
        { Slot::GetComponent, SigId::GetComponent, kNoGlobal },
        { Slot::AvatarPaimonAppear, SigId::PaimonAppear, kNoGlobal },
        { Slot::AvatarPaimonDisappear, SigId::PaimonDisappear, kNoGlobal },
        { Slot::PlayerPerspective, SigId::Perspective, kNoGlobal },
        { Slot::SetText, SigId::SetText, kNoGlobal },
        { Slot::SetFog, SigId::Fog, kNoGlobal },
        { Slot::SetupResinList, SigId::ResinSetup, kNoGlobal },
        { Slot::CheckCanOpenMap, SigId::MapAllowed, kNoGlobal },
    };

    for (const Entry& entry : kEntries)
        scan_direct(image, table, entry.slot, entry.local, entry.global, report);
}

void scan_direct_offsets(
    const rt::GameImage& image,
    contract::OffsetTable& table,
    GameBridge& bridge,
    const rt::RuntimeLog& log,
    OffsetReport* report)
{
    std::memset(&table, 0, sizeof(table));

    scan_input_switch(image, table, bridge, Slot::TouchInput,
        SigId::InputTouch, SigId::InputTouchOversea, 28, report);
    scan_input_switch(image, table, bridge, Slot::KeyboardMouseInput,
        SigId::InputMouse, SigId::InputMouseOversea, 31, report);
    scan_input_switch(image, table, bridge, Slot::JoypadInput,
        SigId::InputGamepad, SigId::InputGamepadOversea, 31, report);

    scan_direct_table(image, table, report);

    table[Slot::PlayerDiveMosaic] = resolve_dive_call(image, report);
    scan_relative(image, table, Slot::GetFps, SigId::FrameCountRead, report);
    scan_relative(image, table, Slot::SetFps, SigId::FrameCountSet, report);

    if (const void* caller = find_signature(image, SigId::ClosePageCaller, report))
        table[Slot::ClosePage] = rt::read_dword(caller, 0x23);

    if (const void* gate = find_signature(image, SigId::DialogGate, report))
    {
        if (void* jump = find_dialog_jump(const_cast<void*>(gate)))
        {
            table[Slot::FastSkipTalk] = image.rva_of(jump);
        }
        else
        {
            log.line("FastSkipTalk: cooldown jump not found in function - feature disabled");
            note_warning(report, "FastSkipTalk: cooldown jump not found in function - feature disabled");
        }
    }

    if (table[Slot::SetupResinList] != 0)
    {
        if (void* function = image.at(table[Slot::SetupResinList]))
        {
            table[Slot::ResinList] = find_resin_field(function);
            if (table[Slot::ResinList] == 0)
            {
                log.line("ResinList: field offset not found in SetupResinList - resin filtering disabled");
                note_warning(report, "ResinList: field offset not found in SetupResinList - resin filtering disabled");
            }
        }
    }
}
}

void OffsetReport::warn(std::string message)
{
    warnings.push_back(std::move(message));
}

std::size_t OffsetReport::resolved_slot_count() const noexcept
{
    return static_cast<std::size_t>(std::count_if(slots.begin(), slots.end(),
        [](const SlotResolution& slot) { return slot.resolved; }));
}

std::size_t OffsetReport::used_signature_count() const noexcept
{
    return static_cast<std::size_t>(std::count_if(signatures.begin(), signatures.end(),
        [](const SignatureResolution& signature) { return signature.used; }));
}

std::size_t OffsetReport::failed_signature_count() const noexcept
{
    return static_cast<std::size_t>(std::count_if(signatures.begin(), signatures.end(),
        [](const SignatureResolution& signature) { return signature.used && !signature.matched; }));
}

void resolve_offsets(
    const rt::GameImage& image,
    contract::SharedConfig& config,
    GameBridge& bridge,
    const rt::RuntimeLog& log,
    OffsetReport* report)
{
    contract::OffsetTable& table = config.offsets;

    if (!config.host_supplies_offsets)
        scan_direct_offsets(image, table, bridge, log, report);

    resolve_catherine(image, table, report);
    resolve_paimon(image, table, log, report);

    if (report)
    {
        for (std::size_t index = 0; index < contract::kSlotCount; ++index)
        {
            report->slots[index].rva = table.slots[index];
            report->slots[index].resolved = table.slots[index] != 0;
        }
    }
}
}
