// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <cstdint>

namespace kivren::match::detail {

struct MatchSession;
void note(const char* label, uint64_t ram = 0, uint64_t hits = 0, uint64_t disk = 0,
          uint64_t staged = 0, uint64_t extra = 0) noexcept;
void metrics(const char* stage, const MatchSession& session, unsigned count = 0) noexcept;

} // namespace kivren::match::detail
