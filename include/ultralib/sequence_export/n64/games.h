// SPDX-License-Identifier: MIT

// The profiles of the games: what each game's code changes in its sound. The sound files say nothing of it. Each image
// with a profile is found by its hash.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "ultralib/n64/al_synth.h"
#include "ultralib/n64/ead_later.h"
#include "ultralib/n64/ead_middle.h"
#include "ultralib/n64/ead_script.h"
#include "ultralib/n64/iguana_sound.h"
#include "ultralib/n64/paper_mario_effects.h"
#include "ultralib/n64/ubi_midi.h"

namespace ultralib::sequence_export::n64
{

// The game's table of song volumes: a 16-bit volume at `offset + song * stride`, as offsets in the image. A song past
// the table's `count` plays at `other`.
struct SongVolumes
{
    std::size_t offset = 0;
    std::size_t stride = 0;
    std::size_t count = 0;
    int other = 0x7FFF;

    // The game's code scales each volume of the table before the songs play, such as by a music setting at boot. A
    // volume v of the table plays at v * scale / divisor, rounded toward zero.
    int scale = 1;
    int divisor = 1;
};

// A sequence's label: "Sequence 0x1A", with at least two digits.
std::string SequenceLabel(std::size_t index);

// The label of a version of sequence `index`: the sequence's label, followed in parentheses by `settings`. The settings
// set the version apart from the others. Without settings, the label is the sequence's label alone.
std::string SequenceLabel(std::size_t index, const std::string& settings);

// Whose player reads a game's songs on libultra's synthesizer.
enum class LibultraPlayer
{
    // The SDK's sequence players.
    kSdk,

    // The player that Ambrella wrote for Hey You, Pikachu!. It reads standard MIDI files and answers the controllers
    // of General MIDI.
    kAmbrella,

    // The SDK's compressed sequence player as HAL changed it for Pokémon Snap. A voice's volume holds the player's
    // scale in the place of the sound's volume, times a channel's scale out of 128. CC21 sets the player's scale. It
    // starts at 120. CC8 sets a channel's scale. It starts at 127.
    kHal,

    // The SDK's ALSeqPlayer, fed by Ubi Soft's SND library (ultralib/n64/ubi_midi.h). A tempo's microseconds a tick
    // follow the library's rule in single precision, without the SDK's whole microseconds.
    kUbi,
};

// A song of Ubi Soft's SND library: a list of the sequence file's files (ultralib/n64/ubi_midi.h).
struct UbiList
{
    uint32_t id = 0;       // the ID of the list's resource, for its label
    uint8_t volume = 0x7F; // the list's volume byte
    std::size_t loop_to = 0;
    std::span<const ultralib::n64::UbiListItem> items;
};

// A list's label: "List 0x400019".
std::string UbiListLabel(const UbiList& list);

// A song that the game's code also plays at another rate. The rate divides the time between the song's events. The
// tempo changes and the pitch doesn't. This version makes a track of its own.
struct LibultraRateChange
{
    std::size_t song = 0;
    double rate = 1.0;
};

// The settings of a rate change's track, for its label: "rate 0.798".
std::string LibultraRateSettings(const LibultraRateChange& change);

// Another set of songs, on a separate bank file, for a mode that the game code picks. The label of each song in the
// set ends with the number of the set: "set 2" for the first of these sets. The profile's songs are the first set.
struct LibultraSongSet
{
    std::size_t first_song = 0;
    std::size_t song_count = 0;
    std::size_t bank = 0; // the offset in the image of the set's bank file
};

struct LibultraProfile
{
    // The rate that the game gives the synthesizer. A sample plays at this rate at its key map's base key.
    uint32_t output_rate = 22050;

    // The offset in the image of the sequence file, and of the bank file that its songs play.
    std::size_t sequences = 0;
    std::size_t bank = 0;

    // The songs are in a table of Rare's compressed blocks. The image's bytes lead to the table.
    bool rare_sequences = false;

    // The songs are in Hudson's sequence bank of revision S2. Each song's record gives its bank in the bank file and
    // its volume.
    bool hudson_sequences = false;

