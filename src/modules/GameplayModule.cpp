#include "plugin.h"

namespace citlali::mod
{
namespace
{
using ResinSetupFn = void (*)(void*);
using CanEnterFn = bool (*)();
using OpenTeamFn = void (*)();
using OpenTeamAdvancedFn = void (*)(bool);
using CombineEntryFn = void (*)(void*);
using CombinePartnerFn = bool (*)(void*, void*, void*, void*, void*, const void*);
using CatherineEntryFn = void (*)(void*);
using CatherineDailyFn = bool (*)(void*, int32_t, const void*);
using CatherineDialogFn = bool (*)(void*, int32_t);
using CatherineCtorFn = void (*)(void*, void*);
using ExplorationFn = bool (*)(void*, void*);

struct RedirectFlag
{
    bool& flag;
    explicit RedirectFlag(bool& value) noexcept : flag(value) { flag = true; }
    ~RedirectFlag() { flag = false; }
};

constexpr double kArtifactRefWidth = 1920.0;
constexpr double kArtifactRefHeight = 1080.0;
constexpr double kArtifactLockRightOffset = 223.5;
constexpr double kArtifactLockTopOffset = 441.0;
constexpr double kArtifactWindowLeftMargin = 100.0;
constexpr double kArtifactWindowRightMargin = 160.0;
constexpr double kArtifactWindowVerticalMargin = 60.0;
constexpr ULONGLONG kArtifactMoveDelayMs = 40;
constexpr ULONGLONG kArtifactPressDelayMs = 30;
constexpr ULONGLONG kArtifactReleaseDelayMs = 80;

struct Rgb
{
    int r;
    int g;
    int b;
};

constexpr Rgb kLockIconGray{ 158, 161, 168 };
constexpr Rgb kLockIconOrange{ 255, 138, 117 };
constexpr Rgb kButtonFillLight{ 243, 239, 234 };
constexpr Rgb kButtonFillDark{ 73, 83, 102 };

int scaled_px(double value, double unit) noexcept
{
    const double scaled = value * unit;
    return scaled >= 0.0
        ? static_cast<int>(scaled + 0.5)
        : static_cast<int>(scaled - 0.5);
}

bool channel_close(int actual, int expected, int tolerance) noexcept
{
    const int delta = actual - expected;
    return (delta >= 0 ? delta : -delta) <= tolerance;
}

// Pixels are BGRA from a top-down 32-bit DIB section.
bool near_rgb(const uint8_t* pixel, Rgb color, int tolerance) noexcept
{
    return channel_close(pixel[2], color.r, tolerance)
        && channel_close(pixel[1], color.g, tolerance)
        && channel_close(pixel[0], color.b, tolerance);
}

bool capture_screen_region(int left, int top, int width, int height, std::vector<uint8_t>& pixels)
{
    HDC screen = GetDC(nullptr);
    if (!screen)
        return false;

    HDC memory = CreateCompatibleDC(screen);
    if (!memory)
    {
        ReleaseDC(nullptr, screen);
        return false;
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits)
    {
        if (bitmap)
            DeleteObject(bitmap);
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
        return false;
    }

    HGDIOBJ previous = SelectObject(memory, bitmap);
    const BOOL copied = BitBlt(memory, 0, 0, width, height, screen, left, top, SRCCOPY);
    if (copied)
    {
        const auto* bytes = static_cast<const uint8_t*>(bits);
        pixels.assign(bytes, bytes + static_cast<std::size_t>(width) * height * 4);
    }

    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return copied != FALSE;
}

void move_cursor_to(POINT point) noexcept
{
    const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 1 || vh <= 1)
    {
        SetCursorPos(point.x, point.y);
        return;
    }

    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = static_cast<LONG>(
        (static_cast<long long>(point.x - vx) * 65535) / (vw - 1));
    input.mi.dy = static_cast<LONG>(
        (static_cast<long long>(point.y - vy) * 65535) / (vh - 1));
    input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    SendInput(1, &input, sizeof(input));
}

void send_mouse_button(bool down) noexcept
{
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
    SendInput(1, &input, sizeof(input));
}
}

GameplayModule* GameplayModule::self_ = nullptr;

void GameplayModule::init_resin_filter()
{
    self_ = this;
    if (state_.config.offsets[contract::Slot::SetupResinList] == 0
        || state_.config.offsets[contract::Slot::ResinList] == 0)
    {
        return;
    }

    void* target = state_.image.at(state_.config.offsets[contract::Slot::SetupResinList]);
    rt::install_hook(target, &GameplayModule::on_resin_setup, &resin_trampoline_, state_.log, "SetupResinList");
}

