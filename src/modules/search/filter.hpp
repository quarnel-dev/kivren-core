// SPDX-License-Identifier: MPL-2.0

#pragma once

namespace kivren::search {

bool Matches(const wchar_t* title, const wchar_t* query);
constexpr unsigned kMaxPlayerSlots = 8;
constexpr bool MatchesSlots(unsigned slots, unsigned filter) {
    return filter == 0 || slots == filter;
}

constexpr bool IsAvailableSlotFilter(unsigned slots, unsigned available) {
    return slots == 0 || (slots <= kMaxPlayerSlots && (available & (1u << slots)) != 0);
}
}
