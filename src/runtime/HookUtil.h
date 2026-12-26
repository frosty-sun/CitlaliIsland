#pragma once

namespace citlali::rt
{
template <typename Fn>
inline void install_hook(void* target, Fn detour, void** trampoline, const RuntimeLog& log, const char* tag)
{
    if (!target)
        return;

    const MH_STATUS status = MH_CreateHook(target, reinterpret_cast<void*>(detour), trampoline);
    if (status != MH_OK)
        log.format("[Hook] %s install failed: %d", tag, static_cast<int>(status));
}

template <typename Fn, typename... Args>
inline decltype(auto) call_original(void* trampoline, Args&&... args)
{
    return reinterpret_cast<Fn>(trampoline)(std::forward<Args>(args)...);
}
}
