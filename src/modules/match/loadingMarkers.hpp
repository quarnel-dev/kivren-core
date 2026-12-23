// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace kivren::match::detail {

enum class LoadingMarker {
    shutdownPlay,
    beginning,
    models,
    colours,
    events,
    simVis,
    ready,
    profile,
    endingFrontEnd,
    initializeColours,
    shutdown,
    unknown,
};

inline LoadingMarker classifyMarker(std::string_view line) noexcept {
    constexpr std::array<std::string_view, 11> labels{
        "GAME -- Shutdown play",
        "GAME -- Beginning skirmish",
        "GAME -- Preloading all models",
        "GAME -- Applying Team Colours",
        "GAME -- Precaching Events",
        "GAME -- Initializing Sim-Vis",
        "finished loading (",
        "GAME -- Using player profile",
        "GAME -- Ending FE",
        "GAME -- Initializing Team Colour Systems",
        "GAME -- Shutdown",
    };

    for (std::size_t index = 0; index < labels.size(); ++index) {
        if (line.find(labels[index]) != line.npos) {
            return static_cast<LoadingMarker>(index);
        }
    }

    return line.find("GAME -- Restarting") == line.npos ? LoadingMarker::unknown
                                                        : LoadingMarker::shutdown;
}

enum class LoadingAction {
    none,
    leaveMenu,
    returnToMenu,
    start,
    colours,
    events,
    complete,
    cancel
};

constexpr LoadingAction loadingAction(LoadingMarker marker, bool live) noexcept {
    switch (marker) {
    case LoadingMarker::shutdownPlay:
    case LoadingMarker::endingFrontEnd:
        return LoadingAction::leaveMenu;
    case LoadingMarker::profile:
        return LoadingAction::returnToMenu;
    case LoadingMarker::initializeColours:
    case LoadingMarker::models:
        return LoadingAction::start;
    case LoadingMarker::simVis:
    case LoadingMarker::ready:
        return live ? LoadingAction::complete : LoadingAction::none;
    case LoadingMarker::colours:
        return live ? LoadingAction::colours : LoadingAction::none;
    case LoadingMarker::events:
        return live ? LoadingAction::events : LoadingAction::none;
    case LoadingMarker::shutdown:
        return LoadingAction::cancel;
    default:
        return LoadingAction::none;
    }
}

} // namespace kivren::match::detail