    // The game's songs are `song_count` sequences of the file from `first_song` on. A count of 0 takes every sequence
    // from there. The songs keep their numbers in the file.
    std::size_t first_song = 0;
    std::size_t song_count = 0;

    // The other sets of songs. They come after the songs above.
    std::span<const LibultraSongSet> other_sets;

    // The songs are this many standard MIDI files, one after the other, from `sequences`.
    std::size_t midi_files = 0;

    LibultraPlayer player = LibultraPlayer::kSdk;

    // The game's library ramps a voice's volume in a straight line of amplitude, where the SDK's multiplies. The
    // compact libraries do, and GoldenEye 007's does.
    bool line_ramps = false;

    // The volume that the game gives the sequence player for a song, if it has a table.
    SongVolumes volumes;
    std::span<const uint16_t> volume_list;
    int volume = 0x7FFF;

    // The game's sequence player has the SDK's oscillators (ALSeqpConfig's initOsc). Without them, a bank's tremolo and
    // vibrato do nothing.
    bool oscillators = false;

    // The bend range in cents that the game's code gives every program of its bank after loading it. 0 keeps the
    // bank's ranges.
    int program_bend_range = 0;

    // The effect that the game's synthesizer has on its auxiliary bus: ALSynConfig's fxType. Without an effect, the bus
    // mixes into the main bus. No value means that the effect isn't known. The sequences' sends then go out as they
    // would to an effect.
    std::optional<ultralib::n64::AlEffect> effect = ultralib::n64::AlEffect::kNone;

    // The form of the game's synthesizer, and the parameters of a custom effect in alFxNew's order. A custom effect
    // without them has no reverb time.
    ultralib::n64::AlSynthForm form = ultralib::n64::AlSynthForm::kStandard;
    std::span<const int32_t> custom_effect;

    // The samples of the game's frames, where the effect's response in them differs from its response in the frames of
    // AlEffectTime: the commonest frame of the game's audio tasks. No value takes AlEffectTime's frames.
    std::optional<int> effect_frame_samples;

    std::span<const LibultraRateChange> rate_changes;

    // The songs of Ubi Soft's SND library, in place of the sequence file's songs, and the volume that the game's code
    // gives every list. The library scales a list's volume byte by it, out of 128.
    std::span<const UbiList> ubi_lists;
    int ubi_volume = 0x7F;

    // The songs are the items of Iguana Entertainment's sound file at `sequences` whose data is a compressed MIDI file
    // (ultralib/n64/iguana_sound.h). Each song keeps the item's number, and plays at the volume that the item's record
    // and the game's music setting give.
    bool iguana_sounds = false;
    uint16_t music_setting = ultralib::n64::kIguanaDefaultMusicSetting;

    // The address at which the game's code maps the bank file, for a file whose objects point to each other by their
    // addresses. 0 reads a file of offsets.
    uint32_t bank_address = 0;

    // The offset in the image of the bank's samples, where the game's code gives it. 0 finds the place by the waves'
    // loops.
    std::size_t samples = 0;
};

// A call of the game's code that changes a sequence while it plays, at an audio frame after its start. Ocarina of
// Time's function at 0x800C5CD8 sets Ganon's Tower's music for each room in this way. The call sets every channel's
// pan weight. Its second part, at 0x800C5D84, sets the player's volume scale, writes a channel's IO port and gives a
// reverb to each channel whose IO port holds a value. -1 leaves a setting out.
struct EadGameCall
{
    int frame = -1;       // the audio frame of the call
    int volume_delay = 0; // the audio frames that the second part waits after the first
    int pan_weight = -1;  // every channel's pan weight
    int volume = -1;      // the player's volume scale, out of 127
    int io_channel = -1;  // the channel whose IO port the second part writes
    int io_port = 0;
    int io_value = 0;
    int reverb_port = -1; // the IO port whose value v gives a channel a reverb of v - volume + 127, or 127 out of range
};

// A way that an EAD game's code plays a sequence, where it has more than one.
struct EadTrack
{
    std::size_t sequence = 0;
    int variation = 0;            // the value that the game's call gives the sequence's variation commands
    uint16_t silent_channels = 0; // the channels that the game's code fades to nothing
    int tempo_change = 0;         // the later engine's change of tempo that the game's code sets, in beats a minute

