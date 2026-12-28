#pragma once

namespace citlali::contract
{
enum class LoadState : DWORD
{
    None = 0,
    Error = 1,
    Started = 2,
    Stopped = 3,
};

inline constexpr std::size_t kAutopickupBlacklistBytes = 512;
inline constexpr std::size_t kConfigPathChars = 260;

// Shared-memory control block mapped by both host and plugin. Business
// settings are delivered through a JSON file whose path lives in this block;
// the host bumps `config_revision` after replacing the file so the plugin can
// reload lightweight per-frame.
struct SharedHeader
{
    DWORD bytes;
    LoadState state;
    DWORD last_error;
    DWORD uid;
    BOOL global_server;
    BOOL host_supplies_offsets;
    DWORD config_revision;
    DWORD reserved;
    wchar_t config_path[kConfigPathChars];
    OffsetTable offsets;
};

static_assert(sizeof(SharedHeader) == 732, "SharedHeader size must match host");
static_assert(offsetof(SharedHeader, bytes) == 0, "bytes offset changed");
static_assert(offsetof(SharedHeader, state) == 4, "state offset changed");
static_assert(offsetof(SharedHeader, last_error) == 8, "last error offset changed");
static_assert(offsetof(SharedHeader, uid) == 12, "uid offset changed");
static_assert(offsetof(SharedHeader, global_server) == 16, "global server offset changed");
static_assert(offsetof(SharedHeader, host_supplies_offsets) == 20, "provide offsets offset changed");
static_assert(offsetof(SharedHeader, config_revision) == 24, "config revision offset changed");
static_assert(offsetof(SharedHeader, config_path) == 32, "config path offset changed");
static_assert(offsetof(SharedHeader, offsets) == 552, "offset table offset changed");

// Process-local runtime settings filled from the JSON config file and the
// shared header. Field names stay in sync with the config loader keys.
struct SharedConfig
{
    DWORD bytes;
    LoadState state;
    DWORD last_error;
    DWORD uid;
    BOOL global_server;
    BOOL host_supplies_offsets;

    BOOL fov_override;
    FLOAT fov_value;
    BOOL lock_perspective;
    BOOL hide_fog;
    BOOL fps_override;
    DWORD target_fps;
    BOOL skip_team_progress;
    BOOL hide_quest_banner;
    BOOL lock_camera;
    BOOL hide_damage_numbers;
    BOOL touch_input;
    BOOL route_combine;
    BOOL keep_resin_106;
    BOOL keep_resin_201;
    BOOL keep_resin_107009;
    BOOL keep_resin_107012;
    BOOL keep_resin_220007;
    BOOL keep_paimon_visible;
    BOOL verbose_log;
    BOOL hide_profile_details;
    BOOL hide_grass;
    BOOL pad_auto_switch;
    BOOL fast_clock_skip;
    DWORD craft_hotkey;
    BOOL block_map_open;
    BOOL hide_dive_mosaic;
    BOOL fast_dialog;
    BOOL route_catherine;
    BOOL legacy_paimon_menu;
    DWORD artifact_lock_hotkey;

    OffsetTable offsets;

    // 扩展配置：宿主的“启用游戏增强”总开关与自动拾取配置。
    BOOL enable_enhancements;
    BOOL autopickup_enabled;
    BOOL autopickup_star1;
    BOOL autopickup_star2;
    BOOL autopickup_star3;
    BOOL autopickup_star4;
    BOOL autopickup_artifact;
    BOOL autopickup_collectible;
    DWORD autopickup_preset;
    char autopickup_blacklist1[kAutopickupBlacklistBytes];
    char autopickup_blacklist2[kAutopickupBlacklistBytes];
    char autopickup_blacklist3[kAutopickupBlacklistBytes];

    // UID 水印显示：替换画面右下角 UID 文本（仅当开关开启且文本非空时生效）。
    BOOL enable_custom_uid_text;
    char custom_uid_text[128];
};

static_assert(offsetof(SharedConfig, offsets) == 144,
    "prefix part of SharedConfig must remain 144 bytes");
static_assert(sizeof(SharedConfig) == 144 + sizeof(OffsetTable) + 9 * sizeof(DWORD) + 3 * kAutopickupBlacklistBytes
        + sizeof(DWORD) + 128,
    "SharedConfig must be the 144-byte prefix, offset table and extended config");

static_assert(offsetof(SharedConfig, uid) == 12, "uid offset changed");
static_assert(offsetof(SharedConfig, fov_override) == 24, "fov override offset changed");
static_assert(offsetof(SharedConfig, fov_value) == 28, "fov value offset changed");
static_assert(offsetof(SharedConfig, target_fps) == 44, "target fps offset changed");
static_assert(offsetof(SharedConfig, keep_resin_106) == 72, "resin 106 offset changed");
static_assert(offsetof(SharedConfig, craft_hotkey) == 116, "craft hotkey offset changed");
static_assert(offsetof(SharedConfig, fast_dialog) == 128, "fast dialog offset changed");
static_assert(offsetof(SharedConfig, legacy_paimon_menu) == 136, "legacy paimon offset changed");
static_assert(offsetof(SharedConfig, artifact_lock_hotkey) == 140, "artifact lock hotkey offset changed");
static_assert(offsetof(SharedConfig, enable_enhancements) == 324, "enable enhancements offset changed");
static_assert(offsetof(SharedConfig, autopickup_enabled) == 328, "autopickup enabled offset changed");
static_assert(offsetof(SharedConfig, autopickup_preset) == 356, "autopickup preset offset changed");
static_assert(offsetof(SharedConfig, autopickup_blacklist1) == 360, "autopickup blacklist1 offset changed");
static_assert(offsetof(SharedConfig, autopickup_blacklist2) == 360 + kAutopickupBlacklistBytes, "autopickup blacklist2 offset changed");
static_assert(offsetof(SharedConfig, autopickup_blacklist3) == 360 + 2 * kAutopickupBlacklistBytes, "autopickup blacklist3 offset changed");
static_assert(sizeof(SharedConfig) == 2028, "SharedConfig total size changed");
static_assert(offsetof(SharedConfig, enable_custom_uid_text) == 1896, "custom uid offset changed");
static_assert(offsetof(SharedConfig, custom_uid_text) == 1900, "custom uid text offset changed");
}
