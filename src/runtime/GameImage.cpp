#include "plugin.h"

namespace citlali::rt
{
GameImage GameImage::locate()
{
    GameImage image;

    HMODULE module = GetModuleHandleW(L"YuanShen.exe");
    if (!module)
        module = GetModuleHandleW(L"GenshinImpact.exe");
    if (!module)
        return image;

    image.module_ = module;

    wchar_t file_name[MAX_PATH]{};
    const DWORD count = GetModuleFileNameW(module, file_name, MAX_PATH);
    image.global_build_ = std::wcsstr(file_name, L"GenshinImpact.exe") != nullptr;

    MODULEINFO details{};
    if (GetModuleInformation(GetCurrentProcess(), module, &details, sizeof(details)))
    {
        image.base_ = reinterpret_cast<uintptr_t>(details.lpBaseOfDll);
        image.span_ = details.SizeOfImage;
    }

    (void)count;
    return image;
}

void* GameImage::at(DWORD rva) const noexcept
{
    if (!ready() || rva == 0)
        return nullptr;
    if (span_ != 0 && rva >= span_)
        return nullptr;
    return reinterpret_cast<void*>(base_ + rva);
}

DWORD GameImage::rva_of(const void* address) const noexcept
{
    if (!ready() || !address)
        return 0;
    return static_cast<DWORD>(reinterpret_cast<uintptr_t>(address) - base_);
}
}
