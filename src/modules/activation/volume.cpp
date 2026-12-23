// SPDX-License-Identifier: MPL-2.0

#define NOMINMAX
#include <windows.h>
#include "engine/dowde/filesystemBindings.hpp"
#include "modules/activation/menuReadiness.hpp"
#include "modules/activation/volume.hpp"
#include <atomic>
#include "modules/match/demandLoader.hpp"
#include <cstring>
#include <stdexcept>

using namespace std;
namespace fs = std::filesystem;

namespace {

using namespace kivren::vfs;
using kivren::activation::MenuReadiness;
namespace fsBindings = kivren::engine::dowde::filesystem;

using UInt64 = unsigned long long;
using OpaquePtr = void*;
#define ensure(x)                                                                                  \
    do {                                                                                           \
        if (!(x))                                                                                  \
            throw runtime_error(#x);                                                               \
    } while (0)
template <class T> T resolveFilesystemExport(const char* name) {
    auto p = GetProcAddress(GetModuleHandleW(fsBindings::moduleName), name);
    ensure(p);

    return reinterpret_cast<T>(p);
}

template <class R, class... A> R callSlot(OpaquePtr p, int index, A... args) {
    auto fn = (*reinterpret_cast<OpaquePtr**>(p))[index];
    return reinterpret_cast<R (*)(OpaquePtr, A...)>(fn)(p, args...);
}

atomic<UInt64> typeQueries{}, fast{}, delegated{}, lists{}, liveVolumes{};

Options makeVolumeOptions(const wchar_t* path, const wchar_t* game, MenuReadiness& menu,
                          bool cached) {
    Options opt;
    opt.root = path;
    opt.subtree = "attrib";

    if (cached) {
        opt.extension = ".rgd";
    }

    opt.legacyRootKey = true;
    opt.cacheDir = fs::path(game) / L".kivren/Cache/Mods/v2";

    wchar_t local[32768];
    auto n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768);

    if (n && n < 32768) {
        opt.fallbackDir = fs::path(local) / "Kivren/Cache/Mods/v2";
    }

    opt.allowSave = &MenuReadiness::ready;
    opt.context = &menu;
    return opt;
}

bool isAuthoritative(Status s) {
    return s == Status::ok || s == Status::missing;
}

struct ActivationVolume;
ActivationVolume* activeVolume = nullptr;

struct ActivationVolume {
    OpaquePtr disk;
    MenuReadiness menu;
    std::unique_ptr<Volume> volume;

    Stats activationStats() const {
        return volume ? volume->stats() : Stats{};
    }

    kivren::match::Loader match;
    atomic<UInt64> misses{};

    OpaquePtr (*constructRamStream)(OpaquePtr) =
        resolveFilesystemExport<OpaquePtr (*)(OpaquePtr)>(fsBindings::constructRamStream);
    bool (*attachRamStream)(OpaquePtr, OpaquePtr, UInt64, bool, int) =
        resolveFilesystemExport<bool (*)(OpaquePtr, OpaquePtr, UInt64, bool, int)>(
            fsBindings::attachRamStream);
    void (*destroyRamStream)(OpaquePtr) =
        resolveFilesystemExport<void (*)(OpaquePtr)>(fsBindings::destroyRamStream);
    OpaquePtr (*openWithExtensionList)(OpaquePtr, const char*, int, const char**, UInt64, UInt64*) =
        resolveFilesystemExport<OpaquePtr (*)(OpaquePtr, const char*, int, const char**, UInt64,
                                              UInt64*)>(fsBindings::openWithExtensionList);

    ActivationVolume(OpaquePtr diskSource, const wchar_t* path, const wchar_t* game, bool cached,
                     const wchar_t* descriptor)
        : disk(diskSource), menu(cached), match(path, game, descriptor) {
        if (fs::is_directory(fs::path(path) / "attrib")) {
            volume = std::make_unique<Volume>(makeVolumeOptions(path, game, menu, cached));
        }

        activeVolume = this;
        ++liveVolumes;
    }

    virtual ~ActivationVolume() {
        activeVolume = nullptr;
        callSlot<OpaquePtr>(disk, fsBindings::sourceSlot::destroy, 1u);
        --liveVolumes;
    }

    virtual bool from(wchar_t* out, const char* path, int mode) {
        return callSlot<bool>(disk, fsBindings::sourceSlot::fromPhysicalPath, out, path, mode);
    }

    virtual bool to(char* out, const char* path) {
        return callSlot<bool>(disk, fsBindings::sourceSlot::toPhysicalPath, out, path);
    }

    OpaquePtr makeRamStream(Blob& payload) {
        auto* storage = malloc(fsBindings::ramStreamSize);

        if (!storage) {
            return nullptr;
        }

        auto* stream = constructRamStream(storage);

        if (attachRamStream(stream, payload.data.get(), payload.size, true, 1)) {
            payload.data.release();
            return stream;
        }

        destroyRamStream(stream);
        free(storage);

        return nullptr;
    }

    virtual OpaquePtr open(const char* path, int mode) {
        if (mode == 1 && path) {
            auto ext = strrchr(path, '.');

            if (!ext || _stricmp(ext, ".rgd")) {
                match.tick();

                if (match.running()) {
                    Blob payload;
                    auto result = match.read(path, ext, payload);

                    if (result == Status::missing) {
                        return nullptr;
                    }

                    if (result == Status::ok) {
                        if (auto* stream = makeRamStream(payload)) {
                            return stream;
                        }
                    }
                }
            }

            if (volume && ext && !_stricmp(ext, ".rgd")) {
                Blob bytes;
                auto status = volume->read(path, bytes);

                if (status == Status::missing) {
                    return nullptr;
                }

                if (status == Status::ok && bytes.size) {
                    match.observe(path, bytes);

                    if (auto* stream = makeRamStream(bytes)) {
                        return stream;
                    }
                }

                if (status != Status::outside) {
                    ++misses;
                }
            }
        }

        return callSlot<OpaquePtr>(disk, fsBindings::sourceSlot::open, path, mode);
    }

