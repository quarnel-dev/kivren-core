// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace kivren::engine::dowde {

// 0x159c is the engine record stride in bytes. 2048 bounds the number of records
// we accept and the backing storage we reserve, not the number of maps the game supports.
constexpr size_t kRecordBytes = 0x159c;
constexpr size_t kMaxRecords = 2048;
constexpr size_t kRecordMaxPlayersOffset = 0;
constexpr uintptr_t kRecordMaxPlayersGetter = 0x115a170;
constexpr BYTE kRecordMaxPlayersGetterBytes[] = {0x8b, 0x01, 0xc3};

// This is the three-pointer vector observed at the one x64 call site.
// Engine record copies use the same routine as the original vector insertion.
struct EngineVector {
    uintptr_t begin;
    uintptr_t end;
    uintptr_t capacity;
};

static_assert(sizeof(EngineVector) == 24);

// A hit must match faction, scheme, paint colors, badge and banner, not just the
// model name. Custom colors or insignia must never reuse a stale look.
struct AppearanceKey {
    char race[260]{}, badge[260]{}, banner[260]{};
    wchar_t scheme[260]{};
    std::uint32_t colors[5]{};
};

// Track native scene and actor identity as well as native appearance pointers.
// The model revision helps reject a reused pointer after teardown/rebuild.
struct SceneIdentity {
    std::uintptr_t scene{}, actor{}, resource{}, model{}, choice{}, banner{};
    LONG index{}, revision{};
    HWND window{};
    LONG width{}, height{};
};

} // namespace kivren::engine::dowde