void GameplayModule::init_fast_dialog()
{
    const DWORD rva = state_.config.offsets[contract::Slot::FastSkipTalk];
    if (rva == 0)
        return;

    void* site = state_.image.at(rva);
    if (!site)
        return;

    const auto* code = static_cast<const uint8_t*>(site);
    const std::size_t patch_len = code[0] == 0x76 ? 2 : 6;
    static constexpr uint8_t kNopBytes[] = { 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 };
    dialog_patch_ = rt::make_patch(site, kNopBytes, patch_len);
    dialog_patch_on_ = state_.config.fast_dialog;
    rt::write_patch(dialog_patch_, dialog_patch_on_);
}

void GameplayModule::init_team_progress()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::OpenTeam]);
    rt::install_hook(target, &GameplayModule::on_open_team, &team_trampoline_, state_.log, "OpenTeam");
}

void GameplayModule::init_combine()
{
    self_ = this;
    void* target = state_.image.at(state_.config.offsets[contract::Slot::CombineEntry]);
    rt::install_hook(target, &GameplayModule::on_combine_entry, &combine_trampoline_, state_.log, "CombineEntry");
}

void GameplayModule::init_catherine()
{
    self_ = this;
    const contract::OffsetTable& offsets = state_.config.offsets;
    const DWORD entry_rva = offsets[contract::Slot::CatherineEntry];
    const DWORD dialog_rva = offsets[contract::Slot::CatherineOpenDialog];
    const bool shared_entry = entry_rva != 0 && entry_rva == dialog_rva;

    if (shared_entry)
    {
        void* target = state_.image.at(entry_rva);
        rt::install_hook(target, &GameplayModule::on_catherine_daily, &catherine_entry_trampoline_, state_.log, "CatherineDaily");
    }
    else if (entry_rva != 0)
    {
        void* target = state_.image.at(entry_rva);
        rt::install_hook(target, &GameplayModule::on_catherine_entry, &catherine_entry_trampoline_, state_.log, "CatherineEntry");
    }

    const DWORD ctor_rva = offsets[contract::Slot::CatherineDialogCtor];
    if (ctor_rva != 0 && !shared_entry)
    {
        void* target = state_.image.at(ctor_rva);
        rt::install_hook(target, &GameplayModule::on_catherine_ctor, &catherine_ctor_trampoline_, state_.log, "CatherineDialogCtor");
    }
}

void GameplayModule::tick_fast_dialog()
{
    if (!dialog_patch_.ready())
        return;

    const bool next_state = state_.config.fast_dialog;
    if (next_state == dialog_patch_on_)
        return;

    dialog_patch_on_ = next_state;
    rt::write_patch(dialog_patch_, next_state);
}

void GameplayModule::tick_combine()
{
    if (state_.craft_pending.exchange(false))
        open_craft(true);
}

