#pragma once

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

// Resolves launcher-visible game function RVAs from signatures and computes
// the derived offsets the launcher never supplies.
void resolve_offsets(
    const rt::GameImage& image,
    contract::SharedConfig& config,
    GameBridge& bridge,
    const rt::RuntimeLog& log);
}
