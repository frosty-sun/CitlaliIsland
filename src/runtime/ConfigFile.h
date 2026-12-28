#pragma once

namespace citlali::contract
{
struct SharedConfig;
}

namespace citlali::rt
{
// Loads the flat "values" object written by the launcher into the runtime
// config. Unknown keys are ignored so newer launchers can add settings without
// breaking older plugins; missing keys keep their current values.
bool load_plugin_config(const wchar_t* path, contract::SharedConfig& config, std::string& error);
}
