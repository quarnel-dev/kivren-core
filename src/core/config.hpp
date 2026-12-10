#pragma once

namespace kivren::core {

enum class LaunchProfile {
    none,
    rewired,
    otherMod,
    catalogueTest,
};

LaunchProfile ReadLaunchProfile();
bool ConfigureRewired();
}
