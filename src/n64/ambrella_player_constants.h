// SPDX-License-Identifier: MIT

// The constants that the source files of the model of Hey You, Pikachu!'s player share. ambrella_player.cpp contains
// the player and its voices, and ambrella_player_reader.cpp the reader of its sequences.

#pragma once

#include <cstdint>

namespace ultralib::n64::ambrella_player_constants
{

inline constexpr uint8_t kPedalDown = 64;
inline constexpr double kMicroseconds = 0.000001;
inline constexpr uint8_t kMaximum7Bit = 127;
inline constexpr double kFadeTimeUnits = 16.0;

// The system message that the reader makes for a fade: F0 7F 7F 04 03 time level F7.
inline constexpr uint8_t kUniversalRealTime = 0x7F;
inline constexpr uint8_t kDeviceControl = 0x04;
inline constexpr uint8_t kMasterVolumeMessage = 0x01;
inline constexpr uint8_t kFadeMessage = 0x03;

} // namespace ultralib::n64::ambrella_player_constants
