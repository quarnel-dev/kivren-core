#pragma once

namespace kivren::activation {

inline constexpr unsigned pathCapacity = 1024;
inline constexpr unsigned maxDataRoots = 8;

struct DataRoots {
    wchar_t paths[maxDataRoots][pathCapacity]{};
    unsigned count{};
};

// Reads only the active module's settings, not dependencies or launch arguments.
DataRoots ReadDataRoots(const char* moduleName);

} // namespace kivren::activation