bool GameplayModule::find_artifact_lock_button(POINT& screen_point) const
{
    HWND window = state_.window.handle();
    if (!window)
        return false;

    RECT client{};
    if (!GetClientRect(window, &client))
        return false;

    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width < 320 || height < 180)
        return false;

    // Genshin scales its UI with min(width / 1920, height / 1080) and anchors
    // the detail panel to the right edge. Search only a small window around
    // the expected lock button instead of the whole right side of the screen.
    const double scale = (std::min)(
        static_cast<double>(width) / kArtifactRefWidth,
        static_cast<double>(height) / kArtifactRefHeight);
    const double ref_x = width - kArtifactLockRightOffset * scale;
    const double ref_y = kArtifactLockTopOffset * scale;
    const int left = std::clamp(
        static_cast<int>(ref_x - kArtifactWindowLeftMargin * scale), 0, width);
    const int right = std::clamp(
        static_cast<int>(ref_x + kArtifactWindowRightMargin * scale), 0, width);
    const int top = std::clamp(
        static_cast<int>(ref_y - kArtifactWindowVerticalMargin * scale), 0, height);
    const int bottom = std::clamp(
        static_cast<int>(ref_y + kArtifactWindowVerticalMargin * scale), 0, height);
    const int region_width = right - left;
    const int region_height = bottom - top;
    if (region_width <= 0 || region_height <= 0)
        return false;

    POINT origin{};
    if (!ClientToScreen(window, &origin))
        return false;

    std::vector<uint8_t> pixels;
    if (!capture_screen_region(origin.x + left, origin.y + top, region_width, region_height, pixels))
        return false;

    auto pixel_at = [&pixels, region_width](int x, int y) noexcept -> const uint8_t*
    {
        return pixels.data() + (static_cast<std::size_t>(y) * region_width + x) * 4;
    };

    auto is_icon_color = [&pixel_at](int x, int y) noexcept
    {
        const uint8_t* pixel = pixel_at(x, y);
        return near_rgb(pixel, kLockIconGray, 18) || near_rgb(pixel, kLockIconOrange, 25);
    };

    // Button geometry is derived from the measured icon height instead of
    // assuming a fixed resolution or aspect ratio.
    auto is_lock_button = [&pixel_at, region_width, region_height](
        int cx, int cy, int icon_height, bool orange) noexcept
    {
        const double unit = static_cast<double>(icon_height);
        const int dx = (std::max)(2, scaled_px(0.55, unit));
        const int dy = (std::max)(1, scaled_px(0.45, unit));
        const Rgb fill = orange ? kButtonFillDark : kButtonFillLight;
        const int offsets[][2] = {
            { -dx, 0 }, { dx, 0 },
            { -dx, -dy }, { -dx, dy }, { dx, -dy }, { dx, dy },
        };
        int fill_hits = 0;
        for (const auto& offset : offsets)
        {
            const int x = cx + offset[0];
            const int y = cy + offset[1];
            if (x < 0 || y < 0 || x >= region_width || y >= region_height)
                continue;
            if (near_rgb(pixel_at(x, y), fill, 16))
                ++fill_hits;
        }
        if (fill_hits < 5)
            return false;

        const int star_offsets[][2] = {
            { scaled_px(1.29, unit), scaled_px(-0.58, unit) },
            { scaled_px(2.39, unit), scaled_px(-0.58, unit) },
        };
        int star_hits = 0;
        for (const auto& offset : star_offsets)
        {
            const int x = cx + offset[0];
            const int y = cy + offset[1];
            if (x < 0 || y < 0 || x >= region_width || y >= region_height)
                continue;
            const uint8_t* pixel = pixel_at(x, y);
            if (near_rgb(pixel, kButtonFillLight, 16) || near_rgb(pixel, kButtonFillDark, 18))
                ++star_hits;
        }
        return star_hits >= 1;
    };

    struct Candidate
    {
        int x = 0;
        int y = 0;
        bool found = false;
    };
    Candidate gray_candidate{};
    Candidate orange_candidate{};

    const int min_box_side = (std::max)(4, scaled_px(8.0, scale));
    const int max_box_side = (std::max)(16, scaled_px(60.0, scale));
    const int min_pixels = (std::max)(8, scaled_px(24.0, scale * scale));

    std::vector<uint8_t> visited(static_cast<std::size_t>(region_width) * region_height, 0);
    std::vector<int> stack;
    stack.reserve(1024);

    for (int y = 0; y < region_height; ++y)
    {
        for (int x = 0; x < region_width; ++x)
        {
            const std::size_t start = static_cast<std::size_t>(y) * region_width + x;
            if (visited[start] || !is_icon_color(x, y))
                continue;

            stack.clear();
            stack.push_back(static_cast<int>(start));
            visited[start] = 1;

            int count = 0;
            int min_x = x;
            int max_x = x;
            int min_y = y;
            int max_y = y;
            int gray_count = 0;
            int orange_count = 0;

            while (!stack.empty())
            {
                const int current = stack.back();
                stack.pop_back();
                const int px = current % region_width;
                const int py = current / region_width;
                ++count;
                if (px < min_x)
                    min_x = px;
                if (px > max_x)
                    max_x = px;
                if (py < min_y)
                    min_y = py;
                if (py > max_y)
                    max_y = py;

                const uint8_t* color = pixel_at(px, py);
                if (near_rgb(color, kLockIconOrange, 25))
                    ++orange_count;
                else if (near_rgb(color, kLockIconGray, 18))
                    ++gray_count;

                for (int oy = -1; oy <= 1; ++oy)
                {
                    for (int ox = -1; ox <= 1; ++ox)
                    {
                        if (ox == 0 && oy == 0)
                            continue;
                        const int nx = px + ox;
                        const int ny = py + oy;
                        if (nx < 0 || ny < 0 || nx >= region_width || ny >= region_height)
                            continue;
                        const std::size_t next = static_cast<std::size_t>(ny) * region_width + nx;
                        if (visited[next] || !is_icon_color(nx, ny))
                            continue;
                        visited[next] = 1;
                        stack.push_back(static_cast<int>(next));
                    }
                }
            }

            if (count < min_pixels)
                continue;

            const int box_width = max_x - min_x + 1;
            const int box_height = max_y - min_y + 1;
            if (box_width < min_box_side || box_height < min_box_side
                || box_width > max_box_side || box_height > max_box_side)
            {
                continue;
            }

            const double aspect = static_cast<double>(box_width) / box_height;
            if (aspect < 0.35 || aspect > 1.6)
                continue;
            const double density = static_cast<double>(count)
                / (static_cast<double>(box_width) * box_height);
            if (density < 0.15)
                continue;

            const int cx = (min_x + max_x) / 2;
            const int cy = (min_y + max_y) / 2;
            const bool orange = orange_count > gray_count;
            if (!is_lock_button(cx, cy, box_height, orange))
                continue;

            Candidate& candidate = orange ? orange_candidate : gray_candidate;
            if (!candidate.found || cx < candidate.x)
                candidate = Candidate{ cx, cy, true };
        }
    }

    const Candidate& chosen = orange_candidate.found ? orange_candidate : gray_candidate;
    if (!chosen.found)
        return false;

    screen_point.x = origin.x + left + chosen.x;
    screen_point.y = origin.y + top + chosen.y;
    return true;
}

