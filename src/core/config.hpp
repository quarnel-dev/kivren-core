#pragma once

namespace kivren::core {

enum class LaunchProfile {
    none,
    rewired,
    otherMod,
};

LaunchProfile ReadLaunchProfile();
bool ConfigureRewired();
}
