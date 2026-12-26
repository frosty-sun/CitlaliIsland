#include "plugin.h"

namespace citlali::rt
{
namespace
{
bool raw_write(void* site, const void* bytes, std::size_t length)
{
    DWORD previous = 0;
    if (!VirtualProtect(site, length, PAGE_EXECUTE_READWRITE, &previous))
        return false;

    std::memcpy(site, bytes, length);
    DWORD restored = 0;
    VirtualProtect(site, length, previous, &restored);
    FlushInstructionCache(GetCurrentProcess(), site, length);
    return true;
}
}

PatchStorage make_patch(void* site, const void* replacement, std::size_t length)
{
    PatchStorage patch;
    if (!site || !replacement || length == 0 || length > PatchStorage::kCapacity)
        return patch;

    patch.target = static_cast<uint8_t*>(site);
    patch.length = length;
    std::memcpy(patch.backup, patch.target, length);
    std::memcpy(patch.replacement, replacement, length);
    return patch;
}

void write_patch(PatchStorage& patch, bool enabled)
{
    if (!patch.ready() || patch.installed == enabled)
        return;

    const void* source = enabled ? patch.replacement : patch.backup;
    if (raw_write(patch.target, source, patch.length))
        patch.installed = enabled;
}
}
