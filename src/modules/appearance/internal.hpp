// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>
#include <cstdint>

#include "engine/dowde/layout.hpp"

namespace kivren::appearance {

using engine::dowde::AppearanceKey;
using engine::dowde::SceneIdentity;

using ApplyFn = void (*)(void*, const wchar_t*);
using ManagerFn = void* (*)();
using LoadSchemeFn = void* (*)(void*, const wchar_t*);
using DeleteSchemeFn = void (*)(void*, unsigned);

extern BYTE* verifiedImage;
extern ApplyFn applyAppearance;
extern ManagerFn schemeManager;
extern LoadSchemeFn loadScheme;
extern bool reuseEnabled, lifecycleVerified, watchingAssets, nativeAssetsTest;
extern bool nativeRetainTest;
extern DWORD appearanceThread;
extern volatile LONG modelRevision;
extern LARGE_INTEGER frequency;

void Log(const char* event, const void* ptr = nullptr, const char* model = "",
         long long elapsed = 0);
long long Stamp();
long long MicrosSince(long long before);

bool Main(const char* label);
bool ShowingMain(void* manager);
bool ConnectTiming(BYTE* image);
bool StopTiming();
bool PrepareAppearanceShutdown();
bool StopAppearanceBindings();
void StopWatchingCustomFiles();

bool ReadAppearance(std::uintptr_t choice, AppearanceKey& key);
bool SameAppearance(const AppearanceKey& a, const AppearanceKey& b);

bool ReadScene(void* scene, SceneIdentity& state);
bool ReadSceneWindow(SceneIdentity& state);
bool ReadSceneState(void* scene, SceneIdentity& state);

bool FindDeleter(std::uintptr_t object, DeleteSchemeFn& deleter);
bool SameActor(const SceneIdentity& a, const SceneIdentity& b);
bool ActorStillInScene(const SceneIdentity& old, const SceneIdentity& now);
bool FetchRequestedKey(const SceneIdentity& state, const wchar_t* name, AppearanceKey& key);
std::uintptr_t* WritablePair(const SceneIdentity& state);

bool WatchCustomFiles();
bool AssetCheck();

void ForgetSeed();
void ClearLooks(const char* reason);
void InvalidateCommander(void* model);
void ObserveCacheScreen(const char* label);
void CommitVisibleSeed(void* manager);

void OnAppearanceSeed(void* scene, const wchar_t* name);
void OnAppearanceBack(void* scene, const wchar_t* name);

} // namespace kivren::appearance
