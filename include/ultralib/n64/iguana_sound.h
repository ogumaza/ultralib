// SPDX-License-Identifier: MIT

// Iguana Entertainment's sound files. Every field is big-endian.
//
// The games keep their data in containers. A container starts with a count of sections, then the offset of each
// section and the offset of the container's end, each from the container's first byte. A section runs from its offset
// up to the next one.
//
// A sound file is a container of two sections:
//
//     the numbers: a word that the music code doesn't read, the count of items, then each item's number, in rising
//                  order. The game's code asks for an item by its number.
//     the items:   a container of two sections for each item, in the order of the numbers. The first is the item's
//                  record of 8 bytes: its volume as a word, its fade as the upper 16 bits of a float, and two bytes
//                  that the music code doesn't read. The second is the item's data.
//
// A song's data is a compressed MIDI file (midi.h), stored as it is. The music code in South Park (USA) gives the
// compressed sequence player of libultra the song's volume through IguanaMusicVolume (the code at 0x002732F4), and
// fades the song out over the record's fade in seconds when it stops the song (0x00273458). Other items, such as the
// sound clips of a game's speech, have data in other forms.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ultralib::n64
{

// The sections of the container at the start of `data`. A container whose offsets leave `data` or run backwards throws
// xsflib::FormatError.
std::vector<std::span<const uint8_t>> ReadIguanaContainer(std::span<const uint8_t> data);

struct IguanaSoundItem
{
    uint32_t number = 0;
    int32_t volume = 0;
    float fade_seconds = 0.0F;
    std::span<const uint8_t> data;
};

// Reads the sound file at the start of `data`. The items point into `data`, and `data` must outlive them. A
// damaged file throws xsflib::FormatError.
std::vector<IguanaSoundItem> ReadIguanaSoundFile(std::span<const uint8_t> data);

// The game's music setting at boot, out of 256: half way.
constexpr uint16_t kIguanaDefaultMusicSetting = 0x80;

// The volume that the music code gives the sequence player for a song of volume `volume`, with the game's music
// setting `setting` out of 256. The code works in single precision: the setting times 1/256, times 0.01, times the
// song's volume, times 32767, cut to a whole number.
int16_t IguanaMusicVolume(int32_t volume, uint16_t setting);

} // namespace ultralib::n64
