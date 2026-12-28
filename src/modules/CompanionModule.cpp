#include "plugin.h"

namespace citlali::mod
{
namespace
{
using PaimonHookFn = void (*)(void*, void*, bool);
using ActiveQueryFn = bool (*)(void*);

constexpr const char* kActorPaths[] = {
    client::data::kPaimonRegularPath,
    client::data::kPaimonDivePath,
    client::data::kPaimonBeydPath,
};
}

CompanionModule* CompanionModule::self_ = nullptr;

void CompanionModule::init()
{
    self_ = this;
    state_.bridge.prepare_actor_api(state_.config.global_server);
    void* target = state_.image.at(state_.config.offsets[contract::Slot::AvatarPaimonDisappear]);
    rt::install_hook(target, &CompanionModule::on_disappear, &disappear_trampoline_, state_.log, "AvatarPaimonDisappear");
}

void __fastcall CompanionModule::on_disappear(void* self, void* callback, bool directly)
{
    CompanionModule* module = self_;
    if (!module)
        return;

    if (module->disappear_trampoline_)
        rt::call_original<PaimonHookFn>(module->disappear_trampoline_, self, callback, directly);

    if (!module->state_.config.keep_paimon_visible)
        return;

    module->was_visible_ = false;
    module->set_deadline(GetTickCount64(), kSettleMs);
}

bool CompanionModule::deadline_passed(ULONGLONG now) const noexcept
{
    return deadline_ == 0 || now >= deadline_;
}

void CompanionModule::set_deadline(ULONGLONG now, ULONGLONG delay_ms) noexcept
{
    deadline_ = now + delay_ms;
}

void CompanionModule::refresh_actors(ULONGLONG now)
{
    for (std::size_t index = 0; index < actors_.size(); ++index)
        actors_[index] = state_.bridge.find_node(kActorPaths[index]);

    cache_ready_ = actors_[0] || actors_[1] || actors_[2];
    last_scan_ = now;
}
bool CompanionModule::any_actor_visible()
{
    void* query = state_.bridge.fn_get_active;
    __try
    {
        for (void* actor : actors_)
        {
            if (actor && rt::call_fn<ActiveQueryFn>(query, actor))
                return true;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        cache_ready_ = false;
        force_scan_ = true;
        actors_.fill(nullptr);
    }
    return false;
}

void CompanionModule::summon_actor(ULONGLONG now)
{
    last_appear_ = now;
    void* appear = state_.bridge.fn_paimon_appear;
    void* receiver = state_.bridge.paimon_receiver();
    if (!receiver)
        return;
    rt::call_fn<PaimonHookFn>(appear, receiver, nullptr, true);
}

CompanionModule::NextStep CompanionModule::decide_next(ULONGLONG now)
{
    const bool stale = force_scan_ || !cache_ready_ || now - last_scan_ >= kCacheAgeMs;
    if (stale)
    {
        refresh_actors(now);
        force_scan_ = false;
    }

    if (!cache_ready_)
        return NextStep::SummonAndRetry;

    const bool visible = any_actor_visible();
    if (!cache_ready_)
        return NextStep::SummonAndRetry;

    if (visible)
    {
        if (!was_visible_)
        {
            was_visible_ = true;
        }
        return NextStep::Watch;
    }

    if (was_visible_)
    {
        was_visible_ = false;
        state_.log.line("DisplayPaimon: Paimon is hidden");
    }

    const bool cooling_down = last_appear_ != 0 && now - last_appear_ < kAppearGapMs;
    return cooling_down ? NextStep::Watch : NextStep::SummonAndWatch;
}

void CompanionModule::evaluate(ULONGLONG now)
{
    switch (decide_next(now))
    {
    case NextStep::SummonAndRetry:
        summon_actor(now);
        set_deadline(now, kMissingRetryMs);
        break;
    case NextStep::SummonAndWatch:
        summon_actor(now);
        force_scan_ = true;
        set_deadline(now, kVisibleCheckMs);
        break;
    case NextStep::Watch:
        set_deadline(now, kVisibleCheckMs);
        break;
    default:
        break;
    }
}

void CompanionModule::tick()
{
    if (!state_.config.keep_paimon_visible)
    {
        deadline_ = 0;
        return;
    }

    if (!state_.bridge.fn_get_active || !state_.bridge.fn_paimon_appear || !disappear_trampoline_)
        return;

    const ULONGLONG now = GetTickCount64();
    if (now - last_poll_ < kPollGapMs)
        return;
    last_poll_ = now;

    if (!deadline_passed(now))
        return;

    evaluate(now);
}
}