    // What the game's code writes to the later engine's ports before it starts the sequence. -1 stands for nothing.
    std::array<int8_t, 8> ports = {-1, -1, -1, -1, -1, -1, -1, -1};

    EadGameCall call; // what the game's code changes while the sequence plays

    // The volume out of 127 that the sequence plays at in the game, in place of the volume of the game's table. -1
    // keeps the table's.
    int song_volume = -1;
};

// A track's ports, with a value in one of them or two.
constexpr std::array<int8_t, 8> EadPorts(std::size_t port, int8_t value, std::size_t second = 8,
                                         int8_t second_value = -1)
{
    std::array<int8_t, 8> ports = {-1, -1, -1, -1, -1, -1, -1, -1};
    ports[port] = value;
    if (second < ports.size())
    {
        ports[second] = second_value;
    }

    return ports;
}

// How a build of an EAD engine turns volumes and an envelope into a note's amplitude. Each envelope moves in straight
// lines from point to point. The builds differ in what those lines run between and in what they square.
enum class EadLevels
{
    // The lines run between the envelope's values. The amplitude is the line's square, times the volumes.
    kEarly,

    // The lines run between the squares of the envelope's values. The amplitude is the line's square, times the
    // volumes. The velocity's square arrives at the mixer as it stands: 127 squared out of 32768.
    kEnvelopeSquared,

    // The lines run between the squares of the envelope's values. The amplitude is the line, times the square of the
    // volumes.
    kVolumesSquared,
};

// A session of an EAD game, as far as its reverbs go: an entry of the game's table of sessions. The early engine has
// one reverb, without downsampling, in the middle engine's form.
struct EadSession
{
    std::span<const ultralib::n64::EadMiddleReverb> reverbs; // the early and middle engines'
    std::span<const ultralib::n64::EadLaterReverb> later_reverbs;
    double output_rate = 0.0; // the console's output rate in the session, or 0 for the profile's
};

// A game on one of Nintendo EAD's sound engines.
struct EadProfile
{
    ultralib::n64::EadEngine engine = ultralib::n64::EadEngine::kEarly;

    // The rate of the game's output, and the rate of a sample at a tuning of 1. The engine's early builds take the two
    // for the same.
    double output_rate = 32006.0;
    double wave_rate = 32006.0;
    int updates_per_frame = 4;

    EadLevels levels = EadLevels::kEarly;

    // The game's build of the engine reads an envelope's point with the delay kEnvelopeSkip as a command that takes no
    // time.
    bool envelope_skip = false;

    // The layers that a channel holds in the game's build of the later engine. The number of a layer past them stands
    // for the first.
    std::size_t channel_layers = 4;

    // The game's build of the later engine reads a vibrato as 65536 / (wave * depth / 4096 + 65536).
    bool inverse_vibrato = false;

    // The game's build of the middle engine builds its lists for the standard microcode, as Wave Race 64's does.
    bool standard_microcode = false;

    // The scale that the game's code gives the sequence player for its music.
    double player_volume = 1.0;

    // The scale of each sequence's player, by the sequence's number, where the game gives its players different ones. A
    // sequence past the end, or with 0, takes `player_volume`.
    std::span<const float> sequence_player_volumes;

    // The game's table of levels for the player's scale: a byte for each sequence from `first_player_level` on, out of
    // 127, as an offset in the image. A value above 127 names an entry of the second table.
    std::size_t player_levels = 0;
    std::size_t player_levels_indirect = 0;
    std::size_t first_player_level = 0;
    std::size_t player_level_count = 0;

    // The game's table of music volumes: a byte for each sequence, out of 127, as an offset in the image.
    std::size_t song_volumes = 0;
    std::size_t song_volumes_count = 0;

    // The sequences that only play the game's sound effects.
    std::span<const std::size_t> effect_sequences;

    // The value that the game's call gives a sequence's variation commands. The engine's default is -1.
    int variation = -1;

    // The sequences that the game's code plays in more than one way. Each way is a track. Another sequence is one
    // track.
    std::span<const EadTrack> tracks;

