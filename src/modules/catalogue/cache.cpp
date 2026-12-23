// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstddef>
#include "core/logFiles.hpp"
#include "modules/catalogue/mapList.hpp"
#include "engine/dowde/catalogueBindings.hpp"
#include "engine/dowde/selectedModule.hpp"
#include "modules/catalogue/fileWatch.hpp"
#include "modules/search/widget.hpp"

namespace kivren::catalogue {

namespace {

// These are PE build identifiers and image-relative addresses for one verified
// DoW DE build, not configurable settings. Arm checks the image before using them.
constexpr DWORD kTimestamp = 0x6b112a2b;
constexpr DWORD kImageSize = 0x18ed000;
constexpr uintptr_t kStartupCall = 0xcb9a21;
constexpr uintptr_t kStartupOriginal = 0xbdcf60;
constexpr uintptr_t kWorldManagerGetter = 0x1161520;
constexpr uintptr_t kEngineDeallocate = 0x122ac38;
constexpr uintptr_t kCatalogueCall = 0xcb4b7d;
constexpr uintptr_t kRefreshMapList = 0xcb4b20;
constexpr uintptr_t kOpenMapListCall = 0xc547ff;
constexpr uintptr_t kReopenMapListCall = 0xc54e35;
constexpr uintptr_t kCatalogue = 0x115d780;
constexpr uintptr_t kRecordCopy = 0x1159820;
constexpr uintptr_t kRecordDestructor = 0x1159c20;
constexpr uintptr_t kVectorGrowAndAppend = 0x115a640;
constexpr char kEnumeratorTag[] = "Data:Scenarios/MP/";
using CatalogueFn = void (*)(void*, EngineVector*);
using CopyFn = void (*)(void*, const void*);
using DestroyFn = void (*)(void*);
using GrowFn = void (*)(EngineVector*, void*, const void*);
using InterfaceFn = void* (*)();

BYTE* image;
HMODULE self;
engine::dowde::CatalogueCallPatch cataloguePatch;
engine::dowde::CatalogueCallPatch startupPatch;
engine::dowde::CatalogueCallPatch searchPatch;
engine::dowde::CatalogueCallPatch reopenPatch;
const void* activeModule;
CatalogueFn makeCatalogue;
CopyFn copyRecord;
DestroyFn destroyRecord;
GrowFn growAndAppend;
LONG armed;
DWORD uiThread;
bool withinCall;
bool prewarmRequested;
bool startupSeen;
bool firstClickSeen;
bool offlineRefresh;
bool cacheAllowed;
bool remounted;
void* cachedManager;
void* cachedVector;
BYTE* savedRecords;
size_t savedCount;
HANDLE logFile = INVALID_HANDLE_VALUE;
LARGE_INTEGER frequency{};

} // namespace

// Validate the observed begin/end/capacity layout before counting records.
// Malformed or oversized state must stay on the stock path.
bool Count(const EngineVector& v, size_t& count) {
    if (!v.begin) {
        count = 0;
        return !v.end && !v.capacity;
    }

    if (v.end < v.begin || v.capacity < v.end || (v.end - v.begin) % kRecordBytes ||
        (v.capacity - v.begin) % kRecordBytes)
        return false;

    count = (v.end - v.begin) / kRecordBytes;
    return count <= kMaxRecords;
}

void Log(const char* event, size_t count, unsigned long long us) {
    if (std::strstr(event, "failed") || std::strstr(event, "uncertain") ||
        std::strstr(event, "unavailable") || !std::strcmp(event, "unknown_build") ||
        std::strstr(event, "not_connected")) {
        core::LogError("Catalogue", event);
    }

    if (!std::strcmp(event, "first_hit") || !std::strcmp(event, "first_native") ||
        !std::strcmp(event, "prewarm_ready")) {
        char summary[160]{};
        std::snprintf(summary, sizeof(summary), "%s: %zu maps, %llu us", event, count, us);
        core::LogPerformance("Catalogue", summary);
    }

    if (logFile == INVALID_HANDLE_VALUE)
        return;

    char line[128];
    const int n = std::snprintf(line, sizeof(line), "%s,%zu,%llu\r\n", event, count, us);
    DWORD written;

    if (n > 0 && n < static_cast<int>(sizeof(line)))
        WriteFile(logFile, line, n, &written, nullptr);
}

namespace {

// Release record contents with the game destructor; the cache backing block is retained.
void ClearCache() {
    for (size_t i = 0; i < savedCount; ++i)
        destroyRecord(savedRecords + i * kRecordBytes);
    savedCount = 0;
    cachedManager = nullptr;
    cachedVector = nullptr;
}

// Never share a snapshot across module changes, even if a widget is reused.
bool RefreshActiveModule() {
    const auto* selected = engine::dowde::SelectedModule(image, self);

    if (selected != activeModule) {
        ClearCache();
        activeModule = selected;
        firstClickSeen = false;
        Log(selected ? "active_module_selected" : "active_module_left");
    }

    return selected != nullptr;
}

void OpenLog() {
    logFile = core::OpenDiagnosticLog(L"Kivren-catalogue.csv");
}

// The same list widget is shared. Only the exact offline main-menu call chain
// is eligible; network, editor and other catalogue calls remain unmodified.
bool OfflineClickInStack() {
    void* frames[12]{};
    const auto n = CaptureStackBackTrace(0, 12, frames, nullptr);

    for (unsigned i = 0; i + 2 < n; ++i)
        if (frames[i] == image + 0xcb4b82 && frames[i + 1] == image + 0xc54804 &&
            frames[i + 2] == image + 0xc53324)
            return true;
    return false;
}

unsigned long long MicrosSince(LARGE_INTEGER before) {
    LARGE_INTEGER after{};
    QueryPerformanceCounter(&after);

    return static_cast<unsigned long long>(after.QuadPart - before.QuadPart) * 1000000ULL /
           static_cast<unsigned long long>(frequency.QuadPart);
}

// Reuse records only for the offline UI path on the owner thread. Reconstruct
// a normal engine vector with its copy/grow routines rather than aliasing cached storage.
__declspec(noinline) void CachedCatalogue(void* manager, EngineVector* out) {
    if (GetCurrentThreadId() != uiThread || withinCall || !cacheAllowed ||
        (!offlineRefresh && !OfflineClickInStack()) || !RefreshActiveModule()) {
        makeCatalogue(manager, out);

        return;
    }

    withinCall = true;
    const bool first = !firstClickSeen;
    firstClickSeen = true;
    LARGE_INTEGER before{};
    QueryPerformanceCounter(&before);
    size_t count = 0;
    const bool validEmpty = out && Count(*out, count) && count == 0;
    bool changed = false;

    if (cacheAllowed && !PollChanges(changed)) {
        cacheAllowed = false;
        Log("watch_lost");
    }

    if (changed || !cacheAllowed ||
        (savedCount && (cachedManager != manager || (cachedVector && cachedVector != out)))) {
        if (changed)
            Log("invalidated");
        ClearCache();
    }

    if (cacheAllowed && validEmpty && savedCount) {
        for (size_t i = 0; i < savedCount; ++i) {
            const BYTE* from = savedRecords + i * kRecordBytes;

            if (out->end == out->capacity)
                growAndAppend(out, reinterpret_cast<void*>(out->end), from);
            else {
                copyRecord(reinterpret_cast<void*>(out->end), from);
                out->end += kRecordBytes;
            }
        }

        Log(first ? "first_hit" : "hit", savedCount, MicrosSince(before));
        cachedVector = out;
        withinCall = false;
        return;
    }

    makeCatalogue(manager, out);
    const auto elapsed = MicrosSince(before);
    count = 0;
    const bool built = out && Count(*out, count) && count != 0;
    Log(first ? "first_native" : "native", count, elapsed);

    if (cacheAllowed && validEmpty && built) {
        bool changedDuringBuild = false;

        if (!PollChanges(changedDuringBuild)) {
            cacheAllowed = false;
            Log("watch_lost");
        } else if (changedDuringBuild) {
            Log("invalidated_during_build");
        } else {
            for (size_t i = 0; i < count; ++i)
                copyRecord(savedRecords + i * kRecordBytes,
                           reinterpret_cast<const void*>(out->begin + i * kRecordBytes));
            savedCount = count;
            cachedManager = manager;
            cachedVector = out;
            Log("stored", savedCount);
        }
    }

    withinCall = false;
}

// Free the temporary catalogue the same way the engine's own temporary
// catalogue consumer does. No engine allocations are passed to our allocator.
bool DisposeTemporary(EngineVector& list) {
    if (!list.begin)
        return !list.end && !list.capacity;

    if (list.end < list.begin || list.capacity < list.end ||
        (list.end - list.begin) % kRecordBytes || (list.capacity - list.begin) % kRecordBytes)
        return false;

    uintptr_t block = list.begin;
    size_t bytes = list.capacity - list.begin;

    if (bytes >= 4096) {
        std::memcpy(&block, reinterpret_cast<const void*>(list.begin - sizeof(uintptr_t)),
                    sizeof(block));
        if (block >= list.begin || list.begin - block < 8 || list.begin - block > 39)
            return false;

        bytes += 39;
    }

    for (auto entry = list.begin; entry < list.end; entry += kRecordBytes)
        destroyRecord(reinterpret_cast<void*>(entry));
    using FreeFn = void (*)(void*, size_t);
    reinterpret_cast<FreeFn>(image + kEngineDeallocate)(reinterpret_cast<void*>(block), bytes);
    list = {};
    return true;
}

// The original startup callback publishes mod checksums after data mount.
// Run once, after it returns, before the front end selects its first screen.
__declspec(noinline) void FinalizeModuleAndPrewarm(void* context) {
    using FinalizeFn = void (*)(void*);
    // Do not carry records across a second mount. Clear the snapshot and
    // leave future catalogue calls on the stock path.
    const bool owner = GetCurrentThreadId() == uiThread;

    if (owner && cacheAllowed) {
        remounted |= startupSeen;
        ClearCache();
        activeModule = nullptr;
        firstClickSeen = false;
    }

    reinterpret_cast<FinalizeFn>(image + kStartupOriginal)(context);

    if (!owner || !cacheAllowed || !RefreshActiveModule())
        return;

    const bool firstMount = !startupSeen;
    startupSeen = true;

    if (!firstMount)
        return;

    // Mods that opt out still cache the catalogue on first open.
    if (!prewarmRequested) {
        Log("cache_ready_on_first_open");
        return;
    }

    Log("prewarm_begin");
    using GetManagerFn = void* (*)();
    void* manager = reinterpret_cast<GetManagerFn>(image + kWorldManagerGetter)();
    bool changed = false;

    if (!manager || !PollChanges(changed)) {
        Log("prewarm_not_ready");
        return;
    }

    EngineVector temp{};
    LARGE_INTEGER before{};
    QueryPerformanceCounter(&before);
    makeCatalogue(manager, &temp);
    const auto elapsed = MicrosSince(before);
    size_t count = 0;

    if (Count(temp, count) && count && PollChanges(changed) && !changed) {
        for (size_t i = 0; i < count; ++i)
            copyRecord(savedRecords + i * kRecordBytes,
                       reinterpret_cast<const void*>(temp.begin + i * kRecordBytes));
        savedCount = count;
        cachedManager = manager;
        cachedVector = nullptr;
    }

    const bool disposed = DisposeTemporary(temp);

    if (!disposed) {
        cacheAllowed = false;
        ClearCache();
        Log("prewarm_cleanup_uncertain");
    }

    Log(savedCount ? "prewarm_ready" : "prewarm_discarded", count, elapsed);
}

using RefreshFn = void (*)(void*, const void*);

__declspec(noinline) void OpenSearchList(void* state, const void* current) {
    // This call originates only in the verified offline skirmish screen.
    // The existing catalogue cache still owns cold/warm map enumeration.
    offlineRefresh = true;
    reinterpret_cast<RefreshFn>(image + kRefreshMapList)(state, current);
    offlineRefresh = false;

    if (GetCurrentThreadId() == uiThread && RefreshActiveModule())
        search::AttachSearch(state);
}

__declspec(noinline) void ReopenMapList(void* state, const void* current) {
    // Change Map rebuilds the same offline list. Only authorize this refresh
    // after a verified offline opening, with the same catalogue vector.
    const auto refresh = reinterpret_cast<RefreshFn>(image + kRefreshMapList);

    if (GetCurrentThreadId() != uiThread || offlineRefresh || !RefreshActiveModule() ||
        !firstClickSeen || cachedVector != static_cast<BYTE*>(state) + 0x1320) {
        refresh(state, current);

        return;
    }

    LARGE_INTEGER before{};
    QueryPerformanceCounter(&before);
    OpenSearchList(state, current);
    Log("change_map_refresh", 0, MicrosSince(before));
}

void Arm(bool prewarm) {
    constexpr BYTE copyEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10};

