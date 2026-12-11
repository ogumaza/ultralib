// SPDX-License-Identifier: MIT

// Super Mario 64 (USA): how the game plays each piece of its music, sequences 0x01 to 0x22. A piece is a sequence with
// the audio set-up, the sequence player, the volume and Mario's place that the game plays it with. The facts come from
// the game's code:
//
// - The sound reset at 0x80322230 takes an audio set-up, 0 to 7, from the table at 0x803332A0. The set-ups differ in
//   their reverb and their number of voices. The levels' scripts start their music through 0x80249178. That function
//   resets the sound with the area's set-up and starts the sequence on player 0. Set-up 7 is the credits'.
// - The game's code starts the jingles, the piranha plants' lullaby, the endless stairs and the merry-go-round on
//   player 1. Near the merry-go-round, player 1's volume is 78 (the call at 0x802C5C10).
// - Bit 7 of the sequence is its variation. The sequence's script reads it.
// - The function at 0x803208EC fades the channels of player 0 by the level and by where Mario is. Only Dire, Dire
//   Docks, Jolly Roger Bay, Big Boo's Haunt, Hazy Maze Cave and Wet-Dry World have rules.
//
// Header-only, with the standard library and `n64/sequence_pieces.h`.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "ultralib/n64/sequence_pieces.h"

