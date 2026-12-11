// SPDX-License-Identifier: MIT

#include "ultralib/sequence_export/n64/games.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

#include "xsflib/text.h"

#include "ultralib/n64/super_mario_64_pieces.h"
#include "ultralib/n64/wave_race_64_pieces.h"

namespace ultralib::sequence_export::n64
{
namespace
{

using ultralib::n64::AlEffect;
using ultralib::n64::AlSynthForm;
using ultralib::n64::UbiListItem;

// The table of the game's code that gives each song a volume. A run of the game's code holds it at 0x80024358. The
// image keeps it compressed.
constexpr std::array<uint16_t, 64> kGoldenEyeVolumes = {
    0x6665, 0x7332, 0x7332, 0x7998, 0x7332, 0x5998, 0x6665, 0x6665, 0x6665, 0x6665, 0x7332, 0x6665, 0x7332,
    0x6665, 0x6665, 0x7332, 0x7332, 0x6665, 0x3FFF, 0x6665, 0x6665, 0x3FFF, 0x6665, 0x6665, 0x6665, 0x6665,
    0x6665, 0x7998, 0x6665, 0x5998, 0x6665, 0x6665, 0x6665, 0x6665, 0x6665, 0x6665, 0x6665, 0x5998, 0x6665,
    0x3332, 0x6665, 0x7332, 0x7332, 0x5998, 0x7332, 0x6665, 0x6665, 0x6665, 0x6665, 0x6665, 0x6665, 0x6665,
    0x6CCB, 0x6665, 0x6665, 0x6665, 0x6665, 0x6665, 0x6665, 0x6665, 0x7332, 0x6665, 0x7332, 0x7998,
};

// The sequences that hold only the games' sound effects.
constexpr std::array<std::size_t, 1> kFirstSequenceIsEffects = {0};

// A session for each of `reverbs`, with that reverb alone.
template <std::size_t N>
constexpr std::array<EadSession, N> SessionForEachReverb(const std::array<ultralib::n64::EadMiddleReverb, N>& reverbs)
{
    std::array<EadSession, N> sessions{};
    for (std::size_t i = 0; i < N; i++)
    {
        sessions[i].reverbs = std::span(reverbs).subspan(i, 1);
    }

    return sessions;
}

// The level scripts ask for the title screen's and the water levels' sequences with bit 7 set in two places: 0x269FF8
// and 0x46C2CC in the image. The game's call passes that bit to the sequences' variation commands. The table of each
// level's music dynamics fades sets of channels to nothing, by where Mario is. Near the merry-go-round, the call at
// 0x802C5C10 plays sequence 0x13 through the game's function at 0x80321E48, on the second player at a volume of 78.
// The function at 0x80320F68 sets the table's volume for the first player's sequence. It returns at 0x80320F94 for
// sequence 0x1A before it reads the table. The credits therefore keep the 85 that their script sets.
constexpr std::array kSuperMario64Tracks = {
    EadTrack{.sequence = 0x02}, // the title screen
    EadTrack{.sequence = 0x02, .variation = -128},
    EadTrack{.sequence = 0x05}, // the water levels
    EadTrack{.sequence = 0x05, .silent_channels = 0x0E40},
    EadTrack{.sequence = 0x05, .silent_channels = 0x0E43},
    EadTrack{.sequence = 0x05, .variation = -128},
    EadTrack{.sequence = 0x05, .variation = -128, .silent_channels = 0x0E40},
    EadTrack{.sequence = 0x05, .variation = -128, .silent_channels = 0x0E43},
    EadTrack{.sequence = 0x0A},                            // Big Boo's Haunt, indoors
    EadTrack{.sequence = 0x0A, .silent_channels = 0x0070}, // Big Boo's Haunt, outdoors
    EadTrack{.sequence = 0x0C},                            // the underground levels
    EadTrack{.sequence = 0x0C, .silent_channels = 0x0100},
    EadTrack{.sequence = 0x0C, .silent_channels = 0x0008},
    EadTrack{.sequence = 0x13, .song_volume = 78},
    EadTrack{.sequence = 0x1A, .song_volume = 85},
};

// Super Mario 64's audio set-ups, from the table at 0x803332A0 (image offset 0xEE2A0): the reverb's window, in units of
// 64 samples, and its gain. Each sequence plays in the set-up of its first piece.
constexpr std::array<ultralib::n64::EadMiddleReverb, 8> kSuperMario64Reverbs = {{
    {.window = 48, .gain = 0x2FFF},
    {.window = 40, .gain = 0x47FF},
    {.window = 64, .gain = 0x2FFF},
    {.window = 56, .gain = 0x3FFF},
    {.window = 48, .gain = 0x4FFF},
    {.window = 48, .gain = 0x2FFF},
    {.window = 40, .gain = 0x47FF},
    {.window = 32, .gain = 0x37FF},
}};

constexpr auto kSuperMario64Sessions = SessionForEachReverb(kSuperMario64Reverbs);

constexpr auto kSuperMario64Setups = ultralib::n64::super_mario_64::FirstSetups();

// Super Mario 64 (USA). The game's code plays a sequence at the volume that its table of 34 bytes at 0xEE188 gives.
// Each script sets the same volume again, except the script of sequence 0x1A (see the tracks). The game's call gives a
// sequence a variation of 0 unless it asks for another.
constexpr EadProfile kSuperMario64 = {.engine = ultralib::n64::EadEngine::kEarly,
                                      .output_rate = 32006.0,
                                      .wave_rate = 32006.0,
                                      .updates_per_frame = 4,
                                      .song_volumes = 0xEE188,
                                      .song_volumes_count = 34,
                                      .effect_sequences = kFirstSequenceIsEffects,
                                      .variation = 0,
                                      .tracks = kSuperMario64Tracks,
                                      .sessions = kSuperMario64Sessions,
                                      .sequence_sessions = kSuperMario64Setups};

// Mario Kart 64's reverbs, from the table at 0x800EA4D0 (image offset 0xEB0D0). The game's sessions at 0x800EA4D8 take
// the first, except session 5. The function at 0x800CA008 picks session 5 for Mario Raceway and Luigi Raceway, courses
// 0 and 8, and session 4 for the other courses. Sequence 3 plays first on Luigi Raceway, the first course of the first
// cup, and gets the second reverb. The game's table of each course's music is at 0x802B9204.
constexpr std::array<ultralib::n64::EadMiddleReverb, 2> kMarioKart64Reverbs = {{
    {.window = 0x28, .gain = 0x4FFF},
    {.window = 0x14, .gain = 0x5FFF},
}};

constexpr auto kMarioKart64Sessions = SessionForEachReverb(kMarioKart64Reverbs);

constexpr std::array<uint8_t, 4> kMarioKart64SequenceSessions = {0, 0, 0, 1};

// Mario Kart 64 (USA). The game asks for 26800 samples a second, and the video interface's divider gives 26807.
constexpr EadProfile kMarioKart64 = {.engine = ultralib::n64::EadEngine::kMiddle,
                                     .output_rate = 26807.0,
                                     .wave_rate = 32000.0,
                                     .updates_per_frame = 3,
                                     .levels = EadLevels::kVolumesSquared,
                                     .effect_sequences = kFirstSequenceIsEffects,
                                     .sessions = kMarioKart64Sessions,
                                     .sequence_sessions = kMarioKart64SequenceSessions};

// Wave Race 64's reverbs, from the table at 0x800EC830 (image offset 0xA7030). The game's sessions at 0x800EC884 take
// them: sessions 0 and 10, at 32000 samples a second, the first three. Sessions 1 to 9, at 26900, two each from the
// fourth on. The video interface's divider gives 26896.
constexpr std::array<ultralib::n64::EadMiddleReverb, 21> kWaveRace64Reverbs = {{
    {.window = 0x08, .gain = 0x3FFF},
    {.downsample = 4, .window = 0x18, .gain = 0x2FFF},
    {.window = 0x20, .gain = 0x4FFF},
    {.window = 0x08, .gain = 0x3FFF},
    {.window = 0x40, .gain = 0x2FFF},
    {.window = 0x08, .gain = 0x3FFF},
    {.window = 0x40, .gain = 0x2FFF},
    {.window = 0x08, .gain = 0x3FFF},
    {.window = 0x50, .gain = 0x2FFF},
    {.window = 0x08, .gain = 0x3FFF},
    {.downsample = 4, .window = 0x10, .gain = 0x3FFF},
    {.window = 0x10, .gain = 0x4FFF},
    {.downsample = 4, .window = 0x18, .gain = 0x4FFF},
    {.window = 0x08, .gain = 0x3FFF},
    {.downsample = 4, .window = 0x0C, .gain = 0x1FFF},
    {.window = 0x08, .gain = 0x3FFF},
    {.window = 0x20, .gain = 0x4FFF},
    {.window = 0x08, .gain = 0x3FFF},
    {.window = 0x30, .gain = 0x3FFF},
    {.window = 0x10, .gain = 0x3FFF},
    {.downsample = 4, .window = 0x18, .gain = 0x2FFF},
}};

// A course's session at 26900 samples a second, with the two reverbs from `first` on.
constexpr EadSession WaveRace64Course(std::size_t first)
{
    return {.reverbs = std::span(kWaveRace64Reverbs).subspan(first, 2), .output_rate = 26896.0};
}

// Sessions 0 to 10 (ultralib/n64/wave_race_64_pieces.h). The menus play in session 0. The game sets it before its first
// music (0x800C2304). Course c plays in session c + 1, and the ending in session 10, with session 0's reverbs.
constexpr std::array<EadSession, 11> kWaveRace64Sessions = {{
    {.reverbs = std::span(kWaveRace64Reverbs).subspan(0, 3)},
    WaveRace64Course(3),
    WaveRace64Course(5),
    WaveRace64Course(7),
    WaveRace64Course(9),
    WaveRace64Course(11),
    WaveRace64Course(13),
    WaveRace64Course(15),
    WaveRace64Course(17),
    WaveRace64Course(19),
    {.reverbs = std::span(kWaveRace64Reverbs).subspan(0, 3)},
}};

constexpr auto kWaveRace64SequenceSessions = ultralib::n64::wave_race_64::FirstSessions();
constexpr auto kWaveRace64PlayerVolumes = ultralib::n64::wave_race_64::FirstPlayerVolumes();

// Whether Wave Race 64 starts the sequence of `piece` in more than one way: the course music, with the race start's
// variation and with the restart's.
constexpr bool WaveRace64PieceIsTrack(const ultralib::n64::wave_race_64::Piece& piece)
{
    const auto same_sequence = [&piece](const ultralib::n64::wave_race_64::Piece& other)
    {
        return other.sequence == piece.sequence;
    };

    return std::ranges::count_if(ultralib::n64::wave_race_64::kPieces, same_sequence) > 1;
}

// A track for each piece of a sequence that the game starts in more than one way, with the piece's variation.
constexpr auto kWaveRace64Tracks = []()
{
    constexpr auto kCount =
        static_cast<std::size_t>(std::ranges::count_if(ultralib::n64::wave_race_64::kPieces, WaveRace64PieceIsTrack));
    std::array<EadTrack, kCount> tracks = {};
    std::size_t next = 0;
    for (const ultralib::n64::wave_race_64::Piece& piece : ultralib::n64::wave_race_64::kPieces)
    {
        if (WaveRace64PieceIsTrack(piece))
        {
            tracks[next] = {.sequence = piece.sequence, .variation = piece.variation};
            next++;
        }
    }

    return tracks;
}();

// Wave Race 64 (USA, Rev 1). The functions that start a sequence set the player's scale: 0.55 on players 1 and 2, 0.7
// on player 3 (n64/wave_race_64_pieces.h). A sequence that no piece names takes player 1's scale. The course music has
// a track for the race start's variation and one for the restart's.
constexpr EadProfile kWaveRace64 = {.engine = ultralib::n64::EadEngine::kMiddle,
                                    .output_rate = 32006.0,
                                    .wave_rate = 32000.0,
                                    .updates_per_frame = 4,
                                    .levels = EadLevels::kEnvelopeSquared,
                                    .standard_microcode = true,
                                    .player_volume = ultralib::n64::wave_race_64::kPlayer1Volume,
                                    .sequence_player_volumes = kWaveRace64PlayerVolumes,
                                    .effect_sequences = kFirstSequenceIsEffects,
                                    .tracks = kWaveRace64Tracks,
                                    .sessions = kWaveRace64Sessions,
                                    .sequence_sessions = kWaveRace64SequenceSessions};

// Sound effects, the nature sounds that the game's code runs through ports, and a list of effects for cutscenes.
constexpr std::array<std::size_t, 3> kOcarinaOfTimeEffects = {0x00, 0x01, 0x6D};

// The game's code tells Hyrule Field's script through port 2 what the player is doing: 0 while the player moves, 1 with
// enemies near and 2 while the player stands still. It sets channel volumes in Lon Lon Ranch's sequence by the player's
// distance from Malon: her voice on two channels and a melody on another. Far from her, the two channels of her voice
// go silent. Close to her, the melody's channel does.
//
// The file select starts sequence 0x57 with 1 for port 7. Sequence 0x57 points to sequence 0x28. With the port at 1,
// the sequence leaves out the harp's introduction. The Great Fairy's Fountain plays it with -1.
//
// Each room of Ganon's Tower calls the function at 0x800C5CD8 with a level, from 7 at the entrance to 0 in
// Ganondorf's lair. The game never plays sequence 0x2E without it. The function sets every channel's pan weight: 0x7F
// in the lair and 0 elsewhere. It then calls the function at 0x800C5D84 with the level's volume from the table at
// 0x80101F48. The entrance waits 2 game frames for that call. The second function sets the player's volume scale and
// writes a low-pass cutoff to IO port 4 of channel 15: 0x10 below a volume of 0x40, and otherwise a byte of
// ((volume - 0x40) / 4 + 1) * 16. That byte is 0 at 127. Each channel whose IO port 5 holds a value then gets a
// reverb from it. The tracks call the function on the 10th game frame, once the channels play. A game frame lasts 3
// audio frames.
constexpr int kGameFrame = 3;

constexpr EadGameCall GanonsTowerCall(int level)
{
    constexpr std::array<int, 8> kVolumes = {127, 80, 75, 73, 70, 68, 65, 60};
    const int volume = kVolumes[static_cast<std::size_t>(level)];
    const int cutoff = volume < 0x40 ? 0x10 : ((((volume - 0x40) >> 2) + 1) << 4) & 0xFF;

    return {.frame = 10 * kGameFrame,
            .volume_delay = level == 7 ? 2 * kGameFrame : 0,
            .pan_weight = level == 0 ? 0x7F : 0,
            .volume = volume,
            .io_channel = 15,
            .io_port = 4,
            .io_value = cutoff,
            .reverb_port = 5};
}

constexpr std::array kOcarinaOfTimeTracks = {
    EadTrack{.sequence = 0x02, .ports = EadPorts(2, 0)},
    EadTrack{.sequence = 0x02, .ports = EadPorts(2, 1)},
    EadTrack{.sequence = 0x02, .ports = EadPorts(2, 2)},
    EadTrack{.sequence = 0x2F},
    EadTrack{.sequence = 0x2F, .silent_channels = 0x0003},
    EadTrack{.sequence = 0x2F, .silent_channels = 0x2000},
    EadTrack{.sequence = 0x2E, .call = GanonsTowerCall(7)},
    EadTrack{.sequence = 0x2E, .call = GanonsTowerCall(6)},
    EadTrack{.sequence = 0x2E, .call = GanonsTowerCall(5)},
    EadTrack{.sequence = 0x2E, .call = GanonsTowerCall(4)},
    EadTrack{.sequence = 0x2E, .call = GanonsTowerCall(3)},
    EadTrack{.sequence = 0x2E, .call = GanonsTowerCall(2)},
    EadTrack{.sequence = 0x2E, .call = GanonsTowerCall(1)},
    EadTrack{.sequence = 0x2E, .call = GanonsTowerCall(0)},
    EadTrack{.sequence = 0x28},
    EadTrack{.sequence = 0x28, .ports = EadPorts(7, 1)},
};

// Sound effects, the nature sounds, and a sequence that only waits for the game's code to name another.
constexpr std::array<std::size_t, 3> kMajorasMaskEffects = {0x00, 0x01, 0x7A};

// The game's code writes the day, from 0, to a port. Some sequences leave out channels by it. A port also starts some
// scripts at dawn, with a piece of their own. Romani Ranch's sequence works as Lon Lon Ranch's does.
//
// The function at 0x801A3000 starts a song's fanfare and writes a value for Link's form to port 7. Fourteen fanfares
// play another arrangement for Goron, Zora and Deku Link (0x5C, 0x5D and 0x5E). Link's value, 0x35, plays as the port's
// -1 does. The file select starts sequence 0x18 with 1 there. The sequence then leaves out the harp's introduction.
constexpr std::array kMajorasMaskTracks = {
    EadTrack{.sequence = 0x02},
    EadTrack{.sequence = 0x02, .ports = EadPorts(0, 1)},
    EadTrack{.sequence = 0x1D, .ports = EadPorts(0, 1, 4, 0)},
    EadTrack{.sequence = 0x1D, .ports = EadPorts(0, 1, 4, 1)},
    EadTrack{.sequence = 0x1D, .ports = EadPorts(0, 1, 4, 2)},
    EadTrack{.sequence = 0x2F},
    EadTrack{.sequence = 0x2F, .silent_channels = 0x0003},
    EadTrack{.sequence = 0x2F, .silent_channels = 0x2000},
    EadTrack{.sequence = 0x4D, .ports = EadPorts(4, 0)},
    EadTrack{.sequence = 0x4D, .ports = EadPorts(4, 1)},
    EadTrack{.sequence = 0x54, .ports = EadPorts(4, 0)},
    EadTrack{.sequence = 0x54, .ports = EadPorts(4, 1)},
    EadTrack{.sequence = 0x54, .ports = EadPorts(4, 2)},
    EadTrack{.sequence = 0x18},
    EadTrack{.sequence = 0x18, .ports = EadPorts(7, 1)},
    EadTrack{.sequence = 0x32},
    EadTrack{.sequence = 0x32, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x32, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x32, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x33},
    EadTrack{.sequence = 0x33, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x33, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x33, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x34},
    EadTrack{.sequence = 0x34, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x34, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x34, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x35},
    EadTrack{.sequence = 0x35, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x35, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x35, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x47},
    EadTrack{.sequence = 0x47, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x47, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x47, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x48},
    EadTrack{.sequence = 0x48, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x48, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x48, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x49},
    EadTrack{.sequence = 0x49, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x49, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x49, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x4A},
    EadTrack{.sequence = 0x4A, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x4A, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x4A, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x51},
    EadTrack{.sequence = 0x51, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x51, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x51, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x5B},
    EadTrack{.sequence = 0x5B, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x5B, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x5B, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x5C},
    EadTrack{.sequence = 0x5C, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x5C, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x5C, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x5D},
    EadTrack{.sequence = 0x5D, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x5D, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x5D, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x5E},
    EadTrack{.sequence = 0x5E, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x5E, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x5E, .ports = EadPorts(7, 0x5E)},
    EadTrack{.sequence = 0x5F},
    EadTrack{.sequence = 0x5F, .ports = EadPorts(7, 0x5C)},
    EadTrack{.sequence = 0x5F, .ports = EadPorts(7, 0x5D)},
    EadTrack{.sequence = 0x5F, .ports = EadPorts(7, 0x5E)},
};

// Ocarina of Time's session 0, read in a run of the game's code from boot (the later engine's check). The first reverb
// is the same in every session.
constexpr std::array<ultralib::n64::EadLaterReverb, 2> kOcarinaOfTimeReverbs = {{
    {.window = 48, .decay = 0x3000, .send_gain = 0x3000},
    {.window = 32, .decay = 0x0800},
}};

constexpr std::array<EadSession, 1> kOcarinaOfTimeSessions = {{{.later_reverbs = kOcarinaOfTimeReverbs}}};

constexpr EadProfile kOcarinaOfTime = {.engine = ultralib::n64::EadEngine::kLater,
                                       .output_rate = 32006.0,
                                       .wave_rate = 32006.0,
                                       .updates_per_frame = 3,
                                       .levels = EadLevels::kVolumesSquared,
                                       .effect_sequences = kOcarinaOfTimeEffects,
                                       .tracks = kOcarinaOfTimeTracks,
                                       .sessions = kOcarinaOfTimeSessions};

// Majora's Mask's session 0, read in a run of the game's code from boot (the later engine's check). The first reverb is
// the same in every session.
constexpr std::array<ultralib::n64::EadLaterReverb, 2> kMajorasMaskReverbs = {{
    {.window = 48, .decay = 0x3000, .send_gain = 0x3000},
    {.window = 80, .decay = 0x1800, .low_pass_left = 11, .low_pass_right = 11},
}};

constexpr std::array<EadSession, 1> kMajorasMaskSessions = {{{.later_reverbs = kMajorasMaskReverbs}}};

constexpr EadProfile kMajorasMask = {.engine = ultralib::n64::EadEngine::kLaterMajora,
                                     .output_rate = 32006.0,
                                     .wave_rate = 32006.0,
                                     .updates_per_frame = 3,
                                     .levels = EadLevels::kVolumesSquared,
                                     .effect_sequences = kMajorasMaskEffects,
                                     .tracks = kMajorasMaskTracks,
                                     .sessions = kMajorasMaskSessions};

constexpr std::array<std::size_t, 40> kStadium2Effects = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D,
    0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B,
    0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,
};

// The game's music call at 0x80021ED8 changes the tempo of four sequences and masks channels of two others. It switches
// between the two versions of a masked sequence during play.
constexpr std::array kStadium2Tracks = {
    EadTrack{.sequence = 0x2E, .silent_channels = 0x3000},
    EadTrack{.sequence = 0x2E, .silent_channels = 0x07FF},
    EadTrack{.sequence = 0x49},
    EadTrack{.sequence = 0x49, .tempo_change = 17},
    EadTrack{.sequence = 0x5D},
    EadTrack{.sequence = 0x5D, .tempo_change = 40},
    EadTrack{.sequence = 0x65, .silent_channels = 0xFD00},
    EadTrack{.sequence = 0x65, .silent_channels = 0x021F},
    EadTrack{.sequence = 0x6D, .tempo_change = 4},
    EadTrack{.sequence = 0x73},
    EadTrack{.sequence = 0x73, .tempo_change = 20},
};

// Pokémon Stadium 2's session 1, the session after boot, read in a run of the game's code (the later engine's check).
// The first reverb is the same in sessions 0 to 3.
constexpr std::array<ultralib::n64::EadLaterReverb, 2> kStadium2Reverbs = {{
    {.window = 48, .decay = 0x3000, .send_gain = 0x3000},
    {.window = 48,
     .decay = 0x6000,
     .leak_right_to_left = 0x1000,
     .leak_left_to_right = 0x1000,
     .send_gain = 0x3000,
     .low_pass_left = 10,
     .low_pass_right = 10},
}};

constexpr std::array<EadSession, 1> kStadium2Sessions = {{{.later_reverbs = kStadium2Reverbs}}};

// The game's table at 0x878C0 gives each sequence's banks. Its code gives each sequence from 0x28 on a level out of
// 127, from the table at 0x80090138. A value above 127 there names an entry of the table at 0x800917F8. The player's
// scale is 0.81 of that level.
constexpr EadProfile kStadium2 = {.engine = ultralib::n64::EadEngine::kLaterMajora,
                                  .output_rate = 32006.0,
                                  .wave_rate = 32006.0,
                                  .updates_per_frame = 3,
                                  .levels = EadLevels::kVolumesSquared,
                                  .envelope_skip = true,
                                  .channel_layers = 6,
                                  .inverse_vibrato = true,
                                  .player_volume = 0.81,
                                  .player_levels = 0x90D38,
                                  .player_levels_indirect = 0x923F8,
                                  .first_player_level = 0x28,
                                  .player_level_count = 0x61,
                                  .effect_sequences = kStadium2Effects,
                                  .tracks = kStadium2Tracks,
                                  .sessions = kStadium2Sessions};

constexpr std::array kPuzzleLeagueBanks = {
    LibmusBankPlace{.first_song = 0, .pointers = 0x17C2A80, .samples = 0x17CA780},
    LibmusBankPlace{.first_song = 0x47, .pointers = 0x1C60AD0, .samples = 0x1C63BE0},
};

// The game's music setting starts at 0.55 of the player's full volume. Its code gives each song its byte of the table.
// Its synthesizer at 0x8021AA30 has the big room on the auxiliary bus, and the effect's filters keep a gain and taps of
// zero.
constexpr LibmusProfile kPuzzleLeague = {
    .output_rate = 22047,
    .effect = AlEffect::kBigRoom,
    .filters_stay_clear = true,
    .songs = 0xB5F30,
    .song_count = 72,
    .song_volumes = 0xB4BB0,
    .master_volume = 18021,
    .banks = kPuzzleLeagueBanks,
};

// The volumes that the game's code gives its songs, in a switch at 0x8004B658. Song 0x1D reads a word at 0x80078FB4.
// The word holds 112.
constexpr std::array<uint8_t, 76> kStadiumVolumes = {
    152, 104, 52, 68,  56,  52, 56,  120, 160, 80,  96,  56,  56,  72,  100, 96,  104, 96,  46,
    104, 88,  96, 96,  96,  96, 88,  96,  88,  96,  112, 101, 112, 112, 80,  72,  80,  72,  80,
    64,  88,  72, 120, 96,  96, 112, 96,  84,  88,  100, 96,  96,  96,  96,  84,  56,  56,  96,
    56,  104, 60, 96,  136, 96, 96,  80,  96,  128, 128, 144, 96,  96,  136, 112, 104, 168, 96,
};

// The game's code keeps the songs and their bank compressed in a directory. Each song is a file of the library's early
// form, and the library's early player plays it. That player holds a voice's volume at 0x7FFF after the master volume
// (0x8003B18C to 0x8003B1D8), and its envelopes count ticks whatever their speed (0x8003B630). The game gives the songs
// a master volume of 0x6FFF. Its synthesizer at 0x800FCB98, the word at 0x800786C4, is the compact form, with the big
// room on the auxiliary bus. It takes a rate of 32000 Hz, and the audio interface runs at 32006 Hz.
constexpr LibmusProfile kStadium = {
    .output_rate = 32006,
    .effect = AlEffect::kBigRoom,
    .form = AlSynthForm::kCompact,
    .early_form = true,
    .early_player = true,
    .directory = 0x15B5020,
    .song_volume_list = kStadiumVolumes,
    .master_volume = 0x6FFF,
};

constexpr std::array kMarioTennisBanks = {
    LibmusBankPlace{.first_song = 0, .pointers = 0x3C780, .samples = 0x55B20},
};

// The trophy scene in file 0x1CE scales three songs' tempos, at offsets 0x5BCC, 0x5EE8 and 0x5FB4. A run of the game's
// code shows the calls at 0x802ECBCC, four frames after each song starts: TRO-MARIO for character 2, TRO-WALUI for
// character 8 and TRO-BABYM for character 0x11. Character 6 plays TRO-BABYM without a change.
constexpr std::array kMarioTennisTempos = {
    LibmusTempoChange{.song = 0x2A, .scale = 0x8E, .beside = true},
    LibmusTempoChange{.song = 0x2F, .scale = 0x7C},
    LibmusTempoChange{.song = 0x3A, .scale = 0x78},
};

// The game's code loads its sound code from file 0x13 to 0x802EC000. The function at 0x802ECC60 starts a song and gives
// its channels a volume of 0x32, the word at 0x802F4AB0. The master volume stays at 0x7FFF. The synthesizer at
// 0x802F62CC, the word at 0x802F5104, is the compact form and runs at 32006 Hz. It starts with the big room on the
// auxiliary bus, and the function at 0x802EEBA4 changes it to the small room before the music starts.
constexpr LibmusProfile kMarioTennis = {
    .output_rate = 32006,
    .effect = AlEffect::kSmallRoom,
    .form = AlSynthForm::kCompact,
    .song_volume = 0x32,
    .banks = kMarioTennisBanks,
    .files = {.directory = 0x116C0, .table_file = 0x13, .table = 0x8ABC, .table_count = 66, .file_address = 0x802EC000},
    .tempo_changes = kMarioTennisTempos,
};

// The game's scripts slow some cues through 0x8011D768. It passes a rate to 0x800231F4. A run of the game's code in
// those areas shows where each slide stops: 0.798 past an area's time limit, and 0.79 in the fishing areas. The rate
// reaches a cue through 0x8001FF84. That function leaves out cue 2, Mamma mia!. Each track holds the rate where the
// slide stops.
constexpr std::array kHeyYouPikachuRates = {
    LibultraRateChange{.song = 5, .rate = 0.798},  LibultraRateChange{.song = 6, .rate = 0.798},
    LibultraRateChange{.song = 11, .rate = 0.798}, LibultraRateChange{.song = 14, .rate = 0.798},
    LibultraRateChange{.song = 18, .rate = 0.798}, LibultraRateChange{.song = 19, .rate = 0.79},
    LibultraRateChange{.song = 24, .rate = 0.798},
};

// Lists of a track's number and a level. The game's code at 0x80055EB4 gives them by number.
constexpr std::size_t kPaperMarioVillageLevels = 0x541B8;
constexpr std::size_t kPaperMarioTunnelLevels = 0x541CC;
constexpr std::size_t kPaperMarioCastleFirst = 0x541F8;
constexpr std::size_t kPaperMarioCastleMiddle = 0x54214;
constexpr std::size_t kPaperMarioCastleFinal = 0x54230;

// The game's map scripts change five songs while they play. Toad Town's triggers pick a mix by the player's position,
// at the addresses below in the image. No trigger holds mix 6. Each script that uses them starts the song's first
// version: the calls at 0x7F9138, 0x809130, 0x831418 and 0x8520C0. The code at 0x80056044 gives a mix its near level,
// and the code at 0x80056068 its full level. The scripts of the buildings named below give their mixes the full
// level. The code at 0x954004 swaps Dry Dry Desert's linked tracks at the oasis. The code at 0xB2C47C and at 0x892A2C
// and 0x89FECC sets track levels for Yoshi's Village and two rooms of the tunnels. Bowser's Castle sets them in scripts
// at 0xA4C178 to 0xAA9768.
constexpr std::array kPaperMarioChanges = {
    SbnChange{.song = 0x00, .mix = 1},               // 0x8313E0, Tayce T.'s house
    SbnChange{.song = 0x00, .mix = 2},               // 0x8090E0, Merlon's house
    SbnChange{.song = 0x00, .mix = 3},               // 0x7F9118, the Dojo
    SbnChange{.song = 0x00, .mix = 4, .near = true}, // 0x8313F8
    SbnChange{.song = 0x00, .mix = 5, .near = true}, // 0x809110
    SbnChange{.song = 0x00, .mix = 7},               // 0x7F9100, Russ T.'s house
    SbnChange{.song = 0x00, .mix = 8, .near = true}, // 0x8090F8
    SbnChange{.song = 0x00, .mix = 9},               // 0x8520A0, the warehouse
    SbnChange{.song = 0x17, .linked = true},
    SbnChange{.song = 0x26, .levels = kPaperMarioVillageLevels},
    SbnChange{.song = 0x4B, .levels = kPaperMarioTunnelLevels},
    SbnChange{.song = 0x64, .levels = kPaperMarioCastleFirst},
    SbnChange{.song = 0x64, .levels = kPaperMarioCastleMiddle},
    SbnChange{.song = 0x64, .levels = kPaperMarioCastleFinal},
};

// Paper Mario's tables, in its image.
constexpr SbnProfile kPaperMario = {.output_rate = 32006,
                                    .ticks_per_beat = 0x53910,
                                    .envelope_times = 0x539A0,
                                    .envelope_time_count = 95,
                                    .custom_times = 0x53958,
                                    .default_envelope = 0x5394C,
                                    .tune_scaling = 0x53B30,
                                    .changes = kPaperMarioChanges,
                                    .start_effects = ultralib::n64::kPaperMarioStartEffects};

// Hi Pai Paradise (Aleck64). The game's code runs from 0x80025C00, from 0x1000 in the image. The function at
// 0x8002E870 reads a song's file from the cartridge through the table of files at 0x80091CA0, from 0x140000 in the
// image. The halfwords at 0x800918A0 give the files of songs 1 to 13. At boot, the code at 0x8002E334 reads the table
// of waves from file 0x3D4 and gives it the samples of file 0x3D3. The function at 0x8002E870 gives each song a volume
// of 0xAC, from the setting at 0x800918E8 and the table at 0x800918E0. The other value of the setting gives 0xDC. The
// game asks the library for 22050 Hz. Its synthesizer at 0x800FDEF4 is the compact form, with the big room on the
// auxiliary bus.
constexpr std::array kHiPaiParadiseBanks = {LibmusBankPlace{.pointers = 0xCC4660, .samples = 0xB12F60}};

constexpr LibmusProfile kHiPaiParadise = {
    .output_rate = 22047,
    .effect = AlEffect::kBigRoom,
    .form = AlSynthForm::kCompact,
    .song_count = 13,
    .cartridge_files = {.table = 0x6D0A0, .base = 0x140000, .song_files = 0x6CCA0, .first_song = 1},
    .song_volume = 0xAC,
    .banks = kHiPaiParadiseBanks,
};

// Tower & Shaft (Aleck64). The game's code runs from 0x80025C00, from 0x1000 in the image. The function at 0x8003919C
// reads a song from the cartridge through the tables of starts at 0x8010EB90 and of ends at 0x8010EBDC. It gives the
// song the volume in the halfword at 0x8009F0F6. The game sets that halfword to 0x78. At boot, the code at 0x800390E4
// reads the table of waves from 0x213F40 in the image and gives it the samples at 0x217C90. The game asks the library
// for 32000 Hz. Its synthesizer at 0x801616E8 has the big room on the auxiliary bus.
constexpr std::array kTowerAndShaftBanks = {LibmusBankPlace{.pointers = 0x213F40, .samples = 0x217C90}};

constexpr LibmusProfile kTowerAndShaft = {
    .output_rate = 32006,
    .effect = AlEffect::kBigRoom,
    .songs = 0xE9F90,
    .song_count = 19,
    .song_ends = 0xE9FDC,
    .song_volume = 0x78,
    .banks = kTowerAndShaftBanks,
};

// A song of Gex 64 that the image holds as a raw DEFLATE stream.
constexpr LibmusSong PackedSong(std::size_t start, std::size_t end, int volume, int reverb_base)
{
    return {.start = start, .end = end, .deflated = true, .volume = volume, .reverb_base = reverb_base};
}

// Gex 64: Enter the Gecko (USA). The game's code runs from 0x80000400, from 0x1000 in the image. The songs have the
// library's early form, and the later player plays them. A channel keeps one voice (0x80054988), an envelope's times
// count units of its speed (0x80053048), and a voice's volume stops at 0x7FFF before the master volume (0x80054BD4).
// The songs of looney30 and looney69 reach that top. The profile therefore clips the envelopes. The table of levels at
// 0x8006F5A8 gives each level a bank, a volume, a reverb base and one song or a list of songs. The comment of each song
// lists its levels by their names in the table at 0x8006FCE0. That table has 32 bytes for each level, with the name at
// byte 20. The level mooshu1 has the songs of circuit5 and no triggers (0x8006F3C0). It never plays the second song.
// Each song is a raw DEFLATE stream. The function at 0x800327C0 unpacks a level's songs and starts the first at the
// level's volume (0x80054164) and reverb base (0x80054330). The level's triggers start the others in a list. A trigger
// fades its song in by the trigger's step (0x800329DC). The fade stops once the volume reaches the volume of the list's
// first song, and it never goes past the level's volume. Runs of the game's code show that each song below takes the
// volume where the fade of its track's trigger ends. Song 2 of looney30 and looney69 ends at 0x70 in looney30 and at
// 0xA0 in looney69. The function at 0x8003335C starts a short song of EXTRAS.WBK from the table at 0x8006FA0C, at the
// table's volume, with a reverb base of 0. Slot 2 of looney69 (0x459FF0) and the song at 0x47B670 are never played. The
// songs take a master volume of 0x3FFF, from the game's settings. The game asks the library for 22050 Hz.
constexpr std::array kGexSongs = {
    PackedSong(0x4918E0, 0x4931C0, 0x60, 0x19),                     // scifi10 and scifi14
    PackedSong(0x4931C0, 0x4958F0, 0x60, 0x19),                     // spy2 and map5
    PackedSong(0x3EB590, 0x3EC2A0, 0x40, 0x19),                     // aztec16
    PackedSong(0x403DD0, 0x405C60, 0x60, 0x19),                     // gillig1
    PackedSong(0x4030B0, 0x403DD0, 0x60, 0x19),                     // gexzil9
    PackedSong(0x45CBC0, 0x45D100, 0xA0, 0x19),                     // looney30 and looney69, song 1
    PackedSong(0x458B70, 0x459FF0, 0x70, 0x19),                     // looney30 and looney69, song 2
    PackedSong(0x45B420, 0x45CBC0, 0xA0, 0x19),                     // looney30 and looney69, song 3
    PackedSong(0x45AE70, 0x45B420, 0xA0, 0x19),                     // looney30, song 4
    PackedSong(0x45A5C0, 0x45AE70, 0xA0, 0x19),                     // looney30 and looney69, song 5
    PackedSong(0x45D100, 0x45D6D0, 0xA0, 0x19),                     // looney69, song 6
    PackedSong(0x45D6D0, 0x45DC50, 0xA0, 0x19),                     // looney69, song 7
    PackedSong(0x459FF0, 0x45A5C0, 0xA0, 0x19),                     // looney69, song 8, never played
    PackedSong(0x401F70, 0x402880, 0x80, 0x19),                     // circuit5, circuit9, circuit0 and mooshu1
    PackedSong(0x402880, 0x4030B0, 0x80, 0x19),                     // circuit5, circuit9 and circuit0, second song
    PackedSong(0x41B390, 0x41CA80, 0x60, 0x19),                     // horror4, horror2, horror6 and rta1
    PackedSong(0x41CA80, 0x41CE00, 0x60, 0x19),                     // rta1, second song
    PackedSong(0x439330, 0x43B180, 0x60, 0x19),                     // kungfu02, kungfu1 and kungfu4
    PackedSong(0x457A80, 0x458B70, 0x60, 0x19),                     // nypd01
    PackedSong(0x47A340, 0x47B670, 0x60, 0x14),                     // prehst1 and prehst2
    PackedSong(0x47B670, 0x47CCB0, 0x60, 0x14),                     // prehismx.wbk, second song, never played
    PackedSong(0x490EC0, 0x4918E0, 0x60, 0x19),                     // rezop3 and rezop2
    PackedSong(0x405C60, 0x4066F0, 0x60, 0x19),                     // final01
    LibmusSong{.start = 0x497E00, .end = 0x498300, .volume = 0x78}, // EXTRAS.WBK, short song 1
    LibmusSong{.start = 0x498300, .end = 0x498A50, .volume = 0x50}, // EXTRAS.WBK, short song 2
    LibmusSong{.start = 0x498A50, .end = 0x499550, .volume = 0x50}, // EXTRAS.WBK, short song 3
    LibmusSong{.start = 0x499550, .end = 0x49A200, .volume = 0x64}, // EXTRAS.WBK, short song 4
};

// The banks of the songs above: orchestr.wbk, CIRCUIT.WBK, horrormx.wbk, KungFu.wbk, NYPD.wbk, prehismx.wbk,
// REZOP.WBK and EXTRAS.WBK. Each table of waves follows its samples.
constexpr std::array kGexBanks = {
    LibmusBankPlace{.first_song = 0, .pointers = 0x3E7060, .samples = 0x386450},
    LibmusBankPlace{.first_song = 13, .pointers = 0x401250, .samples = 0x3EC2A0},
    LibmusBankPlace{.first_song = 15, .pointers = 0x41AC70, .samples = 0x4066F0},
    LibmusBankPlace{.first_song = 17, .pointers = 0x4382E0, .samples = 0x41CE00},
    LibmusBankPlace{.first_song = 18, .pointers = 0x456C70, .samples = 0x43B180},
    LibmusBankPlace{.first_song = 19, .pointers = 0x4795F0, .samples = 0x45DC50},
    LibmusBankPlace{.first_song = 21, .pointers = 0x490000, .samples = 0x47CCB0},
    LibmusBankPlace{.first_song = 23, .pointers = 0x4973A0, .samples = 0x4958F0},
};

// Its synthesizer at 0x800CF7B8 has the big room on the auxiliary bus.
constexpr LibmusProfile kGex = {
    .output_rate = 22047,
    .effect = AlEffect::kBigRoom,
    .early_form = true,
    .clipped_envelopes = true,
    .loop_on_later_passes = true,
    .master_volume = 0x3FFF,
    .banks = kGexBanks,
    .song_list = kGexSongs,
};

// Toy Story 2: Buzz Lightyear to the Rescue! (USA, Rev 1). The game's code runs from 0x80006000, from 0x1000 in the
// image. The function at 0x80019530 starts song n through the jump table of 23 cases at 0x800A12E0. Each case loads a
// file by its name through 0x80085740 and starts it through the library's call at 0x8008D934. The game's table of
// files, at 0xD8E70 in the image, gives each file's size, and the files follow one another at multiples of 8. Song 0
// starts song 0x13 in the place of the table's first song (0x80019590). Case 0x16 is the first song's. The function at
// 0x800191CC gives the songs a master volume of 223 times the byte at 0x801E22B2, through 0x80019080 and 0x8008D908.
// The code at 0x80019FD0 to 0x8001A014 sets that byte to the game's music setting times 64 / 10. The setting starts at
// 8 (0x8002E5D0). The byte is then 51, and the master volume 0x2C6D. 0x80019080 scales the volume by |n| / 16 while the
// counter n at 0x800A33CC is under 16. The counter counts up from 0 over the first 16 frames after boot (0x8001A028).
// Message 4 of the scheduler, which the SDK's scheduler sends when reset is pressed, sets it to -16 for a fade out
// (0x80008F84). No song starts in either fade: runs of the game have the counter at 16 when its songs start. The song's
// volume, pan scale and tempo scale stay at 0x80.
constexpr std::array kToyStory2Songs = {
    LibmusSong{.start = 0xEED68, .end = 0xF5175},   // tunes\ahouse2.bin
    LibmusSong{.start = 0x14F750, .end = 0x15904C}, // tunes\neighbhd.bin
    LibmusSong{.start = 0x15CB78, .end = 0x161CC9}, // tunes\slimebos.bin
    LibmusSong{.start = 0x130CB0, .end = 0x136178}, // tunes\consite.bin
    LibmusSong{.start = 0xF5178, .end = 0xFDF2A},   // tunes\alley.bin
    LibmusSong{.start = 0x10C1C8, .end = 0x11AF31}, // tunes\baron.bin
    LibmusSong{.start = 0x16F108, .end = 0x17C776}, // tunes\toybarn.bin
    LibmusSong{.start = 0x161CD0, .end = 0x169C2B}, // tunes\spacelab.bin
    LibmusSong{.start = 0x11AF38, .end = 0x11FBF9}, // tunes\buzvbuz.bin
    LibmusSong{.start = 0x104428, .end = 0x10C1C7}, // tunes\andyhse3.bin
    LibmusSong{.start = 0xFDF30, .end = 0x104424},  // tunes\alpenths.bin
    LibmusSong{.start = 0x11FC00, .end = 0x128405}, // tunes\buzvzorg.bin
    LibmusSong{.start = 0x136178, .end = 0x13DA25}, // tunes\conveyor.bin
    LibmusSong{.start = 0x169C30, .end = 0x16F107}, // tunes\tarmac.bin
    LibmusSong{.start = 0x159050, .end = 0x15CB73}, // tunes\prospect.bin
    LibmusSong{.start = 0x1404B0, .end = 0x14573B}, // tunes\miniboss.bin
    LibmusSong{.start = 0x145740, .end = 0x14F74F}, // tunes\minirace.bin
    LibmusSong{.start = 0x1400F0, .end = 0x1404AD}, // tunes\gameover.bin
    LibmusSong{.start = 0x128408, .end = 0x130CAF}, // tunes\complete.bin
    LibmusSong{.start = 0x13DA28, .end = 0x1400EB}, // tunes\friend.bin
    LibmusSong{.start = 0x17C778, .end = 0x17D09B}, // tunes\levcomp.bin
    LibmusSong{.start = 0x17D0A0, .end = 0x17D984}, // tunes\title.bin
};

// The game's code gives the library the table of waves in tunes\ts2.ptr and the samples at 0x786D40 in the image, in
// the call at 0x80019344. Its synthesizer at 0x801E3408 has the big room on the auxiliary bus. Each song but one holds
// the library's command for a change of the effect, with the value 2. A run of the game's code with a song playing
// still has the big room.
constexpr std::array kToyStory2Banks = {LibmusBankPlace{.pointers = 0xDDCF8, .samples = 0x786D40}};

constexpr LibmusProfile kToyStory2 = {
    .output_rate = 22047,
    .effect = AlEffect::kBigRoom,
    .master_volume = 0x2C6D,
    .banks = kToyStory2Banks,
    .song_list = kToyStory2Songs,
};

// The stereo songs of Super Real Mahjong VS.
constexpr std::array kSuperRealMahjongVsSets = {
    LibultraSongSet{.first_song = 0, .song_count = 13, .bank = 0x8E040},
};

// Goin' Quackers' lists, in the order of the game's records at 0x8016B71C to 0x80173084. Each item gives the file of a
// sequence, and for a stretch that repeats, its marks and its count.
constexpr std::array kGoinQuackersItems = {
    UbiListItem{.file = 0x00},
    UbiListItem{.file = 0x01},
    UbiListItem{.file = 0x02},
    UbiListItem{.file = 0x03},
    UbiListItem{.file = 0x04},
    UbiListItem{.file = 0x05},
    UbiListItem{.file = 0x06},
    UbiListItem{.file = 0x00},
    UbiListItem{.file = 0x07},
    UbiListItem{.file = 0x05},
    UbiListItem{.file = 0x08},
    UbiListItem{.file = 0x09},
    UbiListItem{.file = 0x0A},
    UbiListItem{.file = 0x0B},
    UbiListItem{.file = 0x0C},
    UbiListItem{.file = 0x05},
    UbiListItem{.file = 0x0D, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x0E},
    UbiListItem{.file = 0x05},
    UbiListItem{.file = 0x0F, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x10},
    UbiListItem{.file = 0x11, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x12},
    UbiListItem{.file = 0x13},
    UbiListItem{.file = 0x05},
    UbiListItem{.file = 0x14},
    UbiListItem{.file = 0x15},
    UbiListItem{.file = 0x16},
    UbiListItem{.file = 0x0F},
    UbiListItem{.file = 0x03},
    UbiListItem{.file = 0x17},
    UbiListItem{.file = 0x18},
    UbiListItem{.file = 0x19},
    UbiListItem{.file = 0x1A},
    UbiListItem{.file = 0x00},
    UbiListItem{.file = 0x1B},
    UbiListItem{.file = 0x00},
    UbiListItem{.file = 0x1C},
    UbiListItem{.file = 0x00},
    UbiListItem{.file = 0x1D},
    UbiListItem{.file = 0x1E},
    UbiListItem{.file = 0x1F},
    UbiListItem{.file = 0x00},
    UbiListItem{.file = 0x20},
    UbiListItem{.file = 0x21},
    UbiListItem{.file = 0x09},
    UbiListItem{.file = 0x1F},
    UbiListItem{.file = 0x22},
    UbiListItem{.file = 0x1F},
    UbiListItem{.file = 0x23},
    UbiListItem{.file = 0x1F},
    UbiListItem{.file = 0x24, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x09},
    UbiListItem{.file = 0x25},
    UbiListItem{.file = 0x09},
    UbiListItem{.file = 0x26},
    UbiListItem{.file = 0x09},
    UbiListItem{.file = 0x27},
    UbiListItem{.file = 0x0B},
    UbiListItem{.file = 0x28, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x29},
    UbiListItem{.file = 0x0B},
    UbiListItem{.file = 0x2A, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x2B},
    UbiListItem{.file = 0x2C, .repeat_start = true, .repeat_end = true, .repeats = 2},
    UbiListItem{.file = 0x0B},
    UbiListItem{.file = 0x2D, .repeat_start = true, .repeat_end = true, .repeats = 2},
    UbiListItem{.file = 0x2E, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x2F, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x30},
    UbiListItem{.file = 0x2C},
    UbiListItem{.file = 0x0B},
    UbiListItem{.file = 0x31, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x32, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x0B},
    UbiListItem{.file = 0x33},
    UbiListItem{.file = 0x0B},
    UbiListItem{.file = 0x34},
    UbiListItem{.file = 0x0B},
    UbiListItem{.file = 0x35},
    UbiListItem{.file = 0x00},
    UbiListItem{.file = 0x36},
    UbiListItem{.file = 0x05},
    UbiListItem{.file = 0x0D},
    UbiListItem{.file = 0x09},
    UbiListItem{.file = 0x37},
    UbiListItem{.file = 0x0B},
    UbiListItem{.file = 0x2D},
    UbiListItem{.file = 0x03},
    UbiListItem{.file = 0x38},
    UbiListItem{.file = 0x39},
    UbiListItem{.file = 0x3A},
    UbiListItem{.file = 0x3B},
    UbiListItem{.file = 0x05},
    UbiListItem{.file = 0x3C, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x13},
    UbiListItem{.file = 0x05},
    UbiListItem{.file = 0x3D},
    UbiListItem{.file = 0x3E},
    UbiListItem{.file = 0x3D},
    UbiListItem{.file = 0x3F},
    UbiListItem{.file = 0x3E},
    UbiListItem{.file = 0x3F},
    UbiListItem{.file = 0x00},
    UbiListItem{.file = 0x40},
    UbiListItem{.file = 0x36},
    UbiListItem{.file = 0x41},
    UbiListItem{.file = 0x09},
    UbiListItem{.file = 0x42, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x43, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x42},
    UbiListItem{.file = 0x43},
    UbiListItem{.file = 0x09},
    UbiListItem{.file = 0x44, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x45, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x44},
    UbiListItem{.file = 0x45},
    UbiListItem{.file = 0x09},
    UbiListItem{.file = 0x46, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x47, .repeat_start = true, .repeat_end = true, .repeats = 1},
    UbiListItem{.file = 0x46},
    UbiListItem{.file = 0x47},
};

constexpr UbiList GoinQuackersList(uint32_t id, uint8_t volume, std::size_t first, std::size_t count)
{
    return {.id = id, .volume = volume, .items = std::span(kGoinQuackersItems).subspan(first, count)};
}

constexpr std::array kGoinQuackersLists = {
    GoinQuackersList(0x003F0008, 0x7F, 0, 3),   GoinQuackersList(0x004B0002, 0x7F, 3, 2),
    GoinQuackersList(0x00400025, 0x7F, 5, 2),   GoinQuackersList(0x003F0017, 0x7F, 7, 2),
    GoinQuackersList(0x00400012, 0x7F, 9, 2),   GoinQuackersList(0x00420011, 0x7F, 11, 2),
    GoinQuackersList(0x00410016, 0x7F, 13, 2),  GoinQuackersList(0x00400019, 0x7F, 15, 3),
    GoinQuackersList(0x00400020, 0x7F, 18, 4),  GoinQuackersList(0x00400026, 0x7F, 22, 2),
    GoinQuackersList(0x00400015, 0x6E, 24, 3),  GoinQuackersList(0x004B000A, 0x7F, 27, 2),
    GoinQuackersList(0x004B0007, 0x7F, 29, 2),  GoinQuackersList(0x00450002, 0x7F, 31, 3),
    GoinQuackersList(0x003F0012, 0x7F, 34, 2),  GoinQuackersList(0x003F0013, 0x7F, 36, 2),
    GoinQuackersList(0x003F0014, 0x7F, 38, 2),  GoinQuackersList(0x00420027, 0x7F, 40, 2),
    GoinQuackersList(0x003F000D, 0x7F, 42, 3),  GoinQuackersList(0x00420002, 0x7F, 45, 7),
    GoinQuackersList(0x00420013, 0x66, 52, 2),  GoinQuackersList(0x0042001D, 0x7F, 54, 2),
    GoinQuackersList(0x0042001C, 0x7F, 56, 2),  GoinQuackersList(0x00410003, 0x7F, 58, 3),
    GoinQuackersList(0x00410007, 0x7F, 61, 4),  GoinQuackersList(0x0041000E, 0x7F, 65, 4),
    GoinQuackersList(0x0041001E, 0x7F, 69, 2),  GoinQuackersList(0x00410013, 0x7F, 71, 3),
    GoinQuackersList(0x0041001B, 0x7F, 74, 2),  GoinQuackersList(0x0041001C, 0x7F, 76, 2),
    GoinQuackersList(0x0041001D, 0x7F, 78, 2),  GoinQuackersList(0x003F0015, 0x7F, 80, 2),
    GoinQuackersList(0x00400023, 0x7F, 82, 2),  GoinQuackersList(0x00420018, 0x7F, 84, 2),
    GoinQuackersList(0x00410017, 0x7F, 86, 2),  GoinQuackersList(0x004B0004, 0x7F, 88, 2),
    GoinQuackersList(0x00430002, 0x7F, 90, 3),  GoinQuackersList(0x0040000F, 0x7F, 93, 3),
    GoinQuackersList(0x0040000B, 0x7F, 96, 7),  GoinQuackersList(0x003F0001, 0x6E, 103, 4),
    GoinQuackersList(0x00420016, 0x7F, 107, 5), GoinQuackersList(0x00420023, 0x6E, 112, 5),
    GoinQuackersList(0x00420025, 0x7F, 117, 5),
};

// GoldenEye 007's effect, as a run of the game's code gives it to the synthesizer at 0x8005E750.
constexpr std::array<int32_t, 50> kGoldenEyeEffect = {
    6,    6400, 0,    160,   9830,   -9830, 0, 0,     0,     0,    160,   320,    9830,   -9830, 11140, 0,    0,
    9472, 800,  2560, 16384, -16384, 4587,  0, 0,     12288, 3200, 5600,  16384,  -16384, 4587,  0,     0,    13568,
    3360, 4800, 8192, -8192, 0,      0,     0, 16384, 0,     5920, 13000, -13000, 0,      380,   10,    17664};

// Pokémon Snap's effect, from 0x42B50 in the image. A run of the game's code gives it to the synthesizer at 0x80096840.
constexpr std::array<int32_t, 66> kPokemonSnapEffect = {
    8,     10400, 0,     256,    9830,   -9830, 0, 0,     0,    0,     256,  384,   9830,  -9830, 11140, 0, 0,
    20480, 1312,  4096,  16384,  -16384, 4587,  0, 0,     0,    1440,  3296, 8192,  -8192, 0,     0,     0, 0,
    5184,  9024,  16384, -16384, 4587,   0,     0, 24576, 5312, 7616,  8192, -8192, 0,     0,     0,     0, 7616,
    8576,  8192,  -8192, 0,      0,      0,     0, 0,     9568, 18000, 0,    0,     0,     0,     28672};

// South Park's effect, from 0xB2594 in the image. A run of the game's code gives it to the synthesizer at 0x800E76FC.
constexpr std::array<int32_t, 50> kSouthParkEffect = {
    6,    4800, 160,   944,    9830,   -9830, 2815, 0, 0,  16383, 416,   768,   13107,  -13107, 0, 0,    0,
    0,    784,  912,   19660,  -19660, 0,     0,    0, 0,  1664,  2864,  13107, -13107, 2719,   0, 0,    16383,
    1984, 2496, 14107, -14107, 0,      0,     0,    0, 64, 4592,  19384, 0,     20479,  0,      0, 21759};

// Super Robot Spirits' effect, from 0x80034034 (0x34C34 in the image). A run of the game's code gives it to the
// synthesizer at 0x800D4880.
constexpr std::array<int32_t, 90> kSuperRobotSpiritsEffect = {
    11,    16000, 288,  1152, 9830, -9830, 0,      0,      0,     0,    1440, 2496, 9830, -9830, 0,
    0,     0,     0,    3648, 6624, 16383, -16383, 0,      0,     0,    0,    4320, 5952, 8191,  -8191,
    0,     0,     0,    0,    8160, 14784, 16383,  -16383, 0,     0,    0,    0,    8640, 11712, 8191,
    -8191, 0,     0,    0,    0,    13248, 13824,  8191,   -8191, 0,    0,    0,    0,    0,     2976,
    0,     0,     8191, 0,    0,    0,     0,      7680,   0,     0,    8191, 0,    0,    0,     0,
    15072, 0,     0,    8191, 0,    0,     0,      0,      14976, 5000, 0,    0,    0,    0,     12288};

// Hey You, Pikachu!'s effect, as a run of the game's code gives it to the synthesizer at 0x800EC968.
constexpr std::array<int32_t, 50> kHeyYouPikachuEffect = {
    6,    8704, 256,  384,   4830,  -4830, 8192, 0, 0, 0,    1312, 4096,  16384,  -16384, 4096, 0, 0,
    0,    1440, 3296, 8192,  -8192, 0,     0,    0, 0, 5184, 8384, 16384, -16384, 4096,   0,    0, 0,
    5312, 7616, 8192, -8192, 0,     0,     0,    0, 0, 7968, 4192, -4192, 0,      0,      0,    0};

// Star Soldier's effect, as a run of the game's code gives it to the synthesizer at 0x80085138.
constexpr std::array<int32_t, 18> kStarSoldierEffect = {2,    6400, 0,    5760,  15400,  -15072, 15072, 0, 0,
                                                        3932, 1280, 2880, 16383, -16383, 19004,  0,     0, 4915};

const std::array kProfiles = {
    // Chameleon Twist (USA, Rev 1). The game's code gives the sequence player its volume from a table of 8 bytes for
    // each song at 0x800FB0B0 (0xD64B0 in the image), through 0x8008B4F4. Its player has the SDK's oscillators at
    // 0x80084CA0. Its synthesizer has the SDK's echo on the auxiliary bus.
    GameProfile{.sha1 = "4ca6d563131b4809fe1748335182816a024999d4",
                .libultra = {.output_rate = 44095,
                             .sequences = 0x27E930,
                             .bank = 0x143210,
                             .volumes = {.offset = 0xD64B2, .stride = 8, .count = 30},
                             .oscillators = true,
                             .effect = AlEffect::kEcho}},

    // Chameleon Twist 2 (USA). A run of the game's code gives its player a volume of 0x3FFF for every song. Its player
    // has no oscillators. Its synthesizer at 0x801A09B0 is the later compact form, with the big room on the auxiliary
    // bus. The game's code at 0x800CD70C sets every program's bend range to 1216 cents.
    GameProfile{.sha1 = "9fa379d66b218228da3cbf386c91d857c677f489",
                .libultra = {.output_rate = 22047,
                             .sequences = 0x120190,
                             .bank = 0xD7B90,
                             .line_ramps = true,
                             .volume = 0x3FFF,
                             .program_bend_range = 1216,
                             .effect = AlEffect::kBigRoom,
                             .form = AlSynthForm::kCompact}},

    // Cruis'n World (USA). A run of the game's code gives its player a volume of 0x42D7 for every song. Its player has
    // no oscillators. Its synthesizer has the SDK's small room on the auxiliary bus.
    GameProfile{.sha1 = "6da1a6a2bda687d50e798d80c342948ad1738202",
                .libultra = {.output_rate = 22047,
                             .sequences = 0x82CF10,
                             .bank = 0x835C10,
                             .volume = 0x42D7,
                             .effect = AlEffect::kSmallRoom}},

    // Donald Duck: Goin' Quackers (USA). Ubi Soft's SND library feeds its ALSeqPlayer at 0x80166350, which has no
    // oscillators. The function at 0x800A3BAC starts a list, and the game's code gives every list a volume of 79
    // (0x800A3DCC). Its synthesizer at 0x800DB0E0 has a custom effect of eight sections on the auxiliary bus, which the
    // game's code sets after boot. The model's response to one sample in the effect's delay line doesn't follow the
    // game's. The profile therefore leaves out the effect's parameters, and the conversion writes no reverb time.
    GameProfile{.sha1 = "f992a60c6e28ba818900e008faab01739715ae74",
                .libultra = {.output_rate = 22047,
                             .sequences = 0x1E6FAC,
                             .bank = 0xCC120,
                             .player = LibultraPlayer::kUbi,
                             .effect = AlEffect::kCustom,
                             .ubi_lists = kGoinQuackersLists,
                             .ubi_volume = 79}},

    // GoldenEye 007 (USA). The game's code gives its player a volume for each song, from a table in its data. Its
    // players have no oscillators. Its synthesizer has a custom effect of six sections on the auxiliary bus
    // (kGoldenEyeEffect). The stages' second tracks play on a second player at the same time, when the game turns them
    // up. The model's time of the effect from an impulse at its input is 3 steps of General MIDI 2's reverb time below
    // its time from a sample written into its delay line (84 against 87). A run of the game's code matches the second.
    // The written sample skips the effect's input stage, and a note goes through it. The file gets the time from the
    // impulse.
    GameProfile{.sha1 = "abe01e4aeb033b6c0836819f549c791b26cfde83",
                .libultra = {.output_rate = 22047,
                             .bank = 0x3B4450,
                             .rare_sequences = true,
                             .line_ramps = true,
                             .volume_list = kGoldenEyeVolumes,
                             .effect = AlEffect::kCustom,
                             .custom_effect = kGoldenEyeEffect}},

    // Pokémon Snap (USA). The game's code gives each player a volume of 0x7F00 at the start of a scene, and fades it
    // from there. HAL's player has the SDK's oscillators at 0x80020364, and its volume arithmetic at 0x8003144C. Its
    // synthesizer has a custom effect of eight sections (kPokemonSnapEffect). Its sections shorter than a chunk make
    // the effect's response depend on the length of the frames. Most of the game's audio tasks have frames of 528
    // samples.
    GameProfile{.sha1 = "edc7c49cc568c045fe48be0d18011c30f393cbaf",
                .libultra = {.output_rate = 32006,
                             .sequences = 0xAEFC10,
                             .bank = 0xAFEEE0,
                             .player = LibultraPlayer::kHal,
                             .volume = 0x7F00,
                             .oscillators = true,
                             .effect = AlEffect::kCustom,
                             .custom_effect = kPokemonSnapEffect,
                             .effect_frame_samples = 528}},

    // South Park (USA). Iguana Entertainment's sound code plays the songs on libultra's compressed sequence player. Its
    // code runs at the addresses that the game maps through the TLB. The music code's sound file is at 0x8D4D44 in the
    // image. The code at 0x002731DC starts a song: it finds the song's item by its number, gives the player the song's
    // volume through the music setting (0x002732F4), and plays it on the bank at 0x004848EC. The bank file is at
    // 0x100014 in the image, with the addresses of its objects at the place 0x00480014 where the game maps it. The
    // synthesizer's sample callback at 0x0026E954 reads each wave from the image at its offset plus 0x136DCC, the value
    // that the code at 0x0026EBA8 sets. The player has no oscillators. The synthesizer has a custom effect of six
    // sections on the auxiliary bus (kSouthParkEffect). Its response depends on the length of the frames, and every
    // audio task of the game has frames of 368 samples. The game sets each channel's send to 0 before it plays a song.
    // The sequences then set the sends.
    GameProfile{.sha1 = "42d7350d1f9040c5546f481c4d650b99a23aadbc",
                .libultra = {.output_rate = 22047,
                             .sequences = 0x8D4D44,
                             .bank = 0x100014,
                             .effect = AlEffect::kCustom,
                             .custom_effect = kSouthParkEffect,
                             .effect_frame_samples = 368,
                             .iguana_sounds = true,
                             .bank_address = 0x00480014,
                             .samples = 0x136DCC}},

    // Super Robot Spirits (Japan). The code at 0x80004564 sets up the sound. The code at 0x80001444 passes it the
    // sequence file, the bank file and the bank's samples. The game plays every song on its first player. The code at
    // 0x800046FC sets the player's volume from a record of 18 bytes for each song at 0x800341C4 (0x34DC4 in the image).
    // The other 16 bytes of a record are pans that the game applies only under an option that is off at boot. Each
    // record's volume is the song's volume at 0x80034350 times the music volume of the options / 5. The music volume is
    // the byte at 0x80033B10, and the options' code at 0xBA34A4 in the image writes the records. The music volume is 4
    // at boot, and the title's code (0x800DE0B0, from 0xBD00C0 in the image) scales the records for it. The two tables
    // contain the same volumes in the image. A third loop of the title's code also scales 432 halfwords at
    // 0x8003797C+8i+4 by 4/5. These are probably the volumes of sound effects. No sequence plays those effects. The
    // player has no oscillators. The synthesizer has a custom effect of 11 sections on the auxiliary bus, from the
    // parameters at 0x80034034 (kSuperRobotSpiritsEffect). Its response depends on the length of the frames. Most of
    // the game's audio tasks have frames of 352 samples.
    GameProfile{.sha1 = "3bf62a1a48716708a5831ce47fb8c1a41dc365e6",
                .libultra = {.output_rate = 22047,
                             .sequences = 0x1F7460,
                             .bank = 0x411A0,
                             .volumes = {.offset = 0x34DC4, .stride = 18, .count = 22, .scale = 4, .divisor = 5},
                             .effect = AlEffect::kCustom,
                             .custom_effect = kSuperRobotSpiritsEffect,
                             .effect_frame_samples = 352,
                             .samples = 0x4FD40}},

    // Hey You, Pikachu! (USA). The game's code at 0x800059E4 reads its 45 standard MIDI files on a player of its
    // developer. The synthesizer is the compact form. Its bus has a custom effect of six sections
    // (kHeyYouPikachuEffect).
    GameProfile{.sha1 = "da1a1e47a86720f9d54fb2d2d247480041bda824",
                .libultra = {.output_rate = 32006,
                             .sequences = 0xB1422C,
                             .bank = 0x84F5F0,
                             .midi_files = 45,
                             .player = LibultraPlayer::kAmbrella,
                             .line_ramps = true,
                             .effect = AlEffect::kCustom,
                             .form = AlSynthForm::kCompact,
                             .custom_effect = kHeyYouPikachuEffect,
                             .rate_changes = kHeyYouPikachuRates}},
    // Pokémon Puzzle League.
    GameProfile{.sha1 = "8173866fc8c7652abd44c48efcab85441c6806a1", .libmus = &kPuzzleLeague},

    // Pokémon Stadium (USA, Rev 2).
    GameProfile{.sha1 = "0d3b1d740c6ee6da6923550bf24ad827262fd8c0", .libmus = &kStadium},

    // Mario Tennis (USA).
    GameProfile{.sha1 = "999047f07cec931ffbdcc7b33b8502ef602807ee", .libmus = &kMarioTennis},

    // Paper Mario (USA).
    GameProfile{.sha1 = "3837f44cda784b466c9a2d99df70d77c322b97a0", .sbn = &kPaperMario},

    // Pokémon Stadium 2 (USA).
    GameProfile{.sha1 = "d8343e69a7dc63b869cf6361d87cde64444281d3", .ead = &kStadium2},
    // Super Mario 64.
    GameProfile{.sha1 = "9bef1128717f958171a4afac3ed78ee2bb4e86ce", .ead = &kSuperMario64},
    // Mario Kart 64.
    GameProfile{.sha1 = "579c48e211ae952530ffc8738709f078d5dd215e", .ead = &kMarioKart64},
    // The Legend of Zelda: Ocarina of Time.
    GameProfile{.sha1 = "41b3bdc48d98c48529219919015a1af22f5057c2", .ead = &kOcarinaOfTime},
    // The Legend of Zelda: Majora's Mask.
    GameProfile{.sha1 = "d6133ace5afaa0882cf214cf88daba39e266c078", .ead = &kMajorasMask},
    // Wave Race 64.
    GameProfile{.sha1 = "508dfc2d4caa42b6f6de5263d0aed5e44ac7966a", .ead = &kWaveRace64},
    // Gex 64: Enter the Gecko.
    GameProfile{.sha1 = "16042cd0dfa5439ca436f1bf05ebfb7e9f730cda", .libmus = &kGex},
    // Toy Story 2: Buzz Lightyear to the Rescue! (USA, Rev 1).
    GameProfile{.sha1 = "486dbb2e6068065a7b354a21089e889de0970ec8", .libmus = &kToyStory2},

    // Eleven Beat (Aleck64). The songs play on libultra's compressed sequence player, under Hudson's sound code. The
    // game gives its synthesizer a rate of 32006 and the SDK's small room on the auxiliary bus, in the configuration
    // at 0x800A08E4. Its player has oscillators at 0x800049B4, in the place of the SDK's oscillators.
    GameProfile{.sha1 = "5432056f34c378b5862009e5b79a256c10c5a20e",
                .libultra = {.output_rate = 32006,
                             .sequences = 0x36D7D0,
                             .bank = 0x36D9B8,
                             .hudson_sequences = true,
                             .oscillators = true,
                             .effect = AlEffect::kSmallRoom}},

    // Mayjinsen 3 (Aleck64). The game's code at 0x800288C4 gives the compressed sequence player the volume at
    // 0x80108DAC. The volume there is 0x3FFF. Its player has no oscillators. The code at 0x80029124 gives its
    // synthesizer the SDK's small room on the auxiliary bus.
    GameProfile{.sha1 = "da401fc96a2b69db81970d879a2255e54db88e34",
                .libultra = {.output_rate = 44095,
                             .sequences = 0x600660,
                             .bank = 0x444250,
                             .volume = 0x3FFF,
                             .effect = AlEffect::kSmallRoom}},

    // Star Soldier: Vanishing Earth (Aleck64). The songs play on libultra's compressed sequence player, under Hudson's
    // sound code. The function at 0x80002B84 reads the record of a song. The code at 0x80002D78 gives the player the
    // bank that the record names. The code at 0x8000205C gives the synthesizer a custom effect of two sections on the
    // auxiliary bus (kStarSoldierEffect).
    // The player has oscillators at 0x80003740, in the place of the SDK's oscillators.
    GameProfile{.sha1 = "a29348632ed7726d75d693dfb007f277c1f6a563",
                .libultra = {.output_rate = 32006,
                             .sequences = 0x9B180,
                             .bank = 0x9B3F8,
                             .hudson_sequences = true,
                             .oscillators = true,
                             .effect = AlEffect::kCustom,
                             .custom_effect = kStarSoldierEffect}},

    // Super Real Mahjong VS (Aleck64). The sequence file holds 40 sequences. The first 20 play in stereo on the bank
    // file at 0x8E040. The next 20 hold the same songs for mono, on the bank file at 0x81F90. Sequences 13 to 19 and 33
    // to 39 are empty. A setting of the service menu picks the mode. The setting is bit 0 of the byte at 0x800DE6C8,
    // among the saved settings, and the function at 0x80005058 returns it. At boot, the code at 0x800337A8 plays stereo
    // when the bit is set. The function at 0x80005388 clears the settings when their checksum fails. The game then
    // plays mono. Mono is also the factory setting. The menu code at 0x80033B0C reads the setting. A change to it calls
    // the function at 0x80001CE0. That function sets the mode and gives the player the bank file of the mode. In mono,
    // the function at 0x80001E38 adds 20 to the number of a song. The mono songs come first, and the stereo set
    // follows. The code at 0x80030180 gives the compressed sequence player a volume of 0x7FFF. The player has no
    // oscillators. The code at 0x80002920 gives the synthesizer no effect.
    GameProfile{.sha1 = "a590216a171a61517cd07ff629d8215631c8be87",
                .libultra = {.output_rate = 44095,
                             .sequences = 0x268770,
                             .bank = 0x81F90,
                             .first_song = 20,
                             .song_count = 13,
                             .other_sets = kSuperRealMahjongVsSets,
                             .volume = 0x7FFF}},

    // Vivid Dolls (Aleck64). The game's code at 0x8000D344 gives the compressed sequence player the volume at
    // 0x800A236C. The volume there is 0x7800. Its player has no oscillators. The code at 0x8000DB84 gives its
    // synthesizer the SDK's small room on the auxiliary bus.
    GameProfile{.sha1 = "747e9420cce23ff82b5922cd91ec43272d03fa4f",
                .libultra = {.output_rate = 44095,
                             .sequences = 0x1D7720,
                             .bank = 0x196CC0,
                             .volume = 0x7800,
                             .effect = AlEffect::kSmallRoom}},

    // Hi Pai Paradise.
    GameProfile{.sha1 = "68329c94e1b9342ee60713e9e0945ea2663210c7", .libmus = &kHiPaiParadise},
    // Tower & Shaft.
    GameProfile{.sha1 = "ba4474dc4967adb2a41cf3b0022c6215990c0e64", .libmus = &kTowerAndShaft},

    // Four games of the Aleck64 stream each song from the cartridge as one wave, through Software Creations' music
    // library. Hi Pai Paradise 2 gives the library a bank of 17 waves, one for each song, from the table of waves at
    // 0x13D7970 in the image.

    // Hanabi de Doon! - Don-chan Puzzle.
    GameProfile{.sha1 = "2a77e47d34b8d9d89eb37ffc062e9ec0c2121abc", .streamed_music = true},
    // Hi Pai Paradise 2.
    GameProfile{.sha1 = "47fdc89620ddf68972e861dee1536a26a309e35c", .streamed_music = true},
    // Kurukuru Fever.
    GameProfile{.sha1 = "f59c121e4d4c2c57c2ea4728919775a8d5d5e02e", .streamed_music = true},
    // Magical Tetris Challenge.
    GameProfile{.sha1 = "7e357995def4078a54ba8e4486f361d631ff3329", .streamed_music = true},
};

// `numbers` as a list for a label: "6, 9, 10 and 11". A run of three or more numbers is "0 to 10".
std::string ChannelList(const std::vector<int>& numbers)
{
    std::vector<std::string> items;
    for (std::size_t i = 0; i < numbers.size();)
    {
        std::size_t end = i + 1;
        while (end < numbers.size() && numbers[end] == numbers[end - 1] + 1)
        {
            end++;
        }

        if (end - i >= 3)
        {
            items.push_back(std::to_string(numbers[i]) + " to " + std::to_string(numbers[end - 1]));
        }
        else
        {
            for (std::size_t j = i; j < end; j++)
            {
                items.push_back(std::to_string(numbers[j]));
            }
        }

        i = end;
    }

    std::string list;
    for (std::size_t i = 0; i < items.size(); i++)
    {
        list += (i == 0 ? "" : i + 1 == items.size() ? " and " : ", ") + items[i];
    }

    return list;
}

// `parts` joined by commas.
std::string Joined(const std::vector<std::string>& parts)
{
    std::string joined;
    for (const std::string& part : parts)
    {
        joined += (joined.empty() ? "" : ", ") + part;
    }

    return joined;
}

} // namespace

