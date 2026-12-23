// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "modules/skirmish/slotSwap.hpp"

#include <array>

namespace kivren::skirmish {

class RematchRoles {
public:
    void Arm(std::size_t slot) {
        *this = {};
        target = slot;
    }

    template <typename Lobby>
    bool PrepareStart(Lobby& lobby) {
        const auto count = lobby.Size();

        if (lobby.Mode() != offlineMode || count > maxSlots || target == 0 ||
            target >= count) {
            return false;
        }

        if (recordedCount == 0) {
            if (lobby.Role(target) != humanRole || lobby.Role(0) != computerRole) {
                return false;
            }

            for (std::size_t slot = 0; slot < count; ++slot) {
                names[slot] = lobby.NameToken(slot);
                roles[slot] = lobby.Role(slot);

                if (!names[slot] || (slot != target && roles[slot] == humanRole)) {
                    return false;
                }
            }

            if (names[0] != names[target]) {
                recordedCount = count;
            }

            return false;
        }

        if (count != recordedCount) {
            return false;
        }

        // Accept only the observed role reset on the exact same roster.
        for (std::size_t slot = 0; slot < count; ++slot) {
            const auto expected = slot == 0 ? humanRole :
                                  slot == target ? computerRole : roles[slot];

            if (lobby.NameToken(slot) != names[slot] || lobby.Role(slot) != expected) {
                return false;
            }
        }

        lobby.SetRole(0, computerRole);
        lobby.SetRole(target, humanRole);

        return true;
    }

private:
    std::array<std::uint64_t, maxSlots> names{};
    std::array<std::uint32_t, maxSlots> roles{};
    std::size_t target = 0;
    std::size_t recordedCount = 0;
};

} // namespace kivren::skirmish