namespace ultralib::n64::super_mario_64
{

// The sequences of the music, and the variation in bit 7 of a piece's sequence.
inline constexpr std::size_t kSequences = 0x23;
inline constexpr uint32_t kVariation = 0x80;

// The levels with rules, and the floats 100.0 and -300.0 for Mario's height.
inline constexpr uint32_t kLevelBigBoosHaunt = 4;
inline constexpr uint32_t kLevelHazyMazeCave = 7;
inline constexpr uint32_t kLevelWetDryWorld = 11;
inline constexpr uint32_t kLevelDireDireDocks = 23;
inline constexpr uint32_t kHeight100 = 0x42C80000;
inline constexpr uint32_t kHeightMinus300 = 0xC3960000;

// A place in a level: the level, the area, the room and Mario's height. 0 leaves the value of the game's state at the
// start, before any level: level 1, area 1, room 0 and Mario at (0, 0, 0). Level 1 has no rules.
struct Place
{
    uint32_t level = 0;
    uint32_t area = 0;
    uint32_t room = 0;
    uint32_t height = 0;
};

struct Piece
{
    uint32_t sequence; // With the variation in bit 7.
    uint32_t setup;    // The audio set-up of the sound reset. 0 needs no reset: the game starts in set-up 0.
    bool player1;
    uint32_t volume;  // Player 1's volume, or 0 for the sequence's.
    uint32_t variant; // Tells apart the pieces of one sequence.
    Place place;
};

// Each piece that requires the levels' rules puts Mario in one place. The place picks its arrangement. The rules and
// the places:
// - Dire, Dire Docks (level 23). In area 1 with x under -800, or with y of -2000 or more and x under 470, channels 0,
//   1, 6, 9, 10 and 11 fade out. In area 2 with y of 100 or more, every channel plays. Anywhere else, channels 6, 9, 10
//   and 11 fade out. The pieces use area 1 at (0, 0, 0), area 2 at (0, 0, 0) and area 2 at a height of 100. Jolly
//   Roger Bay's rules pick the same three arrangements with the same set-up. They make no other pieces.
// - Big Boo's Haunt (level 4). In rooms 10 and 13, channels 4 to 6 fade out. Elsewhere every channel plays. The pieces
//   use room 0 and room 13.
// - Hazy Maze Cave (level 7). Channel 3 fades out where x is 0 or more and y is under -203, and where x is under 0 and
//   y is under -2400. Channel 8 fades out elsewhere. The pieces use (0, 0, 0) and a height of -300.
// - Wet-Dry World (level 11). Channel 3 fades out in area 2, and in area 1 below a height of -670. Channel 8 fades out
//   elsewhere. The pieces use area 1 at (0, 0, 0) and area 2.
// The other levels that play sequence 0x0C have no rules, and every channel plays there: the Shifting Sand Land
// pyramid, the igloo of Snowman's Land, Tiny-Huge Island's inside and the Cavern of the Metal Cap.
//
// The set-ups follow the levels' scripts. The jingles and the cap and event music play in the set-up of whatever level
// the player is in. Those pieces use set-up 0, the set-up of most levels, unless they play in one place only. Set-ups 5
// and 6 have the reverbs of 0 and 1. 0 and 1 therefore also stand for the levels with set-ups 5 and 6.
//
// The first piece of each sequence is the one that the game plays first or most.

// clang-format off
inline constexpr Piece kPieces[] = {
    {0x01, 0, true,  0,  0, {}},
    {0x02, 0, false, 0,  0, {}},
    {0x02 | kVariation, 0, false, 0, 0, {}}, // With the variation, after a game over.
    {0x03, 0, false, 0,  0, {}},
    {0x04, 1, false, 0,  0, {}},
    {0x05, 3, false, 0,  0, {.level = kLevelDireDireDocks, .area = 1}}, // Without channels 0, 1, 6, 9, 10 and 11.
    {0x05, 3, false, 0,  1, {.level = kLevelDireDireDocks, .area = 2}}, // Without channels 6, 9, 10 and 11.
    {0x05, 3, false, 0,  2, {.level = kLevelDireDireDocks, .area = 2, .height = kHeight100}}, // All channels.
    {0x05 | kVariation, 3, false, 0, 0, {}}, // With the variation, in the Secret Aquarium.
    {0x06, 0, false, 0,  0, {}},
    {0x06, 4, false, 0,  1, {}}, // Inside the volcano.
    {0x07, 2, false, 0,  0, {}},
    {0x08, 0, false, 0,  0, {}},
    {0x09, 1, false, 0,  0, {}},
    {0x09, 0, false, 0,  1, {}}, // In Rainbow Ride and three secret courses.
    {0x0A, 6, false, 0,  0, {.level = kLevelBigBoosHaunt}}, // Indoors.
    {0x0A, 6, false, 0,  1, {.level = kLevelBigBoosHaunt, .room = 13}}, // Outdoors.
    {0x0B, 0, true,  0,  0, {}},
    {0x0C, 4, false, 0,  0, {}}, // All channels.
    {0x0C, 4, false, 0,  1, {.level = kLevelHazyMazeCave}}, // Without channel 8.
    {0x0C, 4, false, 0,  2, {.level = kLevelHazyMazeCave, .height = kHeightMinus300}}, // Without channel 3.
    {0x0C, 3, false, 0,  3, {.level = kLevelWetDryWorld, .area = 1}}, // Without channel 8, in Wet-Dry World.
    {0x0C, 3, false, 0,  4, {.level = kLevelWetDryWorld, .area = 2}}, // Without channel 3, in Wet-Dry World.
    {0x0D, 0, false, 0,  0, {}},
    {0x0E, 0, false, 0,  0, {}},
    {0x0F, 0, false, 0,  0, {}},
    {0x10, 0, true,  0,  0, {}},
    {0x11, 0, false, 0,  0, {}},
    {0x12, 0, true,  0,  0, {}},
    {0x13, 6, true,  78, 0, {}},
    {0x14, 0, true,  0,  0, {}},
    {0x15, 0, true,  0,  0, {}},
    {0x16, 0, false, 0,  0, {}},
    {0x17, 2, true,  0,  0, {}},
    {0x18, 1, true,  0,  0, {}},
    {0x19, 2, false, 0,  0, {}},
    {0x1A, 7, false, 0,  0, {}},
    {0x1B, 0, true,  0,  0, {}},
    {0x1C, 1, true,  0,  0, {}},
    {0x1D, 0, false, 0,  0, {}},
    {0x1E, 0, false, 0,  0, {}},
    {0x1F, 2, false, 0,  0, {}},
    {0x20, 0, false, 0,  0, {}},
    {0x21, 0, false, 0,  0, {}},
    {0x22, 0, false, 0,  0, {}},
};
// clang-format on

// The audio set-up of each sequence, by its number: that of its first piece. A sequence without a piece has set-up 0.
constexpr std::array<uint8_t, kSequences> FirstSetups()
{
    return FirstOfEachSequence<kSequences, uint8_t>(
        kPieces, [](const Piece& piece) { return piece.sequence & ~kVariation; },
        [](const Piece& piece) { return static_cast<uint8_t>(piece.setup); });
}

} // namespace ultralib::n64::super_mario_64