    virtual OpaquePtr openByExtensions(const char* path, int mode, const char** ex, UInt64 n,
                                       UInt64& index) {
        return openWithExtensionList(this, path, mode, ex, n, &index);
    }

    virtual bool del(const char* path) {
        return callSlot<bool>(disk, fsBindings::sourceSlot::remove, path);
    }

    virtual bool access(const char* path, int mode) {
        Metadata info;

        if (mode == 1 && volume && isAuthoritative(volume->stat(path, info))) {
            return info.kind != Kind::missing;
        }

        return callSlot<bool>(disk, fsBindings::sourceSlot::access, path, mode);
    }

    virtual int type(const char* path) {
        ++typeQueries;
        Metadata info;

        if (volume && isAuthoritative(volume->stat(path, info))) {
            ++fast;
            return int(info.kind);
        }

        return callSlot<int>(disk, fsBindings::sourceSlot::type, path);
    }

    virtual UInt64 time(const char* path) {
        Metadata info;

        if (volume && isAuthoritative(volume->stat(path, info))) {
            return info.modified;
        }

        return callSlot<UInt64>(disk, fsBindings::sourceSlot::modifiedTime, path);
    }

    bool collectMatchingNames(const char* path, vector<string>& names, bool& filtered,
                              string& ext) noexcept try {
        if (!path) {
            return false;
        }

        string key(path);
        auto sep = key.find_last_of("\\/");

        if (sep == string::npos) {
            return false;
        }

        auto mask = key.substr(sep + 1);
        filtered = mask != "*" && mask != "*.*";

        if (filtered && _stricmp(mask.c_str(), "*.rgd") && _stricmp(mask.c_str(), "*.lua")) {
            return false;
        }

        if (filtered) {
            ext = mask.substr(1);
        }

        return volume && isAuthoritative(volume->list(key.substr(0, sep).c_str(), names));
    } catch (...) {
        return false;
    }

    virtual void list(const char* path, OpaquePtr callback) {
        ++lists;
        vector<string> names;
        bool filtered = false;
        string ext;

        if (!callback || !collectMatchingNames(path, names, filtered, ext)) {
            ++delegated;
            callSlot<void>(disk, fsBindings::sourceSlot::list, path, callback);
            return;
        }

        for (const auto& leaf : names) {
            if (filtered &&
                (leaf.size() < 4 || _stricmp(leaf.c_str() + leaf.size() - 4, ext.c_str()))) {
                continue;
            }

            callSlot<void>(callback, fsBindings::listCallbackAddSlot, leaf.c_str());
        }
    }

    virtual bool modified(OpaquePtr p) {
        return callSlot<bool>(disk, fsBindings::sourceSlot::isModified, p);
    }
};

} // namespace

namespace kivren::activation {

VolumeStats ReadVolumeStats() noexcept {
    VolumeStats out;
    out.lists = lists;
    out.typeQueries = typeQueries;
    out.fastQueries = fast;
    out.delegatedLists = delegated;
    out.liveVolumes = liveVolumes;

    if (activeVolume) {
        out.cache = activeVolume->activationStats();
        out.diskFallbacks = activeVolume->misses;
    }

    return out;
}

} // namespace kivren::activation

extern "C" OpaquePtr WrapVolume(OpaquePtr disk, const wchar_t* path, const wchar_t* game,
                                bool cached) noexcept {
    return WrapModuleVolume(disk, path, game, cached, nullptr);
}

OpaquePtr WrapModuleVolume(OpaquePtr disk, const wchar_t* path, const wchar_t* game, bool cached,
                           const wchar_t* descriptor) noexcept try {
    if (!disk || !path || !*path || !game || !*game || liveVolumes) {
        return nullptr;
    }

    typeQueries = fast = delegated = lists = 0;
    return new ActivationVolume(disk, path, game, cached, descriptor);
} catch (...) {
    return nullptr;
}

extern "C" void ListStats(UInt64* out) {
    out[0] = lists;
    out[1] = typeQueries;
    out[2] = fast;
    out[3] = delegated;
    out[4] = liveVolumes;
}

extern "C" int PackStats(UInt64* p) {
    if (!activeVolume) {
        return 0;
    }

    auto s = activeVolume->activationStats();
    p[0] = s.published;
    p[1] = s.hits;
    p[2] = s.late;
    return s.stage;
}

extern "C" bool PackTimes(UInt64* t) {
    if (!activeVolume) {
        return false;
    }

    auto s = activeVolume->activationStats();
    t[0] = s.firstMs;
    t[1] = s.scanMs;
    t[2] = s.readyMs;
    t[3] = activeVolume->misses;
    t[4] = s.learned;
    t[5] = s.waitMs;
    return true;
}

extern "C" bool CacheIO(UInt64* out) {
    if (!activeVolume) {
        return false;
    }

    auto s = activeVolume->activationStats();
    out[0] = s.sourceReads;
    out[1] = s.packReads;
    return true;
}

extern "C" OpaquePtr WrapCacheHD(OpaquePtr diskSource, const wchar_t* path,
                                 const wchar_t* game) noexcept {
    return WrapVolume(diskSource, path, game, true);
}
