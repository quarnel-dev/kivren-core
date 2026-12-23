// SPDX-License-Identifier: MPL-2.0

#include "telemetry.hpp"
#include "session.hpp"
#include "core/logFiles.hpp"

#include <cstring>

namespace kivren::match::detail {

void note(const char* label, uint64_t ram, uint64_t hits, uint64_t disk, uint64_t staged,
          uint64_t extra) noexcept {
    if (!std::strcmp(label, "no-log") || !std::strcmp(label, "worker-error")) {
        core::LogError("Match", label);
    }

    HANDLE log = kivren::core::OpenDiagnosticLog(L"Match.log");

    if (log == INVALID_HANDLE_VALUE) {
        return;
    }

    char buffer[400];
    auto length =
        snprintf(buffer, sizeof buffer,
                 "%llu pid=%lu %s ram=%llu cache=%llu loose=%llu staged=%llu extra=%llu\r\n",
                 GetTickCount64(), GetCurrentProcessId(), label, ram, hits, disk, staged, extra);
    DWORD written;

    if (length > 0 && length < sizeof buffer) {
        WriteFile(log, buffer, DWORD(length), &written, nullptr);
    }

    CloseHandle(log);
}

void metrics(const char* stage, const MatchSession& session, unsigned count) noexcept {
    if (!std::strcmp(stage, "complete")) {
        char summary[256]{};
        std::snprintf(summary, sizeof(summary),
                      "Resource loading complete: cache hits=%u, archive reads=%u, loose reads=%u, "
                      "RAM hits=%u, resource cache=%llu bytes, prefetched=%u, used=%u",
                      session.cache.hits, session.source.archiveHits, session.source.diskHits,
                      session.ramHits, session.cache.occupied, session.ahead.published.load(),
                      session.ahead.used);
        core::LogPerformance("Match", summary);
    }

    if (!std::strcmp(stage, "cache-failed")) {
        core::LogError("Match", "Resource cache could not be saved; source data remains available");
    }

    if ((!std::strcmp(stage, "cache-ok") || !std::strcmp(stage, "cache-failed")) &&
        session.cache.corrupt) {
        char summary[128]{};
        std::snprintf(summary, sizeof(summary), "%u invalid cache entries encountered",
                      session.cache.corrupt);
        core::LogError("Match", summary);
    }

    HANDLE log = kivren::core::OpenDiagnosticLog(L"Match.log");

    if (log == INVALID_HANDLE_VALUE) {
        return;
    }

    const auto& priority = session.priority;
    char buffer[2048];
    auto length = snprintf(
        buffer, sizeof buffer,
        "%llu pid=%lu %s tag=%s archives=%zu indexed=%zu ambiguous=%zu ram=%u hits=%u "
        "loose=%u sga=%u staged=%zu corrupt=%u evicted=%u cache_bytes=%llu "
        "ram_budget=%llu preloaded=%u whe_bytes=%zu batches=%u ahead=%u used=%u "
        "fetch_bytes=%llu ahead_errors=%u arc_us=%llu ui_loads=%u ui_hits=%u "
        "ui_single=%u ui_held=%llu ui_io_us=%llu ui_wall_us=%llu ui_skip=%u "
        "ui_error=%u ui_peak=%llu ui_limit=%llu ui_slow=%u mem_checks=%u "
        "first_phys=%llu first_commit=%llu min_phys=%llu min_commit=%llu skip_phys=%u "
        "skip_commit=%u skip_cap=%u skip_api=%u skip_one=%u skip_index=%u "
        "skip_expired=%u evicted_ui=%u m_blocks=%u m_whm=%u m_rsh=%u m_aux=%u "
        "m_peak=%llu m_read=%llu m_io_us=%llu m_slow=%u m_skip=%u m_err=%u priority_ok=%u "
        "priority_fallback=%u priority_us=%llu priority_max_us=%llu priority_queries=%u "
        "priority_query_us=%llu\r\n",
        GetTickCount64(), GetCurrentProcessId(), stage, session.profile.c_str(),
        session.source.archives.size(), session.source.archiveIndex.size(),
        session.source.duplicates.size(), session.ramHits, session.cache.hits,
        session.source.diskHits, session.source.archiveHits, session.cache.staged,
        session.cache.corrupt, session.cache.evicted, session.cache.occupied,
        session.cache.ramLimit, count, session.ahead.input, session.ahead.batches.load(),
        session.ahead.published.load(), session.ahead.used, session.ahead.fetched.load(),
        session.ahead.failures.load(), session.archiveMicros, session.ui.loads, session.ui.hits,
        session.ui.individualReads, session.ui.retainedBytes, session.ui.readMicros,
        session.ui.totalMicros, session.ui.skips, session.ui.errors, session.ui.peakBytes,
        session.ui.budgetBytes, session.ui.slowReads, session.ui.samples,
        session.ui.initialPhysical, session.ui.initialCommit, session.ui.minimumPhysical,
        session.ui.minimumCommit, session.ui.physicalMemorySkips, session.ui.commitLimitSkips,
        session.ui.capacitySkips, session.ui.memoryQueryFailures, session.ui.singleEntrySkips,
        session.ui.indexMisses, session.ui.expiredSpans, session.ui.evicted, session.models.loads,
        session.models.modelHits, session.models.textureHits, session.models.companionHits,
        session.models.peakBytes, session.models.bytes, session.models.totalReadMicros,
        session.models.slowReads, session.models.skips, session.models.errors, priority.matches,
        priority.fallbacks, priority.totalMicros, priority.peakMicros, priority.queries,
        priority.queryMicros);
    DWORD written;

    if (length > 0 && length < sizeof buffer) {
        WriteFile(log, buffer, DWORD(length), &written, nullptr);
    }

    CloseHandle(log);
}

} // namespace kivren::match::detail
