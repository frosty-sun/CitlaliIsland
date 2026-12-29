#include "plugin.h"

#ifndef CITLALI_ISLAND_VERSION
#define CITLALI_ISLAND_VERSION "unknown"
#endif

namespace citlali::app
{
namespace
{
constexpr wchar_t kSharedRegion[] = L"4F3E8543-40F7-4808-82DC-21E48A6037A7";

struct ModuleSession
{
    contract::SharedHeader* header = nullptr;
    PluginApp* app = nullptr;
    std::atomic<bool> ready{ false };
};

ModuleSession g_session;

void open_debug_console()
{
    if (!AllocConsole())
        return;
    FILE* outputs[] = { stdout, stderr, stdin };
    const char* targets[] = { "CONOUT$", "CONOUT$", "CONIN$" };
    const char* modes[] = { "w", "w", "r" };
    for (std::size_t index = 0; index < 3; ++index)
    {
        FILE* stream = nullptr;
        freopen_s(&stream, targets[index], modes[index], outputs[index]);
    }
}

void append_debug_log(const char* format, ...)
{
    char temp[MAX_PATH]{};
    const DWORD length = GetTempPathA(MAX_PATH, temp);
    if (length == 0 || length >= MAX_PATH)
        return;
    std::string path(temp);
    path += "citlali-island-banner.log";
    FILE* file = nullptr;
    if (fopen_s(&file, path.c_str(), "a") != 0 || !file)
        return;
    SYSTEMTIME time{};
    GetLocalTime(&time);
    std::fprintf(file, "[%02u:%02u:%02u.%03u] ",
        static_cast<unsigned>(time.wHour),
        static_cast<unsigned>(time.wMinute),
        static_cast<unsigned>(time.wSecond),
        static_cast<unsigned>(time.wMilliseconds));
    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fputc('\n', file);
    std::fclose(file);
}
}

PluginApp::PluginApp(contract::SharedHeader& header)
    : header_(header)
    , config_{}
    , image_(rt::GameImage::locate())
    , log_(config_)
    , window_(config_, log_)
    , pad_(log_, window_)
    , scene_(log_)
    , bridge_(image_)
    , engine_(config_, header_, image_, log_, window_, pad_, scene_, bridge_)
{
    config_.uid = header.uid;
    config_.global_server = header.global_server;
    config_.host_supplies_offsets = header.host_supplies_offsets;
    config_.offsets = header.offsets;
}

bool PluginApp::start()
{
    if (!image_.ready())
        return false;

    // 业务配置来自 JSON 文件，需在读取 verbose_log 之前加载。
    engine_.reload_config(true);

    // 日志与诊断写到插件配置文件同目录，工具箱诊断页直接读取。
    log_.open_file(header_.config_path);
    {
        char session[192]{};
        std::snprintf(session, sizeof(session),
            "=== CitlaliIsland v%s session start (exe=%s, global=%d, enhancements=%d, autopickup=%d, debug=%d) ===",
            CITLALI_ISLAND_VERSION,
            image_.global_build() ? "GenshinImpact.exe" : "YuanShen.exe",
            static_cast<int>(config_.global_server),
            static_cast<int>(config_.enable_enhancements),
            static_cast<int>(config_.autopickup_enabled),
            static_cast<int>(config_.verbose_log));
        log_.event(session);
    }

    if (config_.verbose_log)
        open_debug_console();

    if (MH_Initialize() != MH_OK)
    {
        log_.event("MH_Initialize failed");
        client::OffsetReport empty;
        (void)write_diagnostics(
            DiagnosticsInput{ config_, header_, image_, empty, false, "MH_Initialize failed" });
        return false;
    }
    hooks_ready_ = true;

    if (config_.verbose_log)
    {
        std::cout << "CitlaliIsland loaded in debug mode." << std::endl;
        dump_config();
    }

    client::OffsetReport report;
    client::resolve_offsets(image_, config_, bridge_, log_, &report);
    bridge_.bind(config_.offsets);
    engine_.initialize();

    {
        char summary[192]{};
        const std::size_t used = report.used_signature_count();
        const std::size_t failed = report.failed_signature_count();
        std::snprintf(summary, sizeof(summary),
            "Offsets resolved: %zu/%zu slots; signatures matched %zu/%zu used (%zu failed); warnings: %zu",
            report.resolved_slot_count(), contract::kSlotCount,
            used - failed, used, failed, report.warnings.size());
        log_.event(summary);
        for (const std::string& warning : report.warnings)
            log_.event(warning);
    }

    if (config_.verbose_log)
        dump_offsets();

    const MH_STATUS enable_status = MH_EnableHook(MH_ALL_HOOKS);
    if (config_.verbose_log)
        append_debug_log("enable-all status=%d", static_cast<int>(enable_status));

    const bool hooks_enabled = enable_status == MH_OK;
    const char* diagnostics_error = nullptr;
    char hook_error[96]{};
    if (!hooks_enabled)
    {
        std::snprintf(hook_error, sizeof(hook_error),
            "MH_EnableHook failed (status=%d)", static_cast<int>(enable_status));
        report.warn(hook_error);
        log_.event(hook_error);
        diagnostics_error = hook_error;
    }

    if (!write_diagnostics(
            DiagnosticsInput{ config_, header_, image_, report, hooks_enabled, diagnostics_error }))
        log_.event("Failed to write island-diagnostics.json");

    if (!hooks_enabled)
    {
        MH_Uninitialize();
        hooks_ready_ = false;
        return false;
    }

    return true;
}

void PluginApp::dump_config() const
{
    log_.line("=== IslandEnvironment Config ===");
    log_.format("Uid = %lu", config_.uid);
    log_.format("IsOversea = %d", static_cast<int>(config_.global_server));
    log_.format("ProvideOffsets = %d", static_cast<int>(config_.host_supplies_offsets));
    log_.format("EnableSetFov = %d (FOV=%.2f)", static_cast<int>(config_.fov_override), config_.fov_value);
    log_.format("DisablePlayerPerspective = %d", static_cast<int>(config_.lock_perspective));
    log_.format("DisablePlayerDiveMosaic = %d", static_cast<int>(config_.hide_dive_mosaic));
    log_.format("DisableFog = %d", static_cast<int>(config_.hide_fog));
    log_.format("EnableSetFps = %d (TargetFps=%lu)", static_cast<int>(config_.fps_override), config_.target_fps);
    log_.format("RemoveTeamProgress = %d", static_cast<int>(config_.skip_team_progress));
    log_.format("HideQuestBanner = %d", static_cast<int>(config_.hide_quest_banner));
    log_.format("DisableCameraMove = %d", static_cast<int>(config_.lock_camera));
    log_.format("DisableDamageText = %d", static_cast<int>(config_.hide_damage_numbers));
    log_.format("TouchMode = %d", static_cast<int>(config_.touch_input));
    log_.format("RedirectCombine = %d", static_cast<int>(config_.route_combine));
    log_.format("ResinItem000106 = %d", static_cast<int>(config_.keep_resin_106));
    log_.format("ResinItem000201 = %d", static_cast<int>(config_.keep_resin_201));
    log_.format("ResinItem107009 = %d", static_cast<int>(config_.keep_resin_107009));
    log_.format("ResinItem107012 = %d", static_cast<int>(config_.keep_resin_107012));
    log_.format("ResinItem220007 = %d", static_cast<int>(config_.keep_resin_220007));
    log_.format("DisplayPaimon = %d", static_cast<int>(config_.keep_paimon_visible));
    log_.format("DebugMode = %d", static_cast<int>(config_.verbose_log));
    log_.format("HidePlayerInfo = %d", static_cast<int>(config_.hide_profile_details));
    log_.format("HideGrass = %d", static_cast<int>(config_.hide_grass));
    log_.format("GamepadHotSwitch = %d", static_cast<int>(config_.pad_auto_switch));
    log_.format("InLevelClockPageSpeedUp = %d", static_cast<int>(config_.fast_clock_skip));
    log_.format("CombineHotkey = 0x%lX", config_.craft_hotkey);
    log_.format("WeakMapCheck = %d", static_cast<int>(config_.block_map_open));
    log_.format("FastSkipTalk = %d", static_cast<int>(config_.fast_dialog));
    log_.format("RedirectCatherine = %d", static_cast<int>(config_.route_catherine));
    log_.format("LegacyPaimonMenu = %d", static_cast<int>(config_.legacy_paimon_menu));
    log_.format("ArtifactLockHotkey = 0x%lX", config_.artifact_lock_hotkey);
    log_.format("EnableCustomUidText = %d", static_cast<int>(config_.enable_custom_uid_text));
    log_.format("CustomUidText = %s", config_.custom_uid_text);
    log_.format("EnhancementsEnabled = %d", static_cast<int>(config_.enable_enhancements));
    log_.format("AutoPickup = %d (star=%d%d%d%d artifact=%d collectible=%d preset=%lu)",
        static_cast<int>(config_.autopickup_enabled),
        static_cast<int>(config_.autopickup_star1),
        static_cast<int>(config_.autopickup_star2),
        static_cast<int>(config_.autopickup_star3),
        static_cast<int>(config_.autopickup_star4),
        static_cast<int>(config_.autopickup_artifact),
        static_cast<int>(config_.autopickup_collectible),
        config_.autopickup_preset);
}

void PluginApp::dump_offsets() const
{
    log_.line("=== GameOffsets ===");
    for (std::size_t index = 0; index < contract::kSlotCount; ++index)
        log_.format("  slot[%02zu] = 0x%lX", index, config_.offsets.slots[index]);
}
DWORD WINAPI PluginApp::worker_main(LPVOID)
{
    HANDLE mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, kSharedRegion);
    if (!mapping)
        return 1;

    g_session.header = static_cast<contract::SharedHeader*>(
        MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 0));
    CloseHandle(mapping);
    if (!g_session.header)
        return 1;

    g_session.header->bytes = sizeof(contract::SharedHeader);
    g_session.header->state = contract::LoadState::Started;

    // Keep the app alive for the lifetime of the process: detours point into it.
    auto* instance = new PluginApp(*g_session.header);
    if (!instance->start())
    {
        g_session.header->state = contract::LoadState::Error;
        delete instance;
        return 1;
    }

    g_session.app = instance;
    g_session.ready.store(instance->hooks_ready());
    return 0;
}

void PluginApp::shutdown_module()
{
    if (g_session.ready.exchange(false))
    {
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
    }
    if (g_session.header)
    {
        g_session.header->state = contract::LoadState::Stopped;
        UnmapViewOfFile(g_session.header);
        g_session.header = nullptr;
    }
}

}
