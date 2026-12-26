#pragma once

namespace citlali::mod
{
class CompanionModule
{
public:
    explicit CompanionModule(ModuleState& state) : state_(state) {}

    void init();
    void tick();

private:
    enum class NextStep
    {
        Wait,
        SummonAndRetry,
        SummonAndWatch,
        Watch,
    };

    static void __fastcall on_disappear(void* self, void* callback, bool directly);

    bool deadline_passed(ULONGLONG now) const noexcept;
    void set_deadline(ULONGLONG now, ULONGLONG delay_ms) noexcept;
    void refresh_actors(ULONGLONG now);
    bool any_actor_visible();
    void summon_actor(ULONGLONG now);
    NextStep decide_next(ULONGLONG now);
    void evaluate(ULONGLONG now);

    ModuleState& state_;
    void* disappear_trampoline_ = nullptr;

    std::array<void*, 3> actors_{};
    bool cache_ready_ = false;
    bool force_scan_ = false;
    bool was_visible_ = false;

    ULONGLONG last_poll_ = 0;
    ULONGLONG last_scan_ = 0;
    ULONGLONG deadline_ = 0;
    ULONGLONG last_appear_ = 0;

    static CompanionModule* self_;

    static constexpr ULONGLONG kPollGapMs = 250;
    static constexpr ULONGLONG kVisibleCheckMs = 5000;
    static constexpr ULONGLONG kCacheAgeMs = 30000;
    static constexpr ULONGLONG kMissingRetryMs = 10000;
    static constexpr ULONGLONG kAppearGapMs = 5000;
    static constexpr ULONGLONG kSettleMs = 2500;
};
}
