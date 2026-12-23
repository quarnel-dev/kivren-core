// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <cstddef>
#include <cstdint>

namespace kivren::skirmish {

inline constexpr std::uint32_t offlineMode = 2;
inline constexpr std::uint32_t humanRole = 0;
inline constexpr std::uint32_t computerRole = 1;
inline constexpr std::size_t maxSlots = 16;

template <typename Lobby>
bool SwapWithComputer(Lobby& lobby, std::size_t target, std::size_t& previous) {
    if (lobby.Mode() != offlineMode) {
        return false;
    }

    const auto count = lobby.Size();

    if (count < 2 || count > maxSlots || target >= count ||
        lobby.Role(target) != computerRole) {
        return false;
    }

    auto human = count;

    for (std::size_t slot = 0; slot < count; ++slot) {
        if (lobby.Role(slot) != humanRole) {
            continue;
        }

        if (human != count) {
            return false;
        }

        human = slot;
    }

    if (human == count) {
        return false;
    }

    lobby.SwapRecords(human, target);
    previous = human;
    return true;
}

} // namespace kivren::skirmish
