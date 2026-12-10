#include "core/runtime.hpp"

void InstallMapSearchAndCache();
void InstallPainterPreview();
void InstallPainterSceneCache();

namespace kivren::core {

void InstallFeatures() {
    InstallMapSearchAndCache();
    InstallPainterPreview();
    InstallPainterSceneCache();
}
} // namespace kivren::core
