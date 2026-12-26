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

// Memory image shared with the launcher. Field offsets and sizes are part of
// the wire contract: the launcher reads/writes this block directly.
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
};

static_assert(offsetof(SharedConfig, offsets) == 144,
    "prefix part of SharedConfig must remain 144 bytes");
static_assert(sizeof(SharedConfig) == 144 + sizeof(OffsetTable),
    "SharedConfig must be the 144-byte prefix plus 45 DWORD offsets");

static_assert(offsetof(SharedConfig, uid) == 12, "uid offset changed");
static_assert(offsetof(SharedConfig, fov_override) == 24, "fov override offset changed");
static_assert(offsetof(SharedConfig, fov_value) == 28, "fov value offset changed");
static_assert(offsetof(SharedConfig, target_fps) == 44, "target fps offset changed");
static_assert(offsetof(SharedConfig, keep_resin_106) == 72, "resin 106 offset changed");
static_assert(offsetof(SharedConfig, craft_hotkey) == 116, "craft hotkey offset changed");
static_assert(offsetof(SharedConfig, fast_dialog) == 128, "fast dialog offset changed");
static_assert(offsetof(SharedConfig, legacy_paimon_menu) == 136, "legacy paimon offset changed");
static_assert(offsetof(SharedConfig, artifact_lock_hotkey) == 140, "artifact lock hotkey offset changed");
}
