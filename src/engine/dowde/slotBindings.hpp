// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/dowde/catalogueBindings.hpp"

namespace kivren::engine::dowde::skirmish {

bool InstallSlotMenu(BYTE* gameImage, CatalogueLog log);
bool StopSlotMenu();

namespace bindings {

inline constexpr std::uintptr_t addItemImport = 0x1325B20;
inline constexpr std::uintptr_t findItemImport = 0x1325708;
inline constexpr std::uintptr_t deleteItemImport = 0x1325B18;
inline constexpr std::uintptr_t invalidItemImport = 0x1325990;
inline constexpr std::uintptr_t locStringConstruct = 0x1323CA0;
inline constexpr std::uintptr_t locStringDestroy = 0x1323CD8;
inline constexpr std::uintptr_t slotSelectionReturn = 0xCB871F;

inline constexpr std::uintptr_t callbackEntry = 0x1335F48;
inline constexpr std::uintptr_t stockCallback = 0xC55C70;
inline constexpr std::uintptr_t slotModeHandler = 0xC53DE0;
inline constexpr std::uintptr_t localSetupVtable = 0x1339768;
inline constexpr std::uintptr_t refreshPlayerRow = 0xC55170;
inline constexpr std::size_t formGameSetup = 0x2CC8;
inline constexpr std::size_t callbackTarget = 8;
inline constexpr std::size_t callbackForm = 0x18;

inline constexpr std::uintptr_t startBattleCall = 0xBD67BA;
inline constexpr std::uintptr_t startBattle = 0xCC8350;

inline constexpr std::uintptr_t copyPlayer = 0xBF0020;
inline constexpr std::uintptr_t assignPlayer = 0xBF0AB0;
inline constexpr std::uintptr_t destroyPlayer = 0xBF0720;
inline constexpr std::size_t session = 8;
inline constexpr std::size_t setup = 0x288;
inline constexpr std::size_t mode = 8;
inline constexpr std::size_t players = 0x1630;
inline constexpr std::size_t count = 0x1638;
inline constexpr std::size_t stride = 0xF0;
inline constexpr std::size_t playerName = 8;
inline constexpr std::size_t playerNameLength = 0x18;
inline constexpr std::size_t playerNameCapacity = 0x20;

inline constexpr char getApplication[] = "?GetApplication@App@Plat@@YAPEAVApplication@12@XZ";
inline constexpr char findItemData[] = "?FindItemData@TextListBox@UI@@QEBAJJ@Z";

} // namespace bindings
} // namespace kivren::engine::dowde::skirmish
