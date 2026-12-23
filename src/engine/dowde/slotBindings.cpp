// SPDX-License-Identifier: MPL-2.0

#include "engine/dowde/slotBindings.hpp"
#include "engine/dowde/callbackPatch.hpp"
#include "modules/skirmish/rematchRoles.hpp"

#include <intrin.h>

namespace kivren::engine::dowde::skirmish {

namespace {

using AddItem = long (*)(void*, const char*, const void*, long, bool);
using FindItem = long (*)(const void*, long);
using DeleteItem = void (*)(void*, long);
using ConstructText = void* (*)(void*, const wchar_t*);
using Destroy = void (*)(void*);
using Invoke = void (*)(void*, const std::size_t*, const long*);
using Copy = void* (*)(void*, const void*);
using StartBattle = void (*)(void*);
using Refresh = void (*)(void*, int);
using GetApplication = std::byte* (*)();

constexpr long computerOption = 0;
constexpr long moveCommand = 0x4B534C54;
constexpr wchar_t moveLabel[] = L"Move to this slot";

const std::byte* image;
DWORD owner;
GetApplication getApplication;
FindItem stockFind;
CallbackPatch findPatch;
CallbackPatch commandPatch;
CatalogueCallPatch startPatch;
CatalogueLog trace;
std::byte* chosenTable;
kivren::skirmish::RematchRoles rematch;
bool refreshing;

template <typename T>
T Field(const void* ptr, std::size_t offset) {
    return *reinterpret_cast<const T*>(static_cast<const std::byte*>(ptr) + offset);
}

template <typename T>
T At(std::uintptr_t rva) {
    return reinterpret_cast<T>(const_cast<std::byte*>(image) + rva);
}

std::byte* GameSetup() {
    auto* app = getApplication ? getApplication() : nullptr;
    auto* session = app ? Field<std::byte*>(app, bindings::session) : nullptr;
    return session ? session + bindings::setup : nullptr;
}

struct EngineLobby {
    std::byte* setup;

    std::uint32_t Mode() const { return Field<std::uint32_t>(setup, bindings::mode); }
    std::size_t Size() const { return Field<std::size_t>(setup, bindings::count); }
    std::byte* Records() const { return Field<std::byte*>(setup, bindings::players); }

    std::byte* Record(std::size_t index) const {
        return Records() + index * bindings::stride;
    }

    std::uint32_t Role(std::size_t index) const {
        return Field<std::uint32_t>(Record(index), 0);
    }

    void SetRole(std::size_t index, std::uint32_t role) {
        *reinterpret_cast<std::uint32_t*>(Record(index)) = role;
    }

    std::uint64_t NameToken(std::size_t index) const {
        auto* record = Record(index);
        const auto length = Field<std::size_t>(record, bindings::playerNameLength);
        const auto capacity = Field<std::size_t>(record, bindings::playerNameCapacity);

        if (length > 64 || length > capacity) {
            return 0;
        }

        const auto* name = capacity > 7 ? Field<const wchar_t*>(record, bindings::playerName) :
            reinterpret_cast<const wchar_t*>(record + bindings::playerName);
        if (!name && length) {
            return 0;
        }

        std::uint64_t hash = 14695981039346656037ull;

        for (std::size_t i = 0; i < length; ++i) {
            hash = (hash ^ name[i]) * 1099511628211ull;
        }

        return hash;
    }

