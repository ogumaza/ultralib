// SPDX-License-Identifier: MIT

// Ubi Soft's SND library on libultra's ALSeqPlayer. The library reads standard MIDI files itself and sends the player
// one event at a time through alSeqpSendMidi. No ALSeq is ever attached to the player. The addresses below are those
// of Donald Duck: Goin' Quackers (USA).
//
// The reader (0x800B1528) runs once an audio frame, from the tick at 0x800A8F34. The tick turns the frame's samples
// into microseconds at 22,050 Hz in single precision, reads events until one lies past the frame, and keeps that one
// for a later frame. The game's frames last 320 or 480 samples. The tick sends each event with an offset in ticks from
// the start of the frame. The reader treats events in two ways:
//
// - Timed events go out at their time: notes, polyphonic pressure, pitch bends and the sustain pedal (CC64). A program
//   change is timed too, but the tick doesn't send it.
// - The reader acts on CC7, CC10, CC91, programs and tempos at once, when it reads them. It sends the controllers and
//   programs with no offset: at the start of the frame of the timed event before them. A tempo counts from that event
//   on. The reader drops the other controllers, channel pressure, system exclusives and other meta events.
//
// A program change of 0, or an end of track, ends the file. The tick then waits for the next frame, unless the file's
// end already lies past the frame. It turns every held note off and recentres every bent channel, reloads the list's
// next file and goes on. The loader sets each channel's CC7, CC10 and CC91 to their values at a file's start. The top
// of the tick's loop then sends each of the three that differs from what the library last sent (0x800B084C). A list's
// first file sends none of them, and a later pass of the loop can send some.
//
// Ubi's records of 26 bytes that start with "MTHXVER1" (0x800B0D88) come before MIDI files in a list. A record sets a
// factor for the tempos, mutes channels, and gives each channel a scale for CC7 and offsets for CC10 and CC91. Its
// settings stay until the next record. The record's last bytes are a program change of 0, which ends it at once.
//
// Each song is a list of files (0x800A38CC and 0x800A3710). The list plays its files in order and goes back to an item
// at its end. An item can repeat a stretch of the list: the stretch runs from an item that marks its start to an item
// that marks its end, and plays its count of extra times.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "xsflib/known_bugs.h"

#include "ultralib/n64/known_bugs.h"
#include "ultralib/n64/midi.h"

namespace ultralib::n64
{

// The rate that Ubi's tick turns samples into microseconds with (0x800E1AA4), whatever the output rate.
constexpr int kUbiTickRate = 22050;

// The game's code doubles every sample of each finished audio buffer before the audio interface plays it (0x800A693C,
// in the handler of a finished audio task at 0x800A6888). The doubling has no saturation: a mix above half scale
// wraps.
constexpr double kUbiOutputGain = 2.0;

// One of Ubi's records of channel settings.
struct UbiHeader
{
    // Divides every tempo's beats a minute by 100 (0x800C54EC).
    uint16_t tempo_percent = 100;

    // The effect that the record picks for the auxiliary bus (0x800A7988).
    uint8_t effect = 0;

    // A bit for each channel that the reader mutes: its notes go out with a velocity of 0.
    uint16_t mutes = 0;

    // Each channel's scale of CC7, out of 128 (0x800DCCF8), and the offsets that the reader adds to CC10 (0x800DCD18)
    // and to CC91 (0x800DCD08).
    std::array<uint8_t, 16> volume_scales = {};
    std::array<int8_t, 16> pan_offsets = {};
    std::array<int8_t, 16> effect_offsets = {};

    // The events after the record, which the reader goes on with.
    std::vector<MidiEvent> events;
};

// Whether `file` starts with one of Ubi's records.
bool IsUbiHeader(std::span<const uint8_t> file);

// Reads the record at the start of `file`. A record that runs past `file` throws xsflib::FormatError.
UbiHeader ParseUbiHeader(std::span<const uint8_t> file);

// The beats a minute that the reader takes from a tempo event's microseconds a beat (0x800B1690), with the record's
// factor (0x800B0F2C). Both steps round towards zero.
int UbiBeatsPerMinute(uint32_t microseconds_per_beat, float tempo_factor);

// The microseconds of a tick at `beats_per_minute` for a file of `division` ticks a beat, in single precision
// (0x800B0F9C).
float UbiMicrosecondsPerTick(int beats_per_minute, int division);

// What the library sets for a song's volume byte (0x800A8650). Above a level, the player's volume stays at its top and
// the reader scales the velocities instead, out of 128.
struct UbiLevel
{
    int player_volume = 0x7FFF;
    int velocity_scale = 0x80;
};

UbiLevel UbiMusicLevel(int volume);

// An item of a list: a file, and the marks of a stretch that repeats.
struct UbiListItem
{
    std::size_t file = 0;
    bool repeat_start = false;
    bool repeat_end = false;
    int32_t repeats = 0; // the extra times that a stretch from this item plays
};

// The items in the order that a list plays them: the items up to the loop, then the loop, which repeats for ever.
struct UbiListOrder
{
    std::vector<std::size_t> intro;
    std::vector<std::size_t> loop;
};

// Plays the list `items`, which goes back to item `loop_to` after its last.
UbiListOrder WalkUbiList(std::span<const UbiListItem> items, std::size_t loop_to);

// The tick's microseconds of an audio frame of the game's average length at `output_rate`: a video field at the
// hardware's rate.
double UbiFrameMicroseconds(uint32_t output_rate);

struct UbiPlaySettings
{
    int velocity_scale = 0x80; // UbiLevel's velocity scale

