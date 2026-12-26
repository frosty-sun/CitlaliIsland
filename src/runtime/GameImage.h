#pragma once

namespace citlali::rt
{
// View of the main game executable module in the current process.
class GameImage
{
public:
    static GameImage locate();

    bool ready() const noexcept { return module_; }
    bool global_build() const noexcept { return global_build_; }

    uintptr_t base() const noexcept { return base_; }
    std::size_t span() const noexcept { return span_; }

    void* at(DWORD rva) const noexcept;
    DWORD rva_of(const void* address) const noexcept;

private:
    HMODULE module_ = nullptr;
    uintptr_t base_ = 0;
    std::size_t span_ = 0;
    bool global_build_ = false;
};
}