    void SwapRecords(std::size_t first, std::size_t second) {
        // Use the stock copy/assignment/destructor for strings and shared references.
        alignas(16) std::byte temporary[bindings::stride];
        const auto assign = At<Copy>(bindings::assignPlayer);

        At<Copy>(bindings::copyPlayer)(temporary, Record(first));
        assign(Record(first), Record(second));
        assign(Record(second), temporary);
        At<Destroy>(bindings::destroyPlayer)(temporary);
    }
};

void BeforeStartBattle(void* battle) {
    if (GetCurrentThreadId() == owner && chosenTable) {
        auto* setup = GameSetup();

        if (setup) {
            EngineLobby lobby{setup};

            if (lobby.Records() == chosenTable && rematch.PrepareStart(lobby)) {
                trace("skirmish.rematch_role_restored", 0, 0);
            } else if (lobby.Records() != chosenTable ||
                       lobby.Mode() != kivren::skirmish::offlineMode) {
                chosenTable = nullptr;
                rematch.Arm(0);
            }
        }
    }

    At<StartBattle>(bindings::startBattle)(battle);
}

void UpdateMoveItem(void* list, bool canMove) {
    const auto invalid = *Field<const long*>(image, bindings::invalidItemImport);
    const auto current = stockFind(list, moveCommand);

    if (canMove && current == invalid) {
        // LocString has one eight-byte handle on the supported x64 build.
        alignas(8) std::byte text[8];
        Field<ConstructText>(image, bindings::locStringConstruct)(text, moveLabel);
        Field<AddItem>(image, bindings::addItemImport)(list, "", text, moveCommand, false);
        Field<Destroy>(image, bindings::locStringDestroy)(text);
    } else if (!canMove && current != invalid) {
        Field<DeleteItem>(image, bindings::deleteItemImport)(list, current);
    }
}

long FindSlotItem(void* list, long data) {
    // Limit this import override to the single player-type refresh call site.
    if (_ReturnAddress() == image + bindings::slotSelectionReturn &&
        GetCurrentThreadId() == owner) {
        auto* setup = GameSetup();

        if (setup && Field<std::uint32_t>(setup, bindings::mode) == kivren::skirmish::offlineMode) {
            UpdateMoveItem(list, data == computerOption);
        }
    }

    return stockFind(list, data);
}

void OnSlotCommand(void* delegate, const std::size_t* row, const long* command) {
    if (!command || *command != moveCommand ||
        Field<const void*>(delegate, bindings::callbackTarget) != image + bindings::slotModeHandler) {
        At<Invoke>(bindings::stockCallback)(delegate, row, command);
        return;
    }

    if (refreshing || GetCurrentThreadId() != owner || !row) {
        return;
    }

    auto* form = Field<void*>(delegate, bindings::callbackForm);
    auto* handler = form ? Field<void*>(form, bindings::formGameSetup) : nullptr;
    auto* setup = GameSetup();

    if (!setup || !handler || Field<const void*>(handler, 0) != image + bindings::localSetupVtable) {
        return;
    }

    EngineLobby lobby{setup};
    const auto target = *row;

    if (lobby.Mode() != kivren::skirmish::offlineMode || !lobby.Records() ||
        lobby.Size() > kivren::skirmish::maxSlots || target >= lobby.Size()) {
        return;
    }

    std::size_t previous = 0;
    const auto refresh = At<Refresh>(bindings::refreshPlayerRow);

    refreshing = true;

    if (kivren::skirmish::SwapWithComputer(lobby, target, previous)) {
        chosenTable = target ? lobby.Records() : nullptr;
        rematch.Arm(target);

        // Start Game still applies the stock team mode after this lobby change.
        refresh(form, static_cast<int>(previous));
    }

    refresh(form, static_cast<int>(target));
    refreshing = false;
}

} // namespace

bool InstallSlotMenu(BYTE* gameImage, CatalogueLog log) {
    if (!gameImage || !log || findPatch.slot || commandPatch.slot || startPatch.call) {
        return false;
    }

    image = reinterpret_cast<const std::byte*>(gameImage);
    owner = GetCurrentThreadId();
    trace = log;

    const auto ui = GetModuleHandleW(L"UserInterface.dll");
    const auto platform = GetModuleHandleW(L"Platform.dll");

    if (!ui || !platform) {
        return false;
    }

    stockFind = reinterpret_cast<FindItem>(GetProcAddress(ui, bindings::findItemData));
    getApplication = reinterpret_cast<GetApplication>(
        GetProcAddress(platform, bindings::getApplication));

    if (!stockFind || !getApplication ||
        !commandPatch.Connect(At<void* volatile*>(bindings::callbackEntry),
                              At<void*>(bindings::stockCallback),
                              reinterpret_cast<void*>(&OnSlotCommand))) {
        return false;
    }

    if (!findPatch.Connect(At<void* volatile*>(bindings::findItemImport),
                           reinterpret_cast<void*>(stockFind),
                           reinterpret_cast<void*>(&FindSlotItem))) {
        commandPatch.Disconnect();

        return false;
    }

    if (!ConnectCatalogueCall(gameImage, bindings::startBattleCall, bindings::startBattle,
                              reinterpret_cast<std::uintptr_t>(&BeforeStartBattle), trace,
                              startPatch)) {
        findPatch.Disconnect();
        commandPatch.Disconnect();

        return false;
    }

    return true;
}

bool StopSlotMenu() {
    if (!findPatch.Owns() || !commandPatch.Owns() ||
        (startPatch.call && !OwnsCatalogueCall(startPatch))) {
        return false;
    }

    chosenTable = nullptr;
    rematch.Arm(0);

    return DisconnectCatalogueCall(startPatch, trace) &&
        findPatch.Disconnect() && commandPatch.Disconnect();
}

} // namespace kivren::engine::dowde::skirmish
