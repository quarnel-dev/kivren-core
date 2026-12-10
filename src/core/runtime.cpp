#include "core/runtime.hpp"
#include "core/config.hpp"

void InstallMapSearchAndCache(bool rewired);
void InstallPainterPreview();
void InstallPainterSceneCache();

namespace kivren::core {

void InstallFeatures(LaunchProfile profile) {
    if (profile == LaunchProfile::none)
        return;

    const bool rewired = profile == LaunchProfile::rewired;
    InstallMapSearchAndCache(rewired);

    if (rewired && ConfigureRewired()) {
        InstallPainterPreview();
        InstallPainterSceneCache();
    }
}
} // namespace kivren::core
