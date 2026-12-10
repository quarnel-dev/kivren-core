#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "core/config.hpp"
#include "core/runtime.hpp"

// Return the stock DXP3Mod interface unchanged. Version probes are still
// forwarded directly; a catalogue stays inactive until its module is mounted.
extern "C" void* KivrenGetDllInterface() {
    const auto stock = GetModuleHandleW(L"DXP3Mod.dll");

    const auto get =
        stock ? reinterpret_cast<void* (*)()>(GetProcAddress(stock, "GetDllInterface")) : nullptr;

    auto* result = get ? get() : nullptr;

    if (result)
        kivren::core::InstallFeatures(kivren::core::ReadLaunchProfile());

    return result;
}
