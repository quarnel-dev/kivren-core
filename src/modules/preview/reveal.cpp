#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "engine/dowde/previewBindings.hpp"
#include "modules/preview/reveal.hpp"
#include "modules/preview/readAhead.hpp"
#include "modules/loadingIndicator/spinner.hpp"

namespace kivren::preview {

using namespace kivren::loadingIndicator;

namespace {

bool stopped, inDraw, painterReady;

ULONGLONG began;
unsigned frame = 0;

struct Pending {
    Selection work;
    void* preview;
    void* scheme;
    ULONGLONG started;
    unsigned painted;
};
Pending pending{};

struct PaintArguments {
    void* model;
    void* palette;
    void* badge;
    void* banner;
};

struct PaintPhase {
    Pending request;
    PaintArguments args;
    void* screen;
};
PaintPhase paintPhase{};
void* capturePreview{};
PaintArguments captured{};
bool capturedPaint{};
bool overlayShown{};
void* revealScreen{};
std::uint64_t generation{};

template <class T> bool ReadValue(const void* ptr, T& value) {
    SIZE_T size{};
    return ReadProcessMemory(GetCurrentProcess(), ptr, &value, sizeof value, &size) &&
           size == sizeof value;
}

bool ReadAsset(void* preview, char (&asset)[241]) {
    struct EngineName {
        union {
            const char* data;
            char inlineChars[16];
        };
        std::uint64_t len, cap;
    };
    EngineName n{};
    auto* pv = static_cast<BYTE*>(preview);

    if (!pv || !ReadValue(pv + 0xB8, n) || !n.len || n.len > 240 || n.cap < n.len)
        return false;

    SIZE_T got{};

    if (n.cap < 16)
        std::memcpy(asset, n.inlineChars, static_cast<size_t>(n.len));
    else if (!n.data ||
             !ReadProcessMemory(GetCurrentProcess(), n.data, asset, static_cast<size_t>(n.len),
                                &got) ||
             got != n.len)
        return false;

    bool segment = false;

    for (size_t i = 0; i < n.len; ++i) {
        auto c = asset[i];

        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
        if (c == '\\' || c == '/') {
            if (!segment)
                return false;

            c = '\\';
            segment = false;
        } else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')
            segment = true;
        else
            return false;

        asset[i] = c;
    }

    asset[n.len] = 0;
    return segment && std::strncmp(asset, "races\\", 6) == 0;
}

bool ReadPaintArguments(void* preview, PaintArguments& args) {
    auto* pv = static_cast<BYTE*>(preview);
    void** instance{};
    void* held{};

    if (!pv || !ReadValue(pv + 0xF8, instance) || !instance || !ReadValue(instance, held) ||
        !held || !ReadValue(static_cast<BYTE*>(held) + 0x18, args.model) || !args.model ||
        !ReadValue(pv + 0x128, args.badge) || !ReadValue(pv + 0x158, args.banner))
        return false;

    args.palette = pv + 0x188;
    return true;
}

bool SamePaint(const PaintArguments& a, const PaintArguments& b) {
    return a.model == b.model && a.palette == b.palette && a.badge == b.badge &&
           a.banner == b.banner;
}

} // namespace

// Defer only the paint call that belongs to the current preview construction.
// The stock option value 8 and matching model, palette, badge and banner identify it.
void SplitPaint(void* reserved, unsigned options, void* model, void* palette, void* badge,
                void* banner) {
    const PaintArguments actual{model, palette, badge, banner};
    PaintArguments expected{};

    if (GetCurrentThreadId() == owner && capturePreview && !capturedPaint && !reserved &&
        options == 8 && ReadPaintArguments(capturePreview, expected) &&
        SamePaint(expected, actual)) {
        captured = actual;
        capturedPaint = true;
        return;
    }

    stockPaint(reserved, options, model, palette, badge, banner);
}

void CancelPending() {
    if (!pending.work.id)
        return;

    pending = {};
    CancelReadAhead();
}

// Replace the pending selection with the newest request. Each job has a generation
// ID; stale I/O stops between reads and cannot complete a newer selection.
void QueueApply(void* preview, void* scheme) {
    if (GetCurrentThreadId() != owner || inDraw) {
        originalApply(preview, scheme);
        return;
    }

    paintPhase = {};

    Selection request{};

    if (!painterReady || !scheme || !ReadAsset(preview, request.asset) || !EnsureWorker()) {
        CancelPending();
        originalApply(preview, scheme);

        return;
    }

    request.id = ++generation;
    pending = {request, preview, scheme, GetTickCount64(), 0};
    Submit(request);

    char line[300]{};
    std::snprintf(line, sizeof line, "Queued #%llu %s\r\n",
                  static_cast<unsigned long long>(request.id), request.asset);
    Log(line);
}

bool ResetFrontendPreview() {
    if (owner && (GetCurrentThreadId() != owner || inDraw || capturePreview))
        return false;

    CancelPending();
    paintPhase = {};
    captured = {};
    capturedPaint = false;
    painterReady = false;
    overlayShown = false;
    revealScreen = nullptr;
    return StopReadAhead();
}

void Activate(void* mgr, const char* name, int kind) {
    if (GetCurrentThreadId() != owner) {
        activateStock(mgr, name, kind);
        return;
    }

    CancelPending();
    paintPhase = {};

    if (overlayShown || revealScreen) {
        auto* old = currentScreen(mgr);

        if (old && IsPainter(screenName(old)))
            SetLoading(old, false, true);
    }

    overlayShown = false;
    revealScreen = nullptr;

    painterReady = IsPainter(name);

    if (painterReady) {
        frame = kFrames;
        began = GetTickCount64();
        stopped = false;
    }

    activateStock(mgr, name, kind);
}

// Advance the pending preview on the owning UI thread. A successful split
// builds, paints and reveals on separate draws so an unpainted model does not flash.
void Draw(void* mgr) {
    if (GetCurrentThreadId() != owner || !painterReady || inDraw) {
        drawStock(mgr);
        return;
    }

    inDraw = true;
    auto* screen = currentScreen(mgr);

    if (!screen || !IsPainter(screenName(screen))) {
        inDraw = false;
        drawStock(mgr);

        return;
    }

    if (paintPhase.request.work.id) {
        const auto stage = paintPhase;
        paintPhase = {};
        char asset[241]{};
        PaintArguments current{};
        std::uintptr_t ownerState{};
        auto* pv = static_cast<BYTE*>(stage.request.preview);
        const bool currentChoice =
            stage.screen == screen && !pending.work.id && ReadAsset(pv, asset) &&
            !std::strcmp(asset, stage.request.work.asset) && ReadValue(pv - 0xE310, ownerState) &&
            ownerState && reinterpret_cast<void*>(ownerState + 0x70) == stage.request.scheme;
        if (currentChoice) {
            const auto t = GetTickCount64();

            if (ReadPaintArguments(pv, current) && SamePaint(current, stage.args)) {
                stockPaint(nullptr, 8, current.model, current.palette, current.badge,
                           current.banner);
                char line[128]{};
                std::snprintf(line, sizeof line, "Paint phase #%llu game_thread_ms=%llu\r\n",
                              static_cast<unsigned long long>(stage.request.work.id),
                              static_cast<unsigned long long>(GetTickCount64() - t));
                Log(line);
            } else {
                originalApply(pv, stage.request.scheme);
                Log("Paint bindings changed; stock refresh used\r\n");
            }

            revealScreen = screen;
            // Keep the new model hidden until a draw after painting, as in Reveal.
            drawStock(mgr);
            inDraw = false;
            return;
        }
    }

    if (revealScreen && !pending.work.id) {
        if (revealScreen == screen && SetLoading(screen, false, true))
            Log("Preview revealed on next draw\r\n");
        revealScreen = nullptr;
        overlayShown = false;
    }

    if (pending.work.id) {
        const auto now = GetTickCount64();

        unsigned files{};
        const bool done = ReadAheadComplete(pending.work.id, files);
        // Times below are milliseconds: 45 allows a spinner after a meaningful delay;
        // 500 limits the wait for read-ahead before the normal model loader takes over.
        // These are UI policies, not engine ABI values.
        const auto elapsed = now - pending.started;

        if (!overlayShown && (!done || elapsed >= 45)) {
            overlayShown = SetLoading(screen, true);

            if (overlayShown) {
                began = now;
                frame = kFrames;
                stopped = false;
            }
        }

        if ((done || elapsed >= 500) && (!overlayShown || pending.painted)) {
            const auto job = pending;
            char current[241]{};
            std::uintptr_t ownerState{};
            const auto* pv = static_cast<BYTE*>(job.preview);
            const bool valid = ReadAsset(job.preview, current) &&
                               std::strcmp(current, job.work.asset) == 0 &&
                               ReadValue(pv - 0xE310, ownerState) && ownerState &&
                               reinterpret_cast<void*>(ownerState + 0x70) == job.scheme;
            CancelPending();

            if (valid) {
                const auto t = GetTickCount64();
                // Let the game advance from the model-build frame before exposing it.
                // Keep the spinner only if the asynchronous wait already showed it.
                const bool held =
                    (revealScreen == screen) || overlayShown || SetLoading(screen, false, false);
                capturedPaint = false;

                if (held && stockPaint)
                    capturePreview = job.preview;
                originalApply(job.preview, job.scheme);
                capturePreview = nullptr;

                if (capturedPaint) {
                    paintPhase = {job, captured, screen};

                    if (!overlayShown && GetTickCount64() - job.started >= 45) {
                        overlayShown = SetLoading(screen, true, false);
                        began = now;
                    }
                    // Present a real intermediate frame instead of holding a
                    // fixed-duration animation. Advance the ring for that frame.
                    if (overlayShown) {
                        const auto next = (frame < kFrames ? frame + 1 : 0) % kFrames;

                        if (ApplyFrame(screen, next))
                            frame = next;
                    }

                    Log("Model built; paint queued for next draw\r\n");
                } else if (held)
                    revealScreen = screen;
                char line[208]{};
                std::snprintf(
                    line, sizeof line,
                    "Applied #%llu files=%u frames=%u wait_ms=%llu game_thread_ms=%llu\r\n",
                    static_cast<unsigned long long>(job.work.id), files, job.painted,
                    static_cast<unsigned long long>(elapsed),
                    static_cast<unsigned long long>(GetTickCount64() - t));
                Log(line);
            } else
                Log("Discarded changed preview or scheme\r\n");
        }

        if (pending.work.id && overlayShown) {
            ++pending.painted;
            const unsigned step = static_cast<unsigned>((now - began) / kFrameMs % kFrames);

            if (step != frame && !stopped) {
                if (ApplyFrame(screen, step))
                    frame = step;
                else
                    stopped = true;
            }
        }
    }

    if (!pending.work.id && !paintPhase.request.work.id && !revealScreen && overlayShown) {
        SetLoading(screen, false, true);
        overlayShown = false;
    }

    drawStock(mgr);
    inDraw = false;
}

} // namespace kivren::preview
