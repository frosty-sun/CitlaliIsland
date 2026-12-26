#pragma once

namespace citlali::rt
{
struct PatchStorage
{
    static constexpr std::size_t kCapacity = 8;

    uint8_t* target = nullptr;
    std::size_t length = 0;
    uint8_t backup[kCapacity]{};
    uint8_t replacement[kCapacity]{};
    bool installed = false;

    bool ready() const noexcept { return target && length != 0; }
};

PatchStorage make_patch(void* site, const void* replacement, std::size_t length);
void write_patch(PatchStorage& patch, bool enabled);
}