    // The game's sessions, and the session that the game plays each sequence in first or most, by the sequence's
    // number. A sequence past the end of `sequence_sessions` plays in session 0. A profile without sessions gives no
    // reverb times.
    std::span<const EadSession> sessions;
    std::span<const uint8_t> sequence_sessions;
};

// The settings that `track` sets, for its label: "variation -128, without channels 6, 9, 10 and 11", "port 2 = 1",
// "tempo +17" or "volume 80" for a call's volume. Empty for a track that sets none.
std::string EadTrackSettings(const EadTrack& track);

// The label of `track`: its sequence's label, with the track's settings where `profile` has other tracks of the same
// sequence.
std::string EadTrackLabel(const EadProfile& profile, const EadTrack& track);

// A bank of a game on the N64 Music Tools: the offsets in the image of its table of waves and of its samples.
struct LibmusBankPlace
{
    std::size_t first_song = 0; // the songs from this one on, up to the next bank's, play on this bank
    std::size_t pointers = 0;
    std::size_t samples = 0;
};

// A game that keeps its songs as packed files in a directory. The directory holds a file's start and end in the image.
// One file holds the game's table of songs. Each of the table's entries holds the number of a file and the address of
// a name.
struct LibmusFiles
{
    std::size_t directory = 0;
    std::size_t table_file = 0;
    std::size_t table = 0; // the table's offset in its file
    std::size_t table_count = 0;
    uint32_t file_address = 0; // the address where the game's code loads the table's file
};

// A game that reads its songs as files of the cartridge. A table holds the start of each file, from `base`, and its
// size, in a word each. A table of halfwords gives the file of each song, by its number in the game.
struct LibmusFileTable
{
    std::size_t table = 0;
    std::size_t base = 0;
    std::size_t song_files = 0; // the table of halfwords, as an offset in the image
    std::size_t first_song = 0; // the number of the game's first song
};

// A change that the game's code makes to a song's tempo, from a time after the song's start.
struct LibmusTempoChange
{
    std::size_t song = 0;
    int scale = 128; // out of 128

    // The game's code also plays the song without the change. This version then makes a track of its own.
    bool beside = false;
};

// The settings of a tempo change, for the label of its track: "tempo 142/128".
std::string LibmusTempoSettings(const LibmusTempoChange& change);

// A song of a game on the N64 Music Tools, at a place in the image that the profile gives. The game's code gives the
// song's channels a volume and a reverb base.
struct LibmusSong
{
    std::size_t start = 0;
    std::size_t end = 0;
    bool deflated = false; // the file is a raw DEFLATE stream
    int volume = 0x80;
    int reverb_base = 0;
};

// A game on Software Creations' N64 Music Tools.
struct LibmusProfile
{
    uint32_t output_rate = 22050;

    // The effect that the game's synthesizer has on its auxiliary bus: ALSynConfig's fxType. No value means that the
    // effect isn't known. The form of the synthesizer, the parameters of a custom effect in alFxNew's order and the
    // filters set its reverb time (AlEffectSettings).
    std::optional<ultralib::n64::AlEffect> effect = ultralib::n64::AlEffect::kNone;
    ultralib::n64::AlSynthForm form = ultralib::n64::AlSynthForm::kStandard;
    std::span<const int32_t> custom_effect;
    bool filters_stay_clear = false;
    std::optional<int> effect_frame_samples; // as in LibultraProfile

    // Songs in the library's early form, with no master track and without a song's table of waves.
    bool early_form = false;

    // The library's early player plays the songs. Each note takes a new voice, and the last note's release goes on
    // beside it. An envelope's times count ticks whatever its speed, and a note starts at nothing. A voice's volume
    // stops at its top after the master volume. Pokémon Stadium has this player. Gex 64 plays songs of the early form
    // on the later player.
    bool early_player = false;

    // A voice's volume stops at its top while the note's envelope stands above some value. With this set, the note's
    // preset plays the envelope cut off at that value. Without it, the note takes a lower velocity, and the envelope's
    // lower values play too quiet. The cut follows the later player, where the stop comes before the master volume. No
    // game has it with `early_player`.
    bool clipped_envelopes = false;