bool GameplayModule::bag_page_active()
{
    if (!state_.bridge.fn_find_string
        || !state_.bridge.fn_find_node
        || !state_.bridge.fn_get_active)
    {
        return false;
    }

    bool active = false;
    __try
    {
        void* node = state_.bridge.find_node(client::data::kBagPagePath);
        active = node != nullptr && state_.bridge.node_active(node);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
    return active;
}

void GameplayModule::tick_artifact_lock()
{
    const ULONGLONG now = GetTickCount64();
    if (artifact_stage_ == ArtifactClickStage::MoveCursor)
    {
        if (now >= artifact_deadline_)
        {
            send_mouse_button(true);
            artifact_stage_ = ArtifactClickStage::ButtonDown;
            artifact_deadline_ = now + kArtifactPressDelayMs;
        }
    }
    else if (artifact_stage_ == ArtifactClickStage::ButtonDown)
    {
        if (now >= artifact_deadline_)
        {
            send_mouse_button(false);
            artifact_stage_ = ArtifactClickStage::ButtonUp;
            artifact_deadline_ = now + kArtifactReleaseDelayMs;
        }
    }
    else if (artifact_stage_ == ArtifactClickStage::ButtonUp)
    {
        if (now >= artifact_deadline_)
        {
            SetCursorPos(artifact_saved_cursor_.x, artifact_saved_cursor_.y);
            artifact_stage_ = ArtifactClickStage::None;
        }
    }

    if (!state_.artifact_lock_pending.exchange(false))
        return;
    if (state_.config.artifact_lock_hotkey == 0
        || artifact_stage_ != ArtifactClickStage::None
        || state_.scene.guarded())
    {
        return;
    }
    if (!bag_page_active())
        return;

    POINT target{};
    if (!find_artifact_lock_button(target))
        return;

    GetCursorPos(&artifact_saved_cursor_);
    move_cursor_to(target);
    artifact_stage_ = ArtifactClickStage::MoveCursor;
    artifact_deadline_ = now + kArtifactMoveDelayMs;
    state_.log.format("[ArtifactLock] Clicking (%ld, %ld)", target.x, target.y);
}

bool GameplayModule::open_craft(bool require_can_enter)
{
    if (require_can_enter)
    {
        if (!state_.bridge.fn_can_enter)
            return false;
        if (!rt::call_fn<CanEnterFn>(state_.bridge.fn_can_enter))
            return false;
    }

    if (!state_.bridge.fn_find_string || !state_.bridge.fn_craft_partner)
        return false;

    void* page_name = state_.bridge.intern_text(client::data::kCraftPage);
    if (!page_name)
        return false;

    return rt::call_fn<CombinePartnerFn>(
        state_.bridge.fn_craft_partner,
        page_name, nullptr, nullptr, nullptr, nullptr, nullptr);
}

bool GameplayModule::can_redirect() const noexcept
{
    return !redirecting_ && state_.blocked(state_.config.route_catherine);
}

bool GameplayModule::next_call_is_odd() noexcept
{
    ++call_counter_;
    return (call_counter_ & 1u) != 0u;
}

void GameplayModule::forward_catherine_entry(void* self)
{
    if (catherine_entry_trampoline_)
        rt::call_original<CatherineEntryFn>(catherine_entry_trampoline_, self);
}

bool GameplayModule::open_catherine_dialog()
{
    if (!dialog_system_)
    {
        return false;
    }

    void* function = state_.bridge.fn_catherine_dialog;
    if (!function)
        return false;

    __try
    {
        rt::call_fn<CatherineDialogFn>(function, dialog_system_, 0);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool GameplayModule::open_exploration_page()
{
    void* function = state_.bridge.fn_exploration;
    if (!function || !state_.bridge.fn_find_string)
        return false;

    void* page_id = state_.bridge.intern_text(client::data::kExplorationPage);
    if (!page_id)
        return false;

    __try
    {
        return rt::call_fn<ExplorationFn>(function, nullptr, page_id);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

void GameplayModule::capture_dialog_system(void* self)
{
    if (!self || dialog_system_)
        return;
    dialog_system_ = self;
}

void __fastcall GameplayModule::on_resin_setup(void* self)
{
    GameplayModule* module = self_;
    if (!module)
        return;

    if (module->resin_trampoline_)
        rt::call_original<ResinSetupFn>(module->resin_trampoline_, self);

    void* list = managed::read_pointer(
        self, module->state_.config.offsets[contract::Slot::ResinList]);
    if (!list)
        return;

    struct ResinRule
    {
        uint32_t id;
        BOOL keep;
    };
    const contract::SharedConfig& config = module->state_.config;
    const ResinRule rules[] = {
        { 106, config.keep_resin_106 },
        { 201, config.keep_resin_201 },
        { 107009, config.keep_resin_107009 },
        { 107012, config.keep_resin_107012 },
        { 220007, config.keep_resin_220007 },
    };

    managed::remove_from_list<uint64_t>(list, [&rules](uint64_t item)
    {
        const uint32_t high = static_cast<uint32_t>(item >> 32);
        const uint32_t low = static_cast<uint32_t>(item);
        for (const ResinRule& rule : rules)
        {
            if (!rule.keep && (high == rule.id || low == rule.id))
                return true;
        }
        return false;
    });
}

void __fastcall GameplayModule::on_open_team()
{
    GameplayModule* module = self_;
    if (!module)
        return;

    const bool can_try_skip = module->state_.blocked(module->state_.config.skip_team_progress)
        && module->state_.bridge.fn_can_enter
        && module->state_.bridge.fn_team_advanced;
    if (can_try_skip && rt::call_fn<CanEnterFn>(module->state_.bridge.fn_can_enter))
    {
        rt::call_fn<OpenTeamAdvancedFn>(module->state_.bridge.fn_team_advanced, false);
        return;
    }

    if (module->team_trampoline_)
        rt::call_original<OpenTeamFn>(module->team_trampoline_);
}

void __fastcall GameplayModule::on_combine_entry(void* self)
{
    GameplayModule* module = self_;
    if (!module)
        return;

    const bool redirected = module->state_.blocked(module->state_.config.route_combine)
        && module->open_craft(false);
    if (redirected)
        return;

    if (module->combine_trampoline_)
        rt::call_original<CombineEntryFn>(module->combine_trampoline_, self);
}

bool __fastcall GameplayModule::on_catherine_daily(void* self, int32_t index, const void* method)
{
    GameplayModule* module = self_;
    if (!module || !module->catherine_entry_trampoline_)
        return false;

    if (module->can_redirect())
    {
        const bool odd = module->next_call_is_odd();
        if (!odd)
        {
            RedirectFlag scope(module->redirecting_);
            if (module->open_exploration_page())
                return false;
        }
    }

    return rt::call_original<CatherineDailyFn>(
        module->catherine_entry_trampoline_, self, index, method);
}

void __fastcall GameplayModule::on_catherine_entry(void* self)
{
    GameplayModule* module = self_;
    if (!module)
        return;

    const bool odd = module->next_call_is_odd();
    if (module->can_redirect())
    {
        RedirectFlag scope(module->redirecting_);
        const bool handled = odd ? module->open_catherine_dialog() : module->open_exploration_page();
        if (handled)
            return;
    }

    module->forward_catherine_entry(self);
}

void __fastcall GameplayModule::on_catherine_ctor(void* self, void* method)
{
    GameplayModule* module = self_;
    if (!module)
        return;

    module->capture_dialog_system(self);
    if (module->catherine_ctor_trampoline_)
        rt::call_original<CatherineCtorFn>(module->catherine_ctor_trampoline_, self, method);
}
}
