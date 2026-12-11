// SPDX-License-Identifier: MIT

// The games on libultra's sequence players (ALSeqPlayer and ALCSPlayer). A game keeps its songs in compressed or
// standard MIDI and its instruments in a bank file with a table of samples. The performer plays a song as the players
// do. The instruments follow libultra's synthesizer:
//
// - A sample plays at the output rate at its key map's base key, plus the key map's detune. The resampler stops at just
//   under an octave up.
// - A voice's volume is the product of the velocity, the envelope, the sample's volume, the channel's volume and the
//   player's volume. The envelope mixer squares it. Velocity, CC7 and CC11 act squared in SoundFont and SFZ too.
// - The envelope mixer's ramps are multiplicative: straight lines in decibels, ending at a target. A ramp to nothing
//   ends at an amplitude of 1/32768. A voice starts at that amplitude when it has an attack.
// - The mixer's pans are the sin/cos law of MIDI RP-036. A send to the auxiliary bus takes the same law from the dry
//   level.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "ntdlib/sequence_export/frame.h"

#include "ultralib/n64/al_synth.h"
#include "ultralib/n64/bank_file.h"
#include "ultralib/n64/midi.h"
#include "ultralib/n64/seq_file.h"
#include "ultralib/n64/ubi_midi.h"
#include "ultralib/sequence_export/n64/games.h"
#include "ultralib/sequence_export/n64/instruments.h"
#include "ultralib/sequence_export/n64/wave.h"

namespace ultralib::sequence_export::n64
{

// What a sequence player reads for a song.
struct LibultraSong
{
    std::vector<std::vector<ultralib::n64::MidiEvent>> tracks;
    int division = 48;
};

// What the game's code sets for a song.
struct LibultraSettings
{
    LibultraPlayer player = LibultraPlayer::kSdk;
    bool line_ramps = false; // the library's ramps are straight lines in amplitude
    int volume = 0x7FFF;     // the sequence player's volume
    bool oscillators = false;
    std::optional<ultralib::n64::AlEffect> effect = ultralib::n64::AlEffect::kNone;
    double rate = 1.0; // divides the time between the song's events

    // The form, the output rate, the custom effect's parameters and the frames of the game's synthesizer. They set the
    // effect's reverb time (LibultraProfile).
    ultralib::n64::AlSynthForm form = ultralib::n64::AlSynthForm::kStandard;
    int output_rate = 22050;
    std::span<const int32_t> custom_effect;
    std::optional<int> effect_frame_samples;

    // Multiplies the synthesizer's output, as a game's code that scales each finished audio buffer does.
    double output_gain = 1.0;
};

// A recorded song, and the index in the bank file's instruments of each of its presets.
struct LibultraPerformance
{
    Performance performance;
    std::vector<int32_t> instruments;
};

// Plays `song` on bank `bank` of `file`.
LibultraPerformance PerformLibultra(const LibultraSong& song, const ultralib::n64::BankFile& file,
                                    const ultralib::n64::Bank& bank, const LibultraSettings& settings,
                                    const PerformOptions& options);

// The zones of instrument `index` of `file`, except for their waves: each zone gets the index in `file.waves` of its
// wave in `wave_of_zone`, in the same order.
std::vector<Zone> LibultraZones(const ultralib::n64::BankFile& file, int32_t index, const LibultraSettings& settings,
                                std::vector<int32_t>& wave_of_zone);

// A game on libultra's sequence players.
class LibultraGame
{
public:
    // Reads the game's sequences and banks from `image`. The image stays valid while the game lives. Without a
    // profile, the files are found by their headers. Returns nullptr for an image without them.
    static std::unique_ptr<LibultraGame> Open(std::span<const uint8_t> image, const LibultraProfile* profile);

    std::vector<ntdlib::sequence_export::Sequence> Sequences() const;
    Conversion Convert(std::size_t index, const PerformOptions& options);

    // The count of the game's songs, and the bytes that the sequence player reads for song `number`.
    std::size_t SongCount() const;
    std::span<const uint8_t> SongFile(std::size_t number) const;

    // The events that Ubi's reader sends the player for `list`, one of the profile's lists. `known_bugs` sets how the
    // reader plays the known bugs, as a run in the console's mode resolves it.
    ultralib::n64::UbiSong PlayUbiList(const UbiList& list, xsflib::KnownBugSetting known_bugs) const;

    // The calls that Ubi's library makes for `list` in the console's mode, for frames of `frame_samples` samples each,
    // with the loop played until the frames run out (ultralib::n64::UbiCalls).
    ultralib::n64::UbiCallLog UbiListCalls(const UbiList& list, std::span<const uint32_t> frame_samples) const;

private:
    // A bank file, the place in the image of its samples, and its waves, each decoded once.
    struct Banks
    {
        ultralib::n64::BankFile file;
        std::size_t samples = 0;
        std::map<int32_t, std::shared_ptr<const Wave>> waves;
    };

    LibultraGame() = default;

    // Reads the bank file at `offset`, at the game's `address` for a file of addresses, and finds its samples. A place
    // of the samples other than 0 is the one that the profile gives.
    Banks ReadBanks(std::size_t offset, uint32_t address, std::size_t samples) const;

    // The label of song `index`, with its number in the game.
    std::string Label(std::size_t index, const std::string& settings) const;

    // Decodes wave `index` of `banks`.
    std::shared_ptr<const Wave> WaveAt(Banks& banks, int32_t index) const;

    // Gives `played` a preset for each of its instruments, from `banks`.
    void AddPresets(LibultraPerformance& played, Banks& banks, const LibultraSettings& settings) const;

    // The files of a list in the order that it plays them: the intro, then the loop from `loop_start` on.
    struct UbiListFiles
    {
        std::vector<std::span<const uint8_t>> files;
        std::size_t loop_start = 0;
    };

    UbiListFiles UbiFiles(const UbiList& list) const;

    // The library's level for `list`: the profile's volume times the list's.
    ultralib::n64::UbiLevel UbiListLevel(const UbiList& list) const;

    // The settings of the library for `list`, with `known_bugs` for its known bugs.
    ultralib::n64::UbiPlaySettings UbiSettings(const UbiList& list, xsflib::KnownBugSetting known_bugs) const;

    // Plays a list of Ubi's library.
    Conversion ConvertUbiList(const UbiList& list, const PerformOptions& options);

    // The number of songs that `set` holds.
    std::size_t SetSize(const LibultraSongSet& set) const;

    std::span<const uint8_t> image_;
    LibultraProfile profile_;
    std::vector<std::vector<uint8_t>> songs_;
    std::vector<ultralib::n64::HudsonSongRecord> records_; // each song's bank and volume, in Hudson's sequence bank
    std::vector<uint32_t> numbers_;                        // each song's number in an Iguana sound file
    std::vector<int32_t> item_volumes_;                    // each song's volume in an Iguana sound file
    std::vector<Banks> banks_;                             // the bank file of the profile, then of each other set
};

} // namespace ultralib::sequence_export::n64