    if (InterlockedCompareExchange(&armed, 1, 0) != 0)
        return;

    prewarmRequested = prewarm;
    OpenLog();
    Log("session");

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(GetModuleHandleW(nullptr));

    if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 4096) {
        Log("unknown_build");
        return;
    }

    image = reinterpret_cast<BYTE*>(const_cast<IMAGE_DOS_HEADER*>(dos));
    const auto* pe = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);

    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        pe->FileHeader.TimeDateStamp != kTimestamp ||
        pe->OptionalHeader.SizeOfImage != kImageSize ||
        std::memcmp(image + 0x144b3d0, kEnumeratorTag, sizeof(kEnumeratorTag)) ||
        std::memcmp(image + kRecordCopy, copyEntry, sizeof(copyEntry))) {
        Log("unknown_build");

        return;
    }

    if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0)
        return;

    // Runtime owns the removable reference while these callbacks are installed.
    constexpr DWORD selfFlags = GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;

    if (!GetModuleHandleExW(selfFlags | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            reinterpret_cast<LPCWSTR>(&CachedCatalogue), &self)) {
        Log("module_handle_unavailable");

        return;
    }

    uiThread = GetCurrentThreadId();
    makeCatalogue = reinterpret_cast<CatalogueFn>(image + kCatalogue);
    copyRecord = reinterpret_cast<CopyFn>(image + kRecordCopy);
    destroyRecord = reinterpret_cast<DestroyFn>(image + kRecordDestructor);
    growAndAppend = reinterpret_cast<GrowFn>(image + kVectorGrowAndAppend);

    savedRecords = static_cast<BYTE*>(VirtualAlloc(nullptr, kMaxRecords * kRecordBytes,
                                                   MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    cacheAllowed = savedRecords && EnsureWatches();

    if (!cacheAllowed) {
        Log("cache_unavailable");

        if (!StopWatches())
            Log("watch_stop_failed");
    }

    if (!engine::dowde::ConnectCatalogueCall(image, kCatalogueCall, kCatalogue,
                                             reinterpret_cast<uintptr_t>(&CachedCatalogue),
                                             &Log, cataloguePatch)) {
        Log("call_not_connected");

        return;
    }

    if (cacheAllowed &&
        !engine::dowde::ConnectCatalogueCall(image, kStartupCall, kStartupOriginal,
                                             reinterpret_cast<uintptr_t>(&FinalizeModuleAndPrewarm),
                                             &Log, startupPatch)) {
        if (!prewarmRequested)
            cacheAllowed = false;
        Log("startup_call_not_connected");
    }

    // The verified offline refresh is shared by the cache and optional search.
    // Search binds only when the mounted mod's screen provides its opt-in edit widget.
    // Whether the catalogue prewarms at launch is a separate choice.
    bool searchArmed = search::ResolveSearchUi(image, uiThread);

    if ((cacheAllowed || searchArmed) &&
        !engine::dowde::ConnectCatalogueCall(image, kOpenMapListCall, kRefreshMapList,
                                             reinterpret_cast<uintptr_t>(&OpenSearchList),
                                             &Log, searchPatch)) {
        searchArmed = false;
        Log("search_call_not_connected");
    }

    if ((cacheAllowed || searchArmed) &&
        !engine::dowde::ConnectCatalogueCall(image, kReopenMapListCall, kRefreshMapList,
                                             reinterpret_cast<uintptr_t>(&ReopenMapList),
                                             &Log, reopenPatch))
        Log("change_map_call_not_connected");

    search::SetSearchArmed(searchArmed);
    Log(searchArmed ? "armed_search" : "search_ui_unavailable");
    Log(cacheAllowed ? "armed_cache" : "armed_baseline");
}

} // namespace

