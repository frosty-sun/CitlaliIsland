#pragma once

#include "client/Signatures.h"
#include "contract/Offsets.h"

#include <array>
#include <string>
#include <vector>

namespace citlali::contract
{
struct SharedConfig;
}

namespace citlali::rt
{
class GameImage;
class RuntimeLog;
}

namespace citlali::client
{
class GameBridge;

struct SlotResolution
{
    DWORD rva = 0;
    bool resolved = false;
};

struct SignatureResolution
{
    bool used = false;
    bool matched = false;
    DWORD rva = 0;
};

// 启动时偏移解析的完整结果，由 Diagnostics 写入 island-diagnostics.json。
struct OffsetReport
{
    std::array<SlotResolution, contract::kSlotCount> slots{};
    std::array<SignatureResolution, static_cast<std::size_t>(sig::Id::Count)> signatures{};
    std::vector<std::string> warnings;

    void warn(std::string message);
    [[nodiscard]] std::size_t resolved_slot_count() const noexcept;
    [[nodiscard]] std::size_t used_signature_count() const noexcept;
    [[nodiscard]] std::size_t failed_signature_count() const noexcept;
};

// Resolves launcher-visible game function RVAs from signatures and computes
// the derived offsets the launcher never supplies.
// When `report` is non-null it receives per-slot results, which signatures were
// used/matched and any warnings produced while resolving.
void resolve_offsets(
    const rt::GameImage& image,
    contract::SharedConfig& config,
    GameBridge& bridge,
    const rt::RuntimeLog& log,
    OffsetReport* report = nullptr);
}
