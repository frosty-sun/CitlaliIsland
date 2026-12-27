#pragma once

namespace citlali::mod
{
// 自动拾取：拦截交互选项回调，按配置的名称分类过滤并在匹配时触发拾取。
class AutopickupModule
{
public:
    explicit AutopickupModule(ModuleState& state) : state_(state) {}

    void init();

private:
    using InteractFn = void* (*)(void*, void*, void*);
    using CountFn = int (*)(void*);
    using ConfirmFn = bool (*)(void*);

    static void* __fastcall on_interact(void* self, void* option, void* third);

    void refresh_if_needed();
    bool matches_pick_name(const char* name);
    void try_pick(void* owner);
    void log_sig_missing(const char* tag) const;

    ModuleState& state_;
    void* intercept_trampoline_ = nullptr;
    void* count_fn_ = nullptr;
    void* confirm_fn_ = nullptr;

    SRWLOCK lock_ = SRWLOCK_INIT;
    bool initialized_ = false;
    ULONGLONG last_refresh_ = 0;
    std::uint64_t config_hash_ = 0;
    std::vector<const char*> categories_;
    std::vector<std::string> blacklist_;

    static AutopickupModule* self_;
};
}
