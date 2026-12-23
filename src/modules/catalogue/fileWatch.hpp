#pragma once

namespace kivren::catalogue {

bool EnsureWatches();
bool StopWatches();
bool PollChanges(bool& changed);

} // namespace kivren::catalogue
