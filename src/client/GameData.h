#pragma once

namespace citlali::client::data
{
inline constexpr const wchar_t* kGrassTags[] = {
    L"Area_Ndkl_",
    L"Area_Nt_",
    L"Area_Fd_",
    L"Area_Xm_",
    L"Area_Ly_",
    L"Stages_M",
    L"BigWorld_",
};

inline constexpr const wchar_t* kGuardWhitelist[] = {
    L"45694132064",
    L"24339714898",
    L"41376171429",
    L"15605228819",
    L"7448990007",
    L"24196747524",
};

inline constexpr const wchar_t* kGuardedColor = L"#FFFFFF99";
inline constexpr const wchar_t* kTrustedColor = L"#00FF00FF";

inline constexpr const char* kPaimonRegularPath = "/EntityRoot/OtherGadgetRoot/NPC_Guide_Paimon(Clone)";
inline constexpr const char* kPaimonDivePath = "/EntityRoot/OtherGadgetRoot/NPC_Guide_Paimon_Dive(Clone)";
inline constexpr const char* kPaimonBeydPath = "/EntityRoot/OtherGadgetRoot/Beyd_NPC_Kanban_Paimon(Clone)";
inline constexpr const char* kProfileUidPath = "/Canvas/Pages/PlayerProfilePage/GrpProfile/Right/GrpPlayerCard/UID/Layout/PlayerID";
inline constexpr const char* kProfileNamePath = "/Canvas/Pages/PlayerProfilePage/GrpProfile/Right/GrpPlayerCard/Layout/PlayerName/TxtName";
inline constexpr const char* kProfileBirthdayPath = "/Canvas/Pages/PlayerProfilePage/GrpProfile/Right/GrpPlayerCard/Layout/Birthday/TxtDate";
inline constexpr const char* kChatPath = "/Canvas/Dialogs/DialogLayer(Clone)/ChatDialog";
inline constexpr const char* kWatermarkUidPath = "/BetaWatermarkCanvas(Clone)/Panel/TxtUID";
inline constexpr const char* kQuestBannerPath = "/Canvas/Pages/InLevelMapPage/GrpMap/GrpPointTips/Layout/QuestBanner";
inline constexpr const char* kBagPagePath = "/Canvas/Pages/BagPage";

inline constexpr const char* kCraftPage = "SynthesisPage";
inline constexpr const char* kExplorationPage = "0";
}