    // The game's stereo setting (0x800C46E4). In mono, every pan is the centre.
    bool stereo = true;

    // The length of an audio frame in the tick's microseconds. The game makes one frame a video field. Its frames last
    // 320 or 480 samples: 368.6 on average at the hardware's 59.826 fields a second. An N64 PSF rip runs the legacy
    // players' fields, and its frames average 367.4 samples.
    double frame_microseconds = 0.0;

    xsflib::KnownBugs bugs;
};

// The events that the player receives from a list, in one track, at `division` ticks a beat. The tempo events give
// the reader's beats a minute (UbiBeatsPerMinute with a factor of 1). The track loops for ever through a compressed
// loop start and loop end (midi.h), unless the list has no loop.
struct UbiSong
{
    std::vector<MidiEvent> events;
    int division = 0;

    // Whether the conversion plays the fix of kUbiEarlyControllers anywhere.
    bool fixed_early_controllers = false;
};

// Plays the files of a list, from `files`: the files of the intro, then those of the loop from `loop_start` on. A
// `loop_start` at the end of `files` plays the files once. The frames all last `settings.frame_microseconds`. The song
// loops through the first pass of the loop's files that the next pass plays call for call, and the passes before it go
// into the intro. A pass starts after the controllers that the library sends at the load of the loop's first file. The
// rule requires each pass to start with a record. A record ends at once and waits for the next frame, so each pass
// starts at a frame's start, and the frames fall the same way in each. The loop of each of Goin' Quackers' 43 lists
// starts with a record. Where no two passes agree, the song loops through the second. A file that is neither a record
// nor a standard MIDI file throws xsflib::FormatError.
UbiSong PlayUbiFiles(std::span<const std::span<const uint8_t>> files, std::size_t loop_start,
                     const UbiPlaySettings& settings);

// The functions through which the library feeds the player: alSeqpSendMidi (0x80004C70), and alSeqpSetChlProgram,
// alSeqpSetChlVol, alSeqpSetChlPan and alSeqpSetChlFXMix (0x80004E20, 0x80004D90, 0x80004D40 and 0x80004CF0).
enum class UbiCallKind : uint8_t
{
    kSendMidi,
    kProgram,
    kVolume,
    kPan,
    kEffect,
};

// A call that feeds the player, in the frame of its call of the tick.
struct UbiCall
{
    friend bool operator==(const UbiCall&, const UbiCall&) = default;

    int64_t frame = 0; // the call of the tick, from 0
    UbiCallKind kind = UbiCallKind::kSendMidi;

    // alSeqpSendMidi's offset into the frame in the player's ticks, and the player's microseconds a tick (player +
    // 0x24). The other calls have neither.
    int32_t offset = 0;
    uint32_t tick_microseconds = 0;

    // alSeqpSendMidi's status and data bytes. The other calls give the channel and the value.
    uint8_t status = 0;
    uint8_t data1 = 0;
    uint8_t data2 = 0;
};

// The calls that the library makes, with the song's tick of each (the tick that PlayUbiFiles gives the call's event),
// and the calls of the tick that it took, up to the one where the files ran out.
struct UbiCallLog
{
    std::vector<UbiCall> calls;
    std::vector<int64_t> ticks;
    std::size_t frames = 0;
};

// Plays the files of a list, as PlayUbiFiles does, for frames of `frame_samples` samples each at the tick's rate: a
// frame for each call of the tick. The loop plays until the frames run out. A file that is neither a record nor a
// standard MIDI file throws xsflib::FormatError.
UbiCallLog UbiCalls(std::span<const std::span<const uint8_t>> files, std::size_t loop_start,
                    std::span<const uint32_t> frame_samples, const UbiPlaySettings& settings);

} // namespace ultralib::n64
