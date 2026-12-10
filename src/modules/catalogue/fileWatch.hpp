#pragma once

namespace kivren::catalogue {

bool EnsureWatches();
bool PollChanges(bool& changed);
} // namespace kivren::catalogue
