// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "engine/dowde/layout.hpp"

namespace kivren::catalogue {

using engine::dowde::EngineVector;
using engine::dowde::kMaxRecords;
using engine::dowde::kRecordBytes;

bool Count(const EngineVector&, size_t&);
void Log(const char* event, size_t count = 0, unsigned long long us = 0);
void CopyRecord(void* dest, const void* src);
void DestroyRecord(void* record);
bool HasStableTestMount();

// The caller must guarantee all catalogue entry points are quiescent and
// engine record destructors are still usable. Never call this from DllMain.
bool StopMapCatalogue();

} // namespace kivren::catalogue
