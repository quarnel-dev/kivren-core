#include "core/runtime.hpp"
#include "core/config.hpp"

void InstallMapSearchAndCache(bool rewired);
void InstallPainterPreview();
void InstallPainterSceneCache(bool nativeAssetsTest);

namespace kivren::core {

void InstallFeatures(LaunchProfile profile) {
    // Mods may load the DLL without changing the process command line.
    // The catalogue checks the active mount; launch flags only select optional UI.
    const bool rewired = profile == LaunchProfile::rewired;
    InstallMapSearchAndCache(rewired);

    if (rewired && ConfigureRewired()) {
        InstallPainterPreview();
        InstallPainterSceneCache(false);
    } else if (profile == LaunchProfile::catalogueTest) {
        InstallPainterSceneCache(true);
    }
}
} // namespace kivren::core