    // The main loop follows a channel's later passes where they differ from its first. The player keeps most of a
    // channel's settings from the end of one pass into the next. The bend range is one of them. Runs of Gex 64's code
    // confirm it there. Without this, the main loop plays every pass as the first.
    bool loop_on_later_passes = false;

    // The game's compressed directory of a bank and songs, as an offset in the image, or 0 if it has none.
    std::size_t directory = 0;

    // The game's table of songs: the offsets in the image of each song's start and end, or of each start alone where
    // `song_ends` is set.
    std::size_t songs = 0;
    std::size_t song_count = 0;

    // The ends of the songs, if the game keeps them in a table apart from the starts at `songs`.
    std::size_t song_ends = 0;

    // The game's files on the cartridge, if it reads its songs that way. The songs are `song_count` songs from the
    // first song of the table. The songs keep their numbers in the game.
    LibmusFileTable cartridge_files;

    // The game's table of music volumes, as an offset in the image: the byte after the first of each entry.
    std::size_t song_volumes = 0;
    std::size_t song_volume_stride = 4;

    // The volumes that the game's code gives each song, if they aren't in a table.
    std::span<const uint8_t> song_volume_list;

    // The volume that the game's code gives all its songs, if it isn't 0.
    int song_volume = 0;

    // The volume that the game's code gives all its songs.
    int master_volume = 0x7FFF;

    std::span<const LibmusBankPlace> banks;

    // The game's packed files, if it keeps its songs that way.
    LibmusFiles files;

    std::span<const LibmusTempoChange> tempo_changes;

    // The game's songs, if the profile places each one. The songs of each bank follow one another, and `banks` gives
    // the first song of each.
    std::span<const LibmusSong> song_list;
};

// A game on Intelligent Systems' engine. The image holds the archive, and the game's code holds the engine's tables.
// What the game's code changes in a song while it plays. Each change is a track of its own.
struct SbnChange
{
    std::size_t song = 0;
    int mix = 0;            // the value that the song's branches read
    bool near = false;      // the game's code gives the mix its near level, not its full level
    bool linked = false;    // the linked tracks play in place of the tracks that they link to
    std::size_t levels = 0; // a list of tracks and levels in the image, or 0 for none
};

// The settings of a change, for the label of its track: "mix 4, near", "linked" or "track levels at 0x541B8".
std::string SbnChangeSettings(const SbnChange& change);

struct SbnProfile
{
    uint32_t output_rate = 32006;

    // The game's table of ticks a beat, a byte for each of a song's 8 timing presets, as an offset in the image.
    std::size_t ticks_per_beat = 0;

    // The game's table of an envelope's times, in microseconds.
    std::size_t envelope_times = 0;
    std::size_t envelope_time_count = 0;

    // The game's table of 40 bytes that turns the first byte of a custom envelope's step into an index of the times.
    std::size_t custom_times = 0;

    // The lists of the game's default envelope: press, then release, of four bytes each.
    std::size_t default_envelope = 0;

    // The game's table of the factors of a tuning, as floats: 128 and 32 above unity, then 128 and 128 below. The
    // conversion computes a tuning's ratio, and only the model of the engine reads this table.
    std::size_t tune_scaling = 0;

    std::span<const SbnChange> changes;

    // The effect that each version of a song starts with where it sets none (ultralib/n64/paper_mario_effects.h).
    std::span<const ultralib::n64::PaperMarioStartEffect> start_effects;
};

struct GameProfile
{
    const char* sha1 = nullptr;
    LibultraProfile libultra;
    const EadProfile* ead = nullptr;       // the game's engine is one of EAD's, if it isn't null
    const LibmusProfile* libmus = nullptr; // the game's engine is the N64 Music Tools, if it isn't null
    const SbnProfile* sbn = nullptr;       // the game's engine is Intelligent Systems', if it isn't null

    // The game streams its music from the cartridge as waves. It has no sequences to convert.
    bool streamed_music = false;
};

// Every game with a profile.
std::span<const GameProfile> Profiles();

// The profile of the image with `sha1`, or nullptr.
const GameProfile* FindProfile(const std::string& sha1);

} // namespace ultralib::sequence_export::n64
