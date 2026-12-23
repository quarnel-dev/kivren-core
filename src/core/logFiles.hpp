// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>

namespace kivren::core {

HANDLE OpenDiagnosticLog(const wchar_t* name);
void LogPerformance(const char* component, const char* message) noexcept;
void LogError(const char* component, const char* message) noexcept;

} // namespace kivren::core
