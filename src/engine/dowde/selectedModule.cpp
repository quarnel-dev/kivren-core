// SPDX-License-Identifier: MPL-2.0

#include "engine/dowde/selectedModule.hpp"

#include <cstddef>
#include <cstring>

namespace kivren::engine::dowde {

namespace {

// These reads mirror the module lookup and DLL filename used by the stock
// checksum publisher. The caller has already checked the executable build.
constexpr size_t kModuleManager = 0x17d5c18;
constexpr size_t kDllFilename = 0x240;

template <class T>
bool Read(const void* address, T& result) {
    SIZE_T size = 0;
    return address && ReadProcessMemory(GetCurrentProcess(), address, &result, sizeof(result),
                                       &size) && size == sizeof(result);
}

struct ModuleStack {
    const BYTE* begin;
    const BYTE* end;
    const BYTE* top;
};

} // namespace

const void* SelectedModule(BYTE* image, HMODULE self) {
    const BYTE* manager = nullptr;
    const BYTE* state = nullptr;
    ModuleStack stack{};

    if (!self || !Read(image + kModuleManager, manager) || !Read(manager, state) || !state ||
        !Read(state + 0x20, stack) || stack.begin == stack.top || !stack.top)
        return nullptr;

    // Do not dereference an engine pointer or accept an unterminated filename.
    char filename[MAX_PATH]{};

    if (!Read(stack.top + kDllFilename, filename) ||
        !std::memchr(filename, '\0', sizeof(filename)) || !filename[0])
        return nullptr;

    HMODULE loaded = nullptr;

    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, filename, &loaded) ||
        loaded != self)
        return nullptr;

    return stack.top;
}

bool ReadModuleName(const void* module, char (&name)[moduleNameCapacity]) {
    // In the verified module layout the internal name starts at byte zero.
    if (!Read(module, name) || !std::memchr(name, '\0', sizeof(name))) {
        name[0] = '\0';
        return false;
    }

    return name[0] != '\0';
}

} // namespace kivren::engine::dowde
