#pragma once

namespace citlali::contract
{
// Fixed order shared with the launcher's offset table; never reorder slots.
enum class Slot : std::size_t
{
    SetUid = 0,
    SetFov,
    SetFog,
    GetFps,
    SetFps,
    OpenTeam,
    OpenTeamAdvanced,
    CheckEnter,
    QuestBanner,
    FindObject,
    ObjectActive,
    CameraMove,
    DamageText,
    TouchInput,
    KeyboardMouseInput,
    JoypadInput,
    CombineEntry,
    CombineEntryPartner,
    SetupResinList,
    ResinList,
    FindString,
    PlayerPerspective,
    IsObjectActive,
    GameUpdate,
    CatherineEntry,
    SetupPlayerProfilePage,
    SetWaterMaskUID,
    FastSkipTalk,
    SetText,
    AvatarPaimonAppear,
    GetComponent,
    PlayerDiveMosaic,
    GetName,
    CheckCanOpenMap,
    InLevelClockPageOk,
    InLevelClockPageClose,
    ClosePage,
    CatherineOpenDialog,
    CatherineDialogCtor,
    ExplorationEntry,
    AvatarPaimonDisappear,
    SetupPaimonConfig,
    EntryConfigStaticBlock,
    EntryConfigStaticField,
    EntryConfigListOffset,
    Count,
};

inline constexpr std::size_t kSlotCount = 45;

inline constexpr const char* kSlotNames[kSlotCount] = {
    "SetUid",
    "SetFov",
    "SetFog",
    "GetFps",
    "SetFps",
    "OpenTeam",
    "OpenTeamAdvanced",
    "CheckEnter",
    "QuestBanner",
    "FindObject",
    "ObjectActive",
    "CameraMove",
    "DamageText",
    "TouchInput",
    "KeyboardMouseInput",
    "JoypadInput",
    "CombineEntry",
    "CombineEntryPartner",
    "SetupResinList",
    "ResinList",
    "FindString",
    "PlayerPerspective",
    "IsObjectActive",
    "GameUpdate",
    "CatherineEntry",
    "SetupPlayerProfilePage",
    "SetWaterMaskUID",
    "FastSkipTalk",
    "SetText",
    "AvatarPaimonAppear",
    "GetComponent",
    "PlayerDiveMosaic",
    "GetName",
    "CheckCanOpenMap",
    "InLevelClockPageOk",
    "InLevelClockPageClose",
    "ClosePage",
    "CatherineOpenDialog",
    "CatherineDialogCtor",
    "ExplorationEntry",
    "AvatarPaimonDisappear",
    "SetupPaimonConfig",
    "EntryConfigStaticBlock",
    "EntryConfigStaticField",
    "EntryConfigListOffset",
};

inline const char* slot_name(Slot slot) noexcept
{
    const auto index = static_cast<std::size_t>(slot);
    return index < kSlotCount ? kSlotNames[index] : "Unknown";
}

struct OffsetTable
{
    DWORD slots[kSlotCount];

    constexpr DWORD& operator[](Slot slot) noexcept
    {
        return slots[static_cast<std::size_t>(slot)];
    }

    constexpr const DWORD& operator[](Slot slot) const noexcept
    {
        return slots[static_cast<std::size_t>(slot)];
    }
};

static_assert(static_cast<std::size_t>(Slot::Count) == kSlotCount,
    "Offset slot table must contain exactly 45 entries");
static_assert(sizeof(OffsetTable) == kSlotCount * sizeof(DWORD),
    "OffsetTable must stay a flat DWORD[45] block");
}