bool StopMapCatalogue() {
    if (!armed)
        return true;

    if ((uiThread && GetCurrentThreadId() != uiThread) || withinCall || offlineRefresh ||
        search::HasSearchBindings()) {
        Log("catalogue_stop_unsafe");

        return false;
    }

    engine::dowde::CatalogueCallPatch* patches[] = {&reopenPatch, &searchPatch, &startupPatch, &cataloguePatch};

    for (const auto* patch : patches) {
        if (patch->call && !engine::dowde::OwnsCatalogueCall(*patch)) {
            Log("catalogue_stop_ownership_lost");
            return false;
        }
    }

    // Shut the feature off before touching its entry points. If restoring a
    // site fails, the caller must keep the DLL loaded; remaining calls go stock.
    cacheAllowed = false;
    search::SetSearchArmed(false);

    for (auto* patch : patches) {
        if (!engine::dowde::DisconnectCatalogueCall(*patch, &Log))
            return false;
    }

    if (!StopWatches()) {
        Log("watch_stop_failed");
        return false;
    }

    ClearCache();

    if (savedRecords && !VirtualFree(savedRecords, 0, MEM_RELEASE))
        return false;

    savedRecords = nullptr;
    activeModule = nullptr;
    firstClickSeen = false;
    startupSeen = false;
    remounted = false;
    self = nullptr;
    uiThread = 0;
    Log("catalogue_stopped");

    if (logFile != INVALID_HANDLE_VALUE) {
        CloseHandle(logFile);
        logFile = INVALID_HANDLE_VALUE;
    }

    InterlockedExchange(&armed, 0);

    return true;
}

bool HasStableTestMount() {
    return GetCurrentThreadId() == uiThread && !prewarmRequested && startupSeen && !remounted;
}

void CopyRecord(void* dest, const void* src) {
    copyRecord(dest, src);
}

void DestroyRecord(void* record) {
    destroyRecord(record);
}

} // namespace kivren::catalogue

void InstallMapSearchAndCache(bool prewarm) {
    kivren::catalogue::Arm(prewarm);
}