std::string SequenceLabel(std::size_t index)
{
    return "Sequence " + xsflib::Hex(static_cast<uint32_t>(index), 2, true);
}

std::string UbiListLabel(const UbiList& list)
{
    return "List " + xsflib::Hex(list.id, 2, true);
}

std::string SequenceLabel(std::size_t index, const std::string& settings)
{
    return settings.empty() ? SequenceLabel(index) : SequenceLabel(index) + " (" + settings + ")";
}

std::string EadTrackSettings(const EadTrack& track)
{
    std::vector<std::string> parts;
    if (track.variation != 0)
    {
        parts.push_back("variation " + std::to_string(track.variation));
    }

    if (track.silent_channels != 0)
    {
        std::vector<int> channels;
        for (int channel = 0; channel < 16; channel++)
        {
            if ((track.silent_channels >> channel) & 1)
            {
                channels.push_back(channel);
            }
        }

        parts.push_back((channels.size() == 1 ? "without channel " : "without channels ") + ChannelList(channels));
    }

    if (track.tempo_change != 0)
    {
        parts.push_back("tempo " + std::string(track.tempo_change > 0 ? "+" : "") + std::to_string(track.tempo_change));
    }

    for (std::size_t port = 0; port < track.ports.size(); port++)
    {
        if (track.ports[port] != -1)
        {
            parts.push_back("port " + std::to_string(port) + " = " + std::to_string(track.ports[port]));
        }
    }

    if (track.call.volume >= 0)
    {
        parts.push_back("volume " + std::to_string(track.call.volume));
    }

    if (track.song_volume >= 0)
    {
        parts.push_back("song volume " + std::to_string(track.song_volume));
    }

    return Joined(parts);
}

