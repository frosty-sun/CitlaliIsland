#pragma once

#include "client/OffsetResolver.h"
#include "contract/Offsets.h"
#include "contract/SharedConfig.h"

namespace citlali::rt
{
class GameImage;
}

namespace citlali::app
{
struct DiagnosticsInput
{
    const contract::SharedConfig& config;
    const contract::SharedHeader& header;
    const rt::GameImage& image;
    const client::OffsetReport& report;
    bool hooks_enabled = false;
    const char* error = nullptr;
};

// 将启动诊断写入插件配置文件同目录的 island-diagnostics.json，供工具箱诊断页读取。
bool write_diagnostics(const DiagnosticsInput& input);
}
