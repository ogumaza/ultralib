// SPDX-License-Identifier: MIT

// Paper Mario (USA): the effect of the first bus when the game starts a song. A song's commands set the effect of a
// bus. Nothing resets a bus between songs, so a song that sets no effect at its start plays through the effect of the
// song before it. These tables give that effect for each such version of a song. A version is the composition that the
// game's start call picks, from 0.
//
// The effect numbers are the engine's: 0 no effect, 1 the small room, 2 and 10 the big room, 3 the chorus, 4 the flange
// and 5 the echo. With no effect, the bus mixes its send straight into the output.
//
// Addresses come from the game's code in the image and from runs of that code.

#pragma once

#include <array>
#include <cstdint>

namespace ultralib::n64
{

// The engine's word in the sound globals that requests an effect for the first bus: the effect in the top byte, and
// the flag of a request. A song's command makes the same request, and the audio engine then applies it.
inline constexpr uint32_t kPaperMarioEffectRequest = 0x801D57E0;
inline constexpr uint32_t kPaperMarioEffectRequested = 0x00010000;
inline constexpr int kPaperMarioEffectShift = 24;

// No effect on the bus.
inline constexpr uint8_t kPaperMarioNoEffect = 0;

// The effect that a version of a song starts with.
struct PaperMarioStartEffect
{
    uint8_t song = 0;
    uint8_t version = 0;
    uint8_t effect = 0;
};

// The versions that set no effect at their start. Where the game starts a version after more than one song, or never
// starts it, the effect here is a choice.
// - Normal Battle (song 0x02) keeps the effect of the field song that played before the battle. The function at
//   0x8014AEF8 pushes the field song and starts the battle song. The battle song sets no effect. Of the game's areas
//   with enemies, 6.5 play the battle after effect 1, the small room. Another 6.5 play it after effect 5, the echo,
//   and 5 after effect 2 or 10, the big room. An area with two field songs counts half for each. The game's first
//   battles come after effect 1, on the roads around Goomba Village and Koopa Village. The versions therefore start
//   with effect 1. kPaperMarioOtherStarts lists the other effects.
// - Every change of song or version is a fresh start: the function at 0x8014A548 stops the playing song, then loads
//   and starts the requested one. Only a request for the playing song and version leaves the song as it is
//   (0x8014A7E0). A version that sets no effect at its start therefore keeps the effect of the song that played before
//   it.
// - The scripts start the first version of Raphael Raven (song 0x28) at 0xB805F8 and 0xB80674 in the tree, at 0xB83860
//   when a save in the tree loads, and at 0xB85C3C outside the tree. The game first starts it after Deep Jungle. Deep
//   Jungle's song sets effect 2. kPaperMarioOtherStarts lists the other states.
// - Four versions set their effect in a later phrase: the second of 0x70, the first of 0x79, the second of 0x83 and
//   the second of 0x91. Three of them start after one song only, and they start with that song's effect. The script
//   at 0xAB426C starts the second version of 0x70 after the script at 0xAB3320 starts song 0x78. Song 0x78 sets effect
//   10. The script at 0xD02568 starts the first version of 0x79 in Shiver City. Shiver City's song, 0x38, sets effect
//   10. The version sets effect 1 at 26 s. The script at 0x92D8EC starts the second version of 0x83 after Dry Dry
//   Desert. Dry Dry Desert's song, 0x17, sets effect 1. The version sets effect 5 at 14 s.
// - No code starts the other versions in this table. They start with the effect of the song's first version.
inline constexpr std::array<PaperMarioStartEffect, 42> kPaperMarioStartEffects = {{
    {0x01, 1, 1},  {0x02, 0, 1}, {0x02, 1, 1},  {0x02, 2, 1},  {0x02, 3, 1},  {0x05, 2, 5},  {0x0E, 1, 10},
    {0x14, 2, 5},  {0x19, 1, 2}, {0x1B, 2, 2},  {0x1C, 1, 10}, {0x1E, 2, 5},  {0x24, 1, 1},  {0x25, 1, 2},
    {0x28, 0, 2},  {0x28, 2, 2}, {0x2A, 1, 2},  {0x2C, 1, 10}, {0x37, 1, 5},  {0x39, 1, 10}, {0x3F, 2, 1},
    {0x48, 1, 1},  {0x49, 1, 1}, {0x50, 1, 10}, {0x56, 1, 10}, {0x57, 1, 5},  {0x5A, 1, 5},  {0x5B, 2, 1},
    {0x60, 1, 1},  {0x66, 2, 5}, {0x67, 1, 5},  {0x6D, 2, 5},  {0x6E, 1, 10}, {0x70, 1, 10}, {0x79, 0, 10},
    {0x7A, 1, 10}, {0x7D, 1, 1}, {0x7F, 1, 10}, {0x80, 1, 1},  {0x83, 1, 1},  {0x91, 1, 5},  {0x96, 2, 10},
}};

// A song that the game also starts after another effect, in many areas each: the game starts its first `versions`
// versions with `effect` too.
struct PaperMarioOtherStart
{
    uint8_t song = 0;
    uint8_t versions = 0;
    uint8_t effect = 0;
};

// The encounter code at 0x8004166C to 0x800416BC starts the first three versions of Normal Battle (song 0x02), by who
// strikes first. Its other effects are 5, the echo, and 2, the big room. The rows after those two come from Raphael
// Raven's states (song 0x28):
// - Raphael Raven follows Yoshi's Village (song 0x26, with effect 1) when the player comes from the village while
//   Raphael waits for Mario. It follows the file select's song (0x69, with effect 3, the chorus) when a save in the
//   tree loads.
// - After a battle, the function at 0x8014AE6C restores the field song and requests the effects that the song has
//   set. A song that has set none requests effect 0, no effect. Raphael Raven then plays on with no effect after a
//   battle outside the tree, in the map whose script at 0xB85C3C starts the song. The next battle there starts Normal
//   Battle with no effect.
// - Raphael Raven keeps playing outside the tree while Raphael waits for Mario. A battle there after a save in the
//   tree loads starts Normal Battle with effect 3.
inline constexpr std::array<PaperMarioOtherStart, 7> kPaperMarioOtherStarts = {{
    {0x02, 3, 5},
    {0x02, 3, 2},
    {0x02, 3, kPaperMarioNoEffect},
    {0x02, 3, 3},
    {0x28, 1, 1},
    {0x28, 1, 3},
    {0x28, 1, kPaperMarioNoEffect},
}};

} // namespace ultralib::n64
