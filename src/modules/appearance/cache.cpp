#include <windows.h>
#include <shellapi.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <new>
#include <initializer_list>
#include "modules/appearance/internal.hpp"
#include "modules/catalogue/mapList.hpp"

namespace kivren::appearance {

bool SameAppearance(const AppearanceKey& a, const AppearanceKey& b) {
    return std::strcmp(a.race, b.race) == 0 && std::strcmp(a.badge, b.badge) == 0 &&
           std::strcmp(a.banner, b.banner) == 0 && std::wcscmp(a.scheme, b.scheme) == 0 &&
           std::memcmp(a.colors, b.colors, sizeof a.colors) == 0;
}

struct CachedLook {
    SceneIdentity identity{};
    AppearanceKey key{};
    DeleteSchemeFn deleteChoice{}, deleteBanner{};
};

// 16 bounds retained inactive entries. The currently visible look is tracked
// separately and remains owned by the game scene.
constexpr unsigned kMaxLooks = 16;
// Outside Rewired the experiment retains at most one non-active appearance.
constexpr unsigned kNativeTestMaxLooks = 1;
struct InactiveLooks {
    CachedLook entries[kMaxLooks]{};
};
InactiveLooks* inactive{};
CachedLook active{};
// Borrowed snapshot only. The first visible MainMenu frame may adopt it as active.
CachedLook startupSeed{};
bool startupMenuDrawn{};

void ForgetSeed() {
    if (GetCurrentThreadId() != appearanceThread || !startupSeed.identity.choice)
        return;

    startupSeed = {};
    startupMenuDrawn = false;
}
bool frontEndEligible = true;
// Destroy only objects whose ownership was transferred into this cached entry,
// using their validated engine deleters. Borrowed objects have no deleters here.
void ReleaseLook(CachedLook& look) {
    const auto saved = look;
    look = {};
    if (saved.deleteChoice)
        saved.deleteChoice(reinterpret_cast<void*>(saved.identity.choice), 1);
    if (saved.deleteBanner)
        saved.deleteBanner(reinterpret_cast<void*>(saved.identity.banner), 1);
}

// Release inactive looks on the UI thread; drop the active snapshot without
// freeing the objects the scene still owns.
void ClearLooks(const char* reason) {
    if (GetCurrentThreadId() != appearanceThread)
        return;

    unsigned count{};
    auto* old = inactive;
    inactive = nullptr;
    const bool hadActive = active.identity.choice != 0;
    active = {}; // Borrowed from scene; the engine owns these objects.
    if (old) {
        for (auto& look : old->entries) {
            if (look.identity.choice) {
                ReleaseLook(look);
                ++count;
            }
        }
        old->~InactiveLooks();
        HeapFree(GetProcessHeap(), 0, old);
    }

    if (count || hadActive) {
        char label[144]{};
        std::snprintf(label, sizeof label, "%u inactive entries freed; %s", count, reason);
        Log("cache.cleared", nullptr, label);
    }
}

void InvalidateCommander(void* model) {
    if (GetCurrentThreadId() != appearanceThread)
        return;

    const auto actor = reinterpret_cast<std::uintptr_t>(model);
    if (startupSeed.identity.actor == actor)
        ForgetSeed();
    if (active.identity.actor == actor)
        active = {};
    if (inactive)
        for (auto& look : inactive->entries)
            if (look.identity.actor == actor)
                ReleaseLook(look);
}

void ObserveCacheScreen(const char* label) {
    if (GetCurrentThreadId() != appearanceThread || !label || !*label)
        return;

    const bool allowed =
        std::strcmp(label, "MainMenu") == 0 || std::strcmp(label, "UnitCustomization") == 0;
    if ((startupMenuDrawn && !Main(label)) || (allowed && !Main(label)))
        ForgetSeed();
    if (!allowed && frontEndEligible)
        ClearLooks(label);
    frontEndEligible = allowed;
}

CachedLook* SlotFor(const char* race, bool create) {
    if (!inactive && create) {
        void* mem = HeapAlloc(GetProcessHeap(), 0, sizeof(InactiveLooks));
        if (mem)
            inactive = new (mem) InactiveLooks{};
    }

    if (!inactive)
        return nullptr;

    CachedLook* free{};
    const auto limit = nativeRetainTest ? kNativeTestMaxLooks : kMaxLooks;
    for (unsigned index = 0; index < limit; ++index) {
        auto& entry = inactive->entries[index];
        if (entry.identity.choice && std::strcmp(entry.key.race, race) == 0)
            return &entry;

        if (!entry.identity.choice && !free)
            free = &entry;
    }

    return create ? free : nullptr;
}

bool ReadLook(SceneIdentity state, CachedLook& result) {
    CachedLook candidate{};
    candidate.identity = state;
    if (!ReadAppearance(state.choice, candidate.key) || !candidate.key.race[0] ||
        !candidate.key.scheme[0] || !FindDeleter(state.choice, candidate.deleteChoice) ||
        !FindDeleter(state.banner, candidate.deleteBanner))
        return false;

    result = candidate;
    return true;
}

void CaptureLook(void* scene) {
    active = {};
    if (!lifecycleVerified || !frontEndEligible || !watchingAssets)
        return;

    SceneIdentity now{};
    if (ReadScene(scene, now))
        ReadLook(now, active);
}

void CommitVisibleSeed(void* manager) {
    if (GetCurrentThreadId() != appearanceThread || !startupSeed.identity.choice ||
        !ShowingMain(manager))
        return;

    startupMenuDrawn = true;
    SceneIdentity now{};
    // Wait for the real game window, not the splash or an inactive window.
    if (!ReadSceneWindow(now))
        return;

    if (!AssetCheck() || !startupSeed.identity.choice)
        return;

    const auto seed = startupSeed;
    ForgetSeed();
    if (!ReadSceneState(reinterpret_cast<void*>(seed.identity.scene), now) ||
        now.index != seed.identity.index || now.actor != seed.identity.actor ||
        now.resource != seed.identity.resource || now.model != seed.identity.model ||
        now.choice != seed.identity.choice || now.banner != seed.identity.banner) {
        Log("cache.seed.discarded", nullptr, "scene changed before MainMenu");
        return;
    }

    CachedLook confirmed{};
    if (!ReadLook(now, confirmed) || !SameAppearance(seed.key, confirmed.key)) {
        Log("cache.seed.discarded", nullptr, "appearance changed before MainMenu");
        return;
    }

    ObserveCacheScreen("MainMenu");
    active = confirmed;
    Log("cache.seed.visible", reinterpret_cast<void*>(now.scene), active.key.race);
}

void OnAppearanceSeed(void* scene, const wchar_t* name) {
    if (GetCurrentThreadId() != appearanceThread) {
        applyAppearance(scene, name);
        return;
    }
    ForgetSeed();
    ClearLooks("front-end initialization");
    const auto start = Stamp();
    applyAppearance(scene, name);
    const auto elapsed = MicrosSince(start);
    SceneIdentity now{};
    if (lifecycleVerified && (!nativeAssetsTest || catalogue::HasStableTestMount()) &&
        AssetCheck() && ReadSceneState(scene, now))
        ReadLook(now, startupSeed);
    Log("appearance.seed", scene, startupSeed.key.race, elapsed);
}

// On Back, skip duplicate paint for an exact live match, or move a compatible
// inactive appearance back into the scene. When identity or ownership cannot
// be proven, let the stock function apply the requested look.
// The compatibility probe only borrows a snapshot. Changed appearances and
// new actors always go through stock; no inactive objects are moved or retained.
bool CanReuseNativeLook(const SceneIdentity& current, const wchar_t* name) {
    if (!active.identity.choice || active.identity.revision != current.revision ||
        !SameActor(active.identity, current) || active.identity.choice != current.choice ||
        active.identity.banner != current.banner) {
        return false;
    }

    AppearanceKey live{}, request{};
    return ReadAppearance(current.choice, live) && SameAppearance(active.key, live) &&
           FetchRequestedKey(current, name, request) && SameAppearance(live, request);
}

void OnAppearanceBack(void* scene, const wchar_t* name) {
    if (GetCurrentThreadId() != appearanceThread) {
        applyAppearance(scene, name);
        return;
    }

    const auto start = Stamp();
    ForgetSeed();
    SceneIdentity current{};
    const bool sameMount = !nativeAssetsTest || catalogue::HasStableTestMount();
    const bool eligible = sameMount && lifecycleVerified && reuseEnabled && frontEndEligible &&
                          AssetCheck() && ReadScene(scene, current);
    if (nativeAssetsTest && (!nativeRetainTest || !sameMount)) {
        if (inactive && !sameMount) {
            ClearLooks("test profile changed");
        }
        if (sameMount && eligible && CanReuseNativeLook(current, name)) {
            Log("cache.native.hit", scene, active.key.race, MicrosSince(start));
            return;
        }

        const auto stockStart = Stamp();
        applyAppearance(scene, name);
        if (sameMount) {
            CaptureLook(scene);
        } else {
            active = {};
        }
        Log("cache.native.stock", scene, active.key.race, MicrosSince(stockStart));
        return;
    }

    if (eligible && (active.identity.choice || inactive)) {
        AppearanceKey request{};
        const bool gotRequest = FetchRequestedKey(current, name, request);
        AppearanceKey live{};
        const bool exactLive = !nativeRetainTest ||
            (ReadAppearance(current.choice, live) && SameAppearance(active.key, live));
        if (gotRequest && exactLive && SameActor(active.identity, current) &&
            (!nativeRetainTest || active.identity.revision == current.revision) &&
            current.choice == active.identity.choice && current.banner == active.identity.banner &&
            SameAppearance(active.key, request)) {
            Log("cache.hit.active", scene, request.race, MicrosSince(start));
            return;
        }

        auto* slots = (gotRequest ? WritablePair(current) : nullptr);
        auto* cached = gotRequest ? SlotFor(request.race, false) : nullptr;
        CachedLook next{};
        AppearanceKey retained{};
        const bool retainedMatches = !nativeRetainTest ||
            (cached && ReadAppearance(cached->identity.choice, retained) &&
             SameAppearance(cached->key, retained));
        if (cached && slots && retainedMatches && SameActor(cached->identity, current) &&
            cached->identity.choice != current.choice &&
            (!cached->identity.banner || cached->identity.banner != current.banner) &&
            SameAppearance(cached->key, request)) {
            next = *cached;
            *cached = {}; // Move, never duplicate ownership.
        }

        if (slots && exactLive && active.identity.choice == current.choice &&
            active.identity.banner == current.banner &&
            std::strcmp(active.key.race, request.race) != 0 &&
            ActorStillInScene(active.identity, current)) {
            if (auto* keep = SlotFor(active.key.race, true)) {
                if (keep->identity.choice)
                    ReleaseLook(*keep);
                *keep = active;
                active = {};
                slots[0] = slots[1] = 0;
                Log("cache.saved", scene, keep->key.race);
            }
        }

        if (next.identity.choice) {
            DeleteSchemeFn oldChoice{}, oldBanner{};
            if (slots && FindDeleter(slots[0], oldChoice) && FindDeleter(slots[1], oldBanner)) {
                const auto choice = slots[0], banner = slots[1];
                slots[0] = next.identity.choice;
                slots[1] = next.identity.banner;
                if (oldChoice)
                    oldChoice(reinterpret_cast<void*>(choice), 1);
                if (oldBanner)
                    oldBanner(reinterpret_cast<void*>(banner), 1);
                CaptureLook(scene);
                Log("cache.hit.race", scene, request.race, MicrosSince(start));
                return;
            }
            ReleaseLook(next);
        }

        // A stock application invalidates the previously retained look for that actor.
        // Also remove any older look for the freshly requested race.
        if (inactive)
            for (auto& look : inactive->entries) {
                if (look.identity.actor == current.actor ||
                    (gotRequest && look.identity.choice &&
                     std::strcmp(look.key.race, request.race) == 0))
                    ReleaseLook(look);
            }
    } else if (inactive) {
        ClearLooks("appearance context no longer eligible");
    }

    const auto stockStart = Stamp();
    applyAppearance(scene, name);
    CaptureLook(scene);
    Log("cache.stock", scene, active.key.race, MicrosSince(stockStart));
}
} // namespace kivren::appearance
