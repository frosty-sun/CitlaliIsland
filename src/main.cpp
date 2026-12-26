#include "plugin.h"

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(module);
        CreateThread(nullptr, 0, &citlali::app::PluginApp::worker_main, nullptr, 0, nullptr);
        return TRUE;
    }

    if (reason == DLL_PROCESS_DETACH)
        citlali::app::PluginApp::shutdown_module();

    return TRUE;
}