std::string EadTrackLabel(const EadProfile& profile, const EadTrack& track)
{
    const auto same_sequence = [&](const EadTrack& other)
    {
        return other.sequence == track.sequence;
    };
    if (std::ranges::count_if(profile.tracks, same_sequence) < 2)
    {
        return SequenceLabel(track.sequence);
    }

    return SequenceLabel(track.sequence, EadTrackSettings(track));
}

std::string LibultraRateSettings(const LibultraRateChange& change)
{
    char rate[32];
    std::snprintf(rate, sizeof(rate), "rate %g", change.rate);

    return rate;
}

std::string LibmusTempoSettings(const LibmusTempoChange& change)
{
    return "tempo " + std::to_string(change.scale) + "/128";
}

std::string SbnChangeSettings(const SbnChange& change)
{
    std::vector<std::string> parts;
    if (change.mix != 0)
    {
        parts.push_back("mix " + std::to_string(change.mix));
    }

    if (change.near)
    {
        parts.emplace_back("near");
    }

    if (change.linked)
    {
        parts.emplace_back("linked");
    }

    if (change.levels != 0)
    {
        parts.push_back("track levels at " + xsflib::Hex(static_cast<uint32_t>(change.levels), 0, true));
    }

    return Joined(parts);
}

std::span<const GameProfile> Profiles()
{
    return kProfiles;
}

const GameProfile* FindProfile(const std::string& sha1)
{
    for (const GameProfile& profile : kProfiles)
    {
        if (sha1 == profile.sha1)
        {
            return &profile;
        }
    }

    return nullptr;
}

} // namespace ultralib::sequence_export::n64
