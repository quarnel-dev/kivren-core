#include <windows.h>
#include <shellapi.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <new>
#include <initializer_list>
#include "modules/appearance/internal.hpp"

namespace kivren::appearance {

constexpr std::uintptr_t kSchemeVtable = 0x144A6C0;
template <class T> bool Read(std::uintptr_t address, T& result) {
    SIZE_T read{};
    return address &&
           ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), &result,
                             sizeof result, &read) &&
           read == sizeof result;
}

struct GameString {
    union {
        char data[16];
        std::uintptr_t heap;
    };
    std::uint64_t size, capacity;
};
static_assert(sizeof(GameString) == 32);

template <class Char, std::size_t N> bool ReadString(std::uintptr_t address, Char (&out)[N]) {
    GameString str{};
    if (!Read(address, str) || str.size >= N || str.size > str.capacity)
        return false;

    const auto bytes = (str.size + 1) * sizeof(Char);
    if (str.capacity < 16 / sizeof(Char)) {
        std::memcpy(out, str.data, bytes);
    } else {
        SIZE_T read{};
        if (!str.heap ||
            !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(str.heap), out, bytes,
                               &read) ||
            read != bytes)
            return false;
    }

    return out[str.size] == 0;
}

bool IsScheme(std::uintptr_t choice) {
    std::uintptr_t vtable{};
    return Read(choice, vtable) &&
           vtable == reinterpret_cast<std::uintptr_t>(verifiedImage + kSchemeVtable);
}

bool ReadAppearance(std::uintptr_t choice, AppearanceKey& key) {
    // TeamColour::UserChoice is constructed by this exact verified build.
    return IsScheme(choice) && ReadString(choice + 0x10, key.race) &&
           ReadString(choice + 0x30, key.badge) && ReadString(choice + 0x50, key.banner) &&
           ReadString(choice + 0x78, key.scheme) && Read(choice + 0x98, key.colors);
}

bool ReadSceneState(void* scene, SceneIdentity& s) {
    s.scene = reinterpret_cast<std::uintptr_t>(scene);
    std::uintptr_t begin{}, end{};
    if (!scene || !Read(s.scene + 0x88, begin) || !Read(s.scene + 0x90, end) ||
        !Read(s.scene + 0xA0, s.index) || s.index < 0 || !begin || end < begin ||
        static_cast<ULONG>(s.index) >= (end - begin) / 0x48 ||
        !Read(begin + 0x48ull * s.index + 0x40, s.actor) || !Read(s.actor, s.resource) ||
        !s.resource || !Read(s.resource + 0x18, s.model) || !s.model ||
        !Read(s.scene + 0xA8, s.choice) || !s.choice || !Read(s.scene + 0xB0, s.banner))
        return false;

    s.revision = InterlockedCompareExchange(&modelRevision, 0, 0);
    return true;
}

bool ReadSceneWindow(SceneIdentity& s) {
    s.window = GetForegroundWindow();
    DWORD pid{};
    RECT r{};
    if (!s.window || !GetWindowThreadProcessId(s.window, &pid) || pid != GetCurrentProcessId() ||
        IsIconic(s.window) || !GetClientRect(s.window, &r))
        return false;

    s.width = r.right - r.left;
    s.height = r.bottom - r.top;
    return s.width > 0 && s.height > 0;
}

bool ReadScene(void* scene, SceneIdentity& s) {
    return ReadSceneState(scene, s) && ReadSceneWindow(s);
}

bool IsExecutableInGame(std::uintptr_t address) {
    MEMORY_BASIC_INFORMATION region{};
    return VirtualQuery(reinterpret_cast<void*>(address), &region, sizeof region) ==
               sizeof region &&
           region.AllocationBase == verifiedImage &&
           (region.Protect == PAGE_EXECUTE_READ || region.Protect == PAGE_EXECUTE);
}

bool FindDeleter(std::uintptr_t object, DeleteSchemeFn& deleter) {
    if (!object) {
        deleter = nullptr;
        return true;
    }
    std::uintptr_t vtable{}, target{};
    if (!Read(object, vtable) || !Read(vtable, target) || !IsExecutableInGame(target))
        return false;

    deleter = reinterpret_cast<DeleteSchemeFn>(target);
    return true;
}

bool SameActor(const SceneIdentity& a, const SceneIdentity& b) {
    return a.scene == b.scene && a.index == b.index && a.actor == b.actor &&
           a.resource == b.resource && a.model == b.model && a.window == b.window &&
           a.width == b.width && a.height == b.height;
}

bool ActorStillInScene(const SceneIdentity& old, const SceneIdentity& now) {
    if (old.scene != now.scene || old.window != now.window || old.width != now.width ||
        old.height != now.height || old.index < 0 || old.actor == now.actor)
        return false;

    std::uintptr_t first{}, end{}, actor{}, resource{}, model{};
    return Read(now.scene + 0x88, first) && Read(now.scene + 0x90, end) && first && end >= first &&
           static_cast<ULONG>(old.index) < (end - first) / 0x48 &&
           Read(first + 0x48ull * old.index + 0x40, actor) && actor == old.actor &&
           Read(actor, resource) && resource == old.resource && Read(resource + 0x18, model) &&
           model == old.model;
}

bool FetchRequestedKey(const SceneIdentity& current, const wchar_t* name, AppearanceKey& key) {
    if (!name || !*name)
        return false;

    auto* manager = schemeManager();
    const auto candidate =
        reinterpret_cast<std::uintptr_t>(manager ? loadScheme(manager, name) : nullptr);
    DeleteSchemeFn deleter{};
    if (!candidate || candidate == current.choice || !IsScheme(candidate) ||
        !FindDeleter(candidate, deleter))
        return false;

    const auto ok = ReadAppearance(candidate, key) && key.race[0] && key.scheme[0];
    deleter(reinterpret_cast<void*>(candidate), 1);
    return ok;
}

std::uintptr_t* WritablePair(const SceneIdentity& current) {
    auto* objects = reinterpret_cast<std::uintptr_t*>(current.scene + 0xA8);
    MEMORY_BASIC_INFORMATION region{};
    if (VirtualQuery(objects, &region, sizeof region) != sizeof region ||
        region.State != MEM_COMMIT || region.Protect != PAGE_READWRITE ||
        reinterpret_cast<std::uintptr_t>(objects + 2) >
            reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize ||
        objects[0] != current.choice || objects[1] != current.banner)
        return nullptr;

    return objects;
}
} // namespace kivren::appearance
