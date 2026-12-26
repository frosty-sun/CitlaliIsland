#pragma once

namespace citlali::rt
{
template <typename Fn, typename... Args>
inline decltype(auto) call_fn(void* function, Args&&... args)
{
    return reinterpret_cast<Fn>(function)(std::forward<Args>(args)...);
}
}
