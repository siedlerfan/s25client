// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "helpers/EnumArray.h"
#include "helpers/make_array.h"
#include "gameTypes/GameSettingTypes.h"
#include <array>
#include <chrono>
#include <limits>

using namespace std::chrono_literals;
/// Length of GameFrames for each speed level
constexpr helpers::EnumArray<std::chrono::milliseconds, GameSpeed> SPEED_GF_LENGTHS = {
  {80ms, 60ms, 50ms, 40ms, 30ms, 20ms, 10ms, 5ms, 2ms}};
/// Ordered in-game speed levels from slowest to fastest (higher speed = lower gf_length)
constexpr std::array<std::chrono::milliseconds, 10> SPEED_LEVELS = {80ms, 70ms, 60ms, 50ms, 40ms,
                                                                    30ms, 20ms, 10ms, 5ms,  2ms};
constexpr auto MAX_SPEED = SPEED_LEVELS.back();
constexpr auto MIN_SPEED = SPEED_LEVELS.front();
/// Min/Max speed for debug mode (includes replays)
constexpr auto MIN_SPEED_DEBUG = 1s;
constexpr auto MAX_SPEED_DEBUG = 1ms;
/// Difference in which to change speed levels in-game (for levels >= 10ms).
constexpr auto SPEED_STEP = 10ms;

/// Normal speed as reference speed for ingame time computations
constexpr auto REFERENCE_SPEED = SPEED_GF_LENGTHS[GameSpeed::Normal];
static_assert(SPEED_LEVELS[3] == REFERENCE_SPEED);

/// Compute display speed step relative to REFERENCE_SPEED (0 = Normal, >0 = faster, <0 = slower)
constexpr int getSpeedStep(const std::chrono::milliseconds gfLength)
{
    if(gfLength >= SPEED_STEP)
        return static_cast<int>(REFERENCE_SPEED / SPEED_STEP) - static_cast<int>(gfLength / SPEED_STEP);
    constexpr int refIdx = 3;
    for(int i = refIdx + 1; i < static_cast<int>(SPEED_LEVELS.size()); ++i)
    {
        if(gfLength >= SPEED_LEVELS[i])
            return i - refIdx;
    }
    // Faster than MAX_SPEED (e.g. MAX_SPEED_DEBUG = 1ms)
    return static_cast<int>(SPEED_LEVELS.size()) - refIdx;
}

// When using unsigned as the type for number of GFs check that we can represent
// game durations of at least a year in units of our chosen (reference) speed.
static_assert(REFERENCE_SPEED * std::numeric_limits<unsigned>::max() >= 24h * 365);

/// Get normalized number of game frames for the given duration
template<class Rep, class Period>
constexpr auto durationToGfs(const std::chrono::duration<Rep, Period> d)
{
    return static_cast<unsigned>(d / REFERENCE_SPEED);
}

/// Get normalized duration for the given number of game frames
constexpr auto gfsToDuration(const unsigned gfs)
{
    return gfs * REFERENCE_SPEED;
}

/// Konstante für die Pfadrichtung bei einer Schiffsverbindung
constexpr unsigned char SHIP_DIR = 100;
constexpr unsigned char INVALID_DIR = 0xFF;
constexpr auto NO_MAX_LEN = std::numeric_limits<unsigned>::max();

/// tournament modes
constexpr std::array TOURNAMENT_MODES_DURATION{30min, 60min, 90min, 120min, 240min};
static_assert(TOURNAMENT_MODES_DURATION.size() == NUM_TOURNAMENT_MODES);
