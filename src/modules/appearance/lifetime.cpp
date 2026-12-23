// SPDX-License-Identifier: MPL-2.0

#include "engine/dowde/uiBindings.hpp"
#include "engine/dowde/callbackPatch.hpp"
#include <windows.h>
#include <cstdint>
#include <cstring>
#include "modules/appearance/internal.hpp"

std::uintptr_t SpinnerDrawHook();
std::uintptr_t SpinnerActivateHook();

namespace kivren::appearance {

namespace {

using ActivateFn = void (*)(void*, void*, int);
using ActivateNameFn = void (*)(void*, const char*, int);
using SimpleFn = void (*)(void*);
using UpdateFn = void (*)(void*, float);
using ScreenNameFn = const char* (*)(const void*);
using CurrentFn = void* (*)(void*);
ActivateFn activateScreen;
ActivateNameFn activateByName;
SimpleFn drawScreens, processInput, flushScreens;
UpdateFn updateScreens;
ScreenNameFn screenName;
CurrentFn currentScreen;
DWORD uiThread;
ULONGLONG observeUntil;
bool drawPending;
bool expectMain;
engine::dowde::CallbackPatch timingPatches[6];

bool Watch() {
    return GetCurrentThreadId() == uiThread && GetTickCount64() < observeUntil;
}

const char* ScreenLabel(const void* screen) {
    const char* label = screen ? screenName(screen) : nullptr;
    return label ? label : "";
}

const char* ScreenLeaf(const char* label) {
    if (!label)
        return "";

    const auto* slash = std::strrchr(label, '/');

    if (slash)
        label = slash + 1;
    const auto* bslash = std::strrchr(label, '\\');

    if (bslash)
        label = bslash + 1;
    return label;
}

} // namespace

long long Stamp() {
    LARGE_INTEGER tick;
    QueryPerformanceCounter(&tick);

    return tick.QuadPart;
}

long long MicrosSince(long long before) {
    return (Stamp() - before) * 1000000 / frequency.QuadPart;
}

bool Main(const char* label) {
    label = ScreenLeaf(label);
    return !_stricmp(label, "mainmenu") || !_stricmp(label, "mainmenu.screen");
}

bool ShowingMain(void* manager) {
    return Main(ScreenLabel(currentScreen(manager)));
}

namespace {

bool Target(const char* label) {
    label = ScreenLeaf(label);
    return Main(label) || !_stricmp(label, "unitcustomization") ||
           !_stricmp(label, "unitcustomization.screen") || !_stricmp(label, "armypainter") ||
           !_stricmp(label, "armypainter.screen");
}

void Mark(const char* name) {
    observeUntil = GetTickCount64() + 3500;
    drawPending = true;
    expectMain = Main(name);
    Log("ui.activate.begin", nullptr, name);
}

void OnActivate(void* mgr, void* screen, int kind) {
    const char* name = GetCurrentThreadId() == uiThread ? ScreenLabel(screen) : "";
    ObserveCacheScreen(name);
    const bool target = Target(name);

    if (target)
        Mark(name);
    const auto start = target ? Stamp() : 0;
    activateScreen(mgr, screen, kind);

    if (target)
        Log("ui.activate.return", screen, "", MicrosSince(start));
}

void OnActivateByName(void* mgr, const char* name, int kind) {
    ObserveCacheScreen(name);
    const bool target = GetCurrentThreadId() == uiThread && Target(name);

    if (target)
        Mark(name);
    const auto start = target ? Stamp() : 0;
    activateByName(mgr, name, kind);

    if (target)
        Log("ui.activate.return", nullptr, "", MicrosSince(start));
}

void OnInput(void* mgr) {
    const auto start = Stamp();
    processInput(mgr);

    if (Watch()) {
        const auto us = MicrosSince(start);

        if (us >= 30000)
            Log("ui.input.slow", nullptr, ScreenLabel(currentScreen(mgr)), us);
    }
}

void OnFlush(void* mgr) {
    const auto start = Stamp();
    flushScreens(mgr);

    if (GetCurrentThreadId() == uiThread) {
        if (const auto* current = currentScreen(mgr))
            ObserveCacheScreen(ScreenLabel(current));
    }

    if (Watch()) {
        const auto us = MicrosSince(start);

        if (us >= 30000)
            Log("ui.flush.slow", nullptr, ScreenLabel(currentScreen(mgr)), us);
    }
}

void OnUpdate(void* mgr, float dt) {
    const auto start = Stamp();
    updateScreens(mgr, dt);

    if (Watch()) {
        const auto us = MicrosSince(start);

        if (us >= 30000)
            Log("ui.update.slow", nullptr, ScreenLabel(currentScreen(mgr)), us);
    }
}

void OnDraw(void* mgr) {
    const auto start = Stamp();
    drawScreens(mgr);
    CommitVisibleSeed(mgr);

    if (Watch()) {
        const auto us = MicrosSince(start);
        void* screen = currentScreen(mgr);
        const auto* name = ScreenLabel(screen);

        if (drawPending && Target(name) && expectMain == Main(name)) {
            drawPending = false;
            Log("ui.draw.first", screen, name, us);
        } else if (us >= 30000)
            Log("ui.draw.slow", screen, name, us);
    }
}

} // namespace

bool ConnectTiming(BYTE* image) {
    const auto ui = GetModuleHandleW(L"UserInterface.dll");

    if (!ui)
        return false;
    // Each slot must still point to the named stock UI export. Install as a set or not at all.

    struct Slot {
        DWORD rva;
        const char* symbol;
        std::uintptr_t observer;
        std::uintptr_t stock;
    };
    Slot slots[] = {
        {0x13256C0, kivren::engine::dowde::exports::activateScreenByPointer,
         reinterpret_cast<std::uintptr_t>(&OnActivate), 0},
        {0x1325948, kivren::engine::dowde::exports::activateScreenByName,
         reinterpret_cast<std::uintptr_t>(&OnActivateByName), 0},
        {0x1325BB0, kivren::engine::dowde::exports::doInputScreenManager,
         reinterpret_cast<std::uintptr_t>(&OnInput), 0},
        {0x1325B80, kivren::engine::dowde::exports::flushScreenManager,
         reinterpret_cast<std::uintptr_t>(&OnFlush), 0},
        {0x1325BC0, kivren::engine::dowde::exports::updateScreenManager,
         reinterpret_cast<std::uintptr_t>(&OnUpdate), 0},
        {0x1325BB8, kivren::engine::dowde::exports::drawScreenManager,
         reinterpret_cast<std::uintptr_t>(&OnDraw), 0},
    };

    for (auto& slot : slots) {
        slot.stock = reinterpret_cast<std::uintptr_t>(GetProcAddress(ui, slot.symbol));
        std::uintptr_t existing = 0;
        std::memcpy(&existing, image + slot.rva, sizeof existing);
        // Only these two callbacks can already belong to this DLL's spinner.
        const auto chained = slot.rva == 0x1325948   ? SpinnerActivateHook()
                             : slot.rva == 0x1325BB8 ? SpinnerDrawHook()
                                                     : 0;
        if (!slot.stock || existing != (chained ? chained : slot.stock))
            return false;

        if (chained)
            slot.stock = chained;
    }

    screenName = reinterpret_cast<ScreenNameFn>(
        GetProcAddress(ui, kivren::engine::dowde::exports::getNameScreen));
    currentScreen = reinterpret_cast<CurrentFn>(
        GetProcAddress(ui, kivren::engine::dowde::exports::getCurrentScreenScreenManager));
    if (!screenName || !currentScreen)
        return false;

    activateScreen = reinterpret_cast<ActivateFn>(slots[0].stock);
    activateByName = reinterpret_cast<ActivateNameFn>(slots[1].stock);
    processInput = reinterpret_cast<SimpleFn>(slots[2].stock);
    flushScreens = reinterpret_cast<SimpleFn>(slots[3].stock);
    updateScreens = reinterpret_cast<UpdateFn>(slots[4].stock);
    drawScreens = reinterpret_cast<SimpleFn>(slots[5].stock);
    uiThread = GetCurrentThreadId();

    for (std::size_t i = 0; i < sizeof(slots) / sizeof(*slots); ++i) {
        const auto& slot = slots[i];

        if (!timingPatches[i].Connect(reinterpret_cast<void* volatile*>(image + slot.rva),
                                      reinterpret_cast<void*>(slot.stock),
                                      reinterpret_cast<void*>(slot.observer))) {
            StopTiming();

            return false;
        }
    }

    return true;
}

bool StopTiming() {
    if (uiThread && GetCurrentThreadId() != uiThread)
        return false;

    for (const auto& patch : timingPatches) {
        if (!patch.Owns())
            return false;
    }

    for (auto& patch : timingPatches) {
        if (!patch.Disconnect())
            return false;
    }

    uiThread = 0;
    observeUntil = 0;
    drawPending = false;
    return true;
}

} // namespace kivren::appearance
