// SPDX-License-Identifier: MIT

#include "ultralib/n64/ubi_midi.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "seqlib/midi/controllers.h"
#include "seqlib/midi/encoder.h"
#include "seqlib/midi/performance.h"
#include "xsflib/binary.h"
#include "xsflib/bytes.h"

#include "ultralib/machine/constants.h"

namespace ultralib::n64
{

namespace
{

// A record's tag, and the places of its fields: the tempo's percentage, the effect, and the masks of the mutes, the
// scales of CC7, the offsets of CC10 and the offsets of CC91. A byte for each channel in a mask follows the masks, in
// that order.
constexpr std::string_view kHeaderTag = "MTHXVER1";
constexpr std::size_t kHeaderTempo = 8;
constexpr std::size_t kHeaderEffect = 10;
constexpr std::size_t kHeaderMutes = 11;
constexpr std::size_t kHeaderVolumes = 13;
constexpr std::size_t kHeaderPans = 15;
constexpr std::size_t kHeaderEffects = 17;
constexpr std::size_t kHeaderSize = 19;
constexpr float kPercent = 100.0F;

namespace midi = seqlib::midi;

constexpr int kChannels = 16;

// What the loader (0x800B1058) sets for each channel at the start of a file: no program, so that the reader drops the
// channel's notes, CC7 at its top, CC10 at the centre and CC91 at nothing. Channel 10 gets program 127, which the
// reader also sends in place of every program change on the channel.
constexpr uint8_t kNoProgram = 0x80;
constexpr uint8_t kPercussionProgram = 0x7F;
constexpr uint8_t kTop = 0x7F;
constexpr uint8_t kCentre = 0x3F;
constexpr int kDefaultBeatsPerMinute = 120;
constexpr int kRecordsOnlyDivision = 480;

// The division that the loader sets, which a record keeps.
constexpr int kRecordDivision = 120;

// The reader scales the velocities of channel 10 by a byte for each key (0x800DCD65 + key). Every byte from key 35 to
// key 87 is 127. The model takes 127 for the other keys too: no file of the game plays channel 10.
constexpr int kPercussionScale = 0x7F;

// The flush at a file's end turns off the notes that the reader holds: three words of bits a channel (0x800F2658),
// for keys 0 to 95. It recentres the bends with a value of 0x2000.
constexpr int kHeldKeys = 96;
constexpr uint8_t kBendCentreHigh = 0x40;

// The level (0x800A8650): the song's volume byte times the library's 127 times 2 (0x800AA01C). From 0x64C9 up, the
// player's volume stays at its top, and the velocities scale by the level times 0.005, out of 128. Below it, the
// player's volume is the level times 1.27.
constexpr int kLibraryVolume = 0x7F;
constexpr int kLevelSplit = 0x64C9;
constexpr double kVelocityPerLevel = 0.005;
constexpr double kVolumePerLevel = 1.27;
constexpr int kTopPlayerVolume = 0x7FFF;
constexpr int kFullVelocityScale = 0x80;

// The microseconds a minute in single precision, and the tempo of a beat a tick at 120 beats a minute.
constexpr float kMicrosecondsPerMinute = 6.0e7F;
constexpr double kHalfSecond = 500000.0;
constexpr float kNominalBeatsPerMinute = 120.0F;

constexpr double kMicrosecondsPerSecond = 1000000.0;
constexpr double kSecondsPerMinute = 60.0;

// A walk of a list ends after this many items without a repeat of its state.
constexpr std::size_t kMostListSteps = 4096;

// The conversion plays the loop's files this many times to find a pass that the next plays call for call.
constexpr std::size_t kLoopPasses = 6;

// A list whose files play for longer than this many frames doesn't end: about 19 hours.
constexpr std::size_t kMostFrames = std::size_t{1} << 22;

// The order of the song's events at one tick and one place among the library's calls: the loop start, the tempo, the
// calls, then the loop end.
enum class Rank
{
    kLoopStart,
    kTempo,
    kEvent,
    kLoopEnd,
};

// An event of the song: its tick, its place among the library's calls, its rank there, and the event.
struct Sent
{
    int64_t tick = 0;
    std::size_t order = 0;
    Rank rank = Rank::kEvent;
    MidiEvent event;
};

// A file of a list: a record, or a MIDI file's events and division.
struct ListFile
{
    bool header = false;
    UbiHeader record;
    std::vector<MidiEvent> events;
    int division = 0;
};

// A tempo of the song: its tick, the count of the library's calls before it, the reader's beats a minute with the
// record's factor, and the microseconds a beat of its tempo event.
struct TempoSegment
{
    int64_t tick = 0;
    std::size_t order = 0;
    int beats_per_minute = 0;
    uint32_t event_microseconds = 0;
};

// A place among the library's calls, after the resend that follows a file's load: the count of files played before,
// the frame, the count of calls before it, and the song's tick of a call at the start of the frame there.
struct LoadMark
{
    std::size_t file = 0;
    int64_t frame = 0;
    std::size_t calls = 0;
    int64_t tick = 0;
};

// What the library does with the files of a list: its calls with the song's tick of each, the marks of the loads, the
// song's tempos, the tick at which a next file would start, and whether the fix of kUbiEarlyControllers moves an event.
struct LibraryLog
{
    std::vector<UbiCall> calls;
    std::vector<int64_t> ticks;
    std::vector<LoadMark> marks;
    std::vector<TempoSegment> tempos;
    int64_t end_tick = 0;
    bool fixed = false;
};

uint8_t ClampToByte(int value)
{
    return static_cast<uint8_t>(std::clamp(value, 0, 0x7F));
}

MidiEvent ChannelEvent(uint8_t status, uint8_t data1, uint8_t data2)
{
    MidiEvent event;
    event.status = status;
    event.data1 = data1;
    event.data2 = data2;

    return event;
}

// The microseconds a beat of a tempo event for the reader's tempo, as UbiBeatsPerMinute reads it with a factor of 1:
// the file's value where it gives that tempo, or else the whole microseconds of a beat at it, rounded down.
uint32_t TempoEventMicroseconds(int beats_per_minute, std::optional<uint32_t> file_value)
{
    if (file_value && UbiBeatsPerMinute(*file_value, 1.0F) == beats_per_minute)
    {
        return *file_value;
    }

    return static_cast<uint32_t>(60000000 / beats_per_minute);
}

MidiEvent TempoEvent(uint32_t microseconds_per_beat)
{
    MidiEvent event;
    event.status = midi::status::kMeta;
    event.type = midi::meta::kTempo;
    event.payload = {static_cast<uint8_t>(microseconds_per_beat >> 16),
                     static_cast<uint8_t>(microseconds_per_beat >> 8), static_cast<uint8_t>(microseconds_per_beat)};

    return event;
}

// A record's bytes for the channels of the mask at `mask_place`, from `place` on, or `other` for the channels without a
// bit. `place` moves past the bytes.
std::array<uint8_t, kChannels> ReadChannelBytes(std::span<const uint8_t> file, std::size_t mask_place,
                                                std::size_t& place, uint8_t other)
{
    std::array<uint8_t, kChannels> values;
    values.fill(other);
    const uint16_t mask = xsflib::LoadBe16(file.data() + mask_place);
    for (int channel = 0; channel < kChannels; channel++)
    {
        if (((mask >> channel) & 1) == 0)
        {
            continue;
        }

        if (place >= file.size())
        {
            throw xsflib::FormatError("Ubi's record of channel settings is cut short");
        }

        values[static_cast<std::size_t>(channel)] = file[place];
        place++;
    }

    return values;
}

ListFile ReadListFile(std::span<const uint8_t> bytes)
{
    ListFile file;
    if (IsUbiHeader(bytes))
    {
        file.header = true;
        file.record = ParseUbiHeader(bytes);
        return file;
    }

    const StandardMidi midi = StandardMidi::Parse(bytes);
    if (midi.Division() == 0 || (midi.Division() & 0x8000) != 0)
    {
        throw xsflib::FormatError("a MIDI file of the list doesn't count ticks a beat");
    }

    file.division = midi.Division();
    if (midi.TrackCount() > 0)
    {
        file.events = midi.DecodeTrack(0);
    }

    return file;
}

// The model of Ubi's tick (0x800A8F34) and reader (0x800B1528), statement by statement in the game's single precision.
// Each call of Tick is a call of the game's tick. The song's ticks count `division` a beat from the list's start:
// - A timed event keeps its tick of the file.
// - A call at the start of a frame gets the larger of two ticks: the frame's start, rounded down, and the tick of the
//   frame's latest send with no offset. The player plays that send first.
// - A file that follows an end that waited for the frame starts at the frame's start, rounded to a tick. Otherwise it
//   starts at the end's tick.
class Library
{
public:
    // Plays `count` files: those of `files` in order, and from `loop_start` on again and again.
    Library(std::span<const ListFile> files, std::size_t loop_start, std::size_t count, const UbiPlaySettings& settings,
            int division);

    // One call of the tick for a frame of `length` microseconds. Returns false once the files have run out.
    bool Tick(float length);

    const LibraryLog& Log() const;

private:
    void Post(UbiCallKind kind, int32_t offset, uint8_t status, uint8_t data1, uint8_t data2, int64_t tick);
    int64_t FileTick(uint32_t delta) const;
    int64_t FrameStartTick() const;
    void SendTimed(int32_t offset);
    void PostEarly(UbiCallKind kind, uint8_t channel, uint8_t value, uint32_t delta);
    int FactoredBeatsPerMinute() const;
    void RecordTempo();
    void LoaderTempo();
    void AddTempo(int64_t tick, std::optional<uint32_t> file_value);
    void Load();
    void Resend();
    void Flush();
    uint8_t Velocity(int channel, uint8_t value) const;
    uint32_t Read();

    std::span<const ListFile> files_;
    const UbiPlaySettings& settings_;
    const bool early_; // whether the conversion plays kUbiEarlyControllers
    const int division_;
    LibraryLog log_;

    // The tick's variables: the frame's length (0x800C5210), the time into the frame (0x800C51FC), the ticks into the
    // frame (0x800C5214), the held event's ticks (0x800C520C), the flag of a held event (0x800C51E0) and its bytes
    // (0x800C5208). The player's microseconds a tick (player + 0x24) change only at the top of the tick's loop.
    int64_t frame_ = -1;
    float length_ = 0.0F;
    float time_ = 0.0F;
    float frame_ticks_ = 0.0F;
    float held_ticks_ = 0.0F;
    bool holding_ = false;
    uint8_t status_ = 0;
    uint8_t data1_ = 0;
    uint8_t data2_ = 0;
    uint32_t tick_microseconds_ = 0;

    // The files that the library plays, the count of them, and the count played before the current one.
    std::size_t loop_start_ = 0;
    std::size_t count_ = 0;
    std::size_t played_ = 0;

    // The reader's object: the file and its next event, the tempo (+0x08) and the record's factor, the microseconds a
    // tick (+0x10), the ticks a microsecond (+0x14), the division (+0x1A), and the flag of the resend (0x800C54E4).
    std::size_t file_ = 0;
    std::size_t place_ = 0;
    int beats_per_minute_ = kDefaultBeatsPerMinute;
    float tempo_factor_ = 1.0F;
    float microseconds_per_tick_ = 0.0F;
    float ticks_per_microsecond_ = 0.0F;
    int file_division_ = kRecordDivision;
    bool dirty_ = false;

    // The song's ticks: the tick of the file's start, the file's ticks up to the event last read, the song's ticks of
    // one of the file's, the wait of a waited end for the next frame in the file's ticks, the frame's start, and the
    // tick of a call at the frame's start. In the fixed form, a call at a frame's start never goes ahead of an event
    // that the fix moved later.
    double origin_ = 0.0;
    double place_ticks_ = 0.0;
    double scale_ = 1.0;
    bool waited_ = false;
    double wait_ = 0.0;
    double frame_place_ = 0.0;
    int64_t tie_tick_ = 0;
    int64_t last_fixed_tick_ = 0;
    bool loaded_ = false;

    // The library's tables of the channels.
    std::array<bool, kChannels> mutes_{};
    std::array<uint8_t, kChannels> volume_scales_{};
    std::array<int8_t, kChannels> pan_offsets_{};
    std::array<int8_t, kChannels> effect_offsets_{};
    std::array<uint8_t, kChannels> programs_{};
    std::array<uint8_t, kChannels> volumes_{};
    std::array<uint8_t, kChannels> pans_{};
    std::array<uint8_t, kChannels> effects_{};
    std::array<uint8_t, kChannels> sent_volumes_{};
    std::array<uint8_t, kChannels> sent_pans_{};
    std::array<uint8_t, kChannels> sent_effects_{};
    std::array<std::bitset<kHeldKeys>, kChannels> held_{};
    std::bitset<kChannels> bent_{};
};

Library::Library(std::span<const ListFile> files, std::size_t loop_start, std::size_t count,
                 const UbiPlaySettings& settings, int division)
    : files_(files),
      settings_(settings),
      early_(settings.bugs.Plays(kUbiEarlyControllers)),
      division_(division),
      loop_start_(loop_start),
      count_(loop_start < files.size() ? count : std::min(count, files.size()))
{
    // What the library last sent each channel, before the list starts: the values of a file's start. The title's list
    // sends no CC7 at its start.
    volume_scales_.fill(kTop);
    sent_volumes_.fill((kTop * kTop) >> 7);
    sent_pans_.fill(kCentre);
    if (count_ > 0)
    {
        Load();
    }
}

const LibraryLog& Library::Log() const
{
    return log_;
}

bool Library::Tick(float length)
{
    if (played_ >= count_)
    {
        return false;
    }

    // The frame's start in the song: the place of the held event less the ticks that it has left, or the place of an
    // end that waited for the frame, plus the wait.
    frame_++;
    frame_place_ = !holding_ ? origin_ + place_ticks_ * scale_
                   : waited_ ? origin_ + (place_ticks_ + wait_) * scale_
                             : origin_ + (place_ticks_ - static_cast<double>(held_ticks_)) * scale_;
    tie_tick_ = static_cast<int64_t>(std::floor(frame_place_));
    length_ = length;
    time_ = 0.0F;
    frame_ticks_ = 0.0F;
    while (true)
    {
        // The top of the loop (0x800A8FD0): the resend, then the player's microseconds a tick (0x800A9024).
        if (dirty_)
        {
            Resend();
        }

        if (loaded_)
        {
            loaded_ = false;
            log_.marks.push_back({played_, frame_, log_.calls.size(), FrameStartTick()});
        }

        tick_microseconds_ = static_cast<uint32_t>(static_cast<int32_t>(microseconds_per_tick_));
        if (holding_)
        {
            // The held event (0x800A9030), which waits while it lies past the frame.
            time_ = time_ + held_ticks_ * microseconds_per_tick_;
            if (length_ < time_)
            {
                held_ticks_ = (time_ - length_) * ticks_per_microsecond_;
                return true;
            }

            if (status_ == midi::meta::kEndOfTrack)
            {
                // A file's end (0x800A90CC): the flush, then the next file. Where the flag at song + 0xA8 is set, the
                // tick returns here without clearing the held event (0x800A9154). The model leaves the flag out.
                Flush();
                played_++;
                origin_ = waited_ ? std::round(frame_place_) : origin_ + place_ticks_ * scale_;
                waited_ = false;
                if (played_ >= count_)
                {
                    log_.end_tick = std::llround(origin_);
                    return false;
                }

                file_ = played_ < files_.size() ? played_
                                                : loop_start_ + (played_ - loop_start_) % (files_.size() - loop_start_);
                Load();
            }
            else if ((status_ & midi::status::kKindMask) != midi::status::kProgram)
            {
                SendTimed(static_cast<int32_t>(held_ticks_ + 0.0F));
            }

            // 0x800A9170
            holding_ = false;
            frame_ticks_ = held_ticks_;
            continue;
        }

        // The next event (0x800A918C). A file's end waits for the next frame where it lies inside this one (0x800A91EC
        // to 0x800A9254).
        const uint32_t delta = Read();
        place_ticks_ += static_cast<double>(delta);
        held_ticks_ = static_cast<float>(static_cast<double>(delta));
        if (status_ == midi::meta::kEndOfTrack)
        {
            const float time = time_ + held_ticks_ * microseconds_per_tick_;
            waited_ = !(length_ < time);
            wait_ = waited_ ? static_cast<double>(length_ - time) * static_cast<double>(ticks_per_microsecond_) : 0.0;
            time_ = time;
            held_ticks_ = length_ < time ? (time - length_) * ticks_per_microsecond_ : 0.0F;
            holding_ = true;
            return true;
        }

        time_ = time_ + held_ticks_ * microseconds_per_tick_;
        if (length_ < time_)
        {
            held_ticks_ = (time_ - length_) * ticks_per_microsecond_;
            holding_ = true;
            return true;
        }

        // The offset counts the frame's ticks at the tempo of each event's read (0x800A92C0 to 0x800A92F4).
        if ((status_ & midi::status::kKindMask) != midi::status::kProgram)
        {
            SendTimed(static_cast<int32_t>((frame_ticks_ + held_ticks_) + 0.0F));
        }

        frame_ticks_ = frame_ticks_ + held_ticks_;
    }
}

void Library::Post(UbiCallKind kind, int32_t offset, uint8_t status, uint8_t data1, uint8_t data2, int64_t tick)
{
    UbiCall call;
    call.frame = frame_;
    call.kind = kind;
    call.offset = offset;
    call.tick_microseconds = kind == UbiCallKind::kSendMidi ? tick_microseconds_ : 0;
    call.status = status;
    call.data1 = data1;
    call.data2 = data2;
    log_.calls.push_back(call);
    log_.ticks.push_back(tick);
}

// The song's tick of the file's place `delta` ticks after the event last read.
int64_t Library::FileTick(uint32_t delta) const
{
    return std::llround(origin_ + (place_ticks_ + static_cast<double>(delta)) * scale_);
}

int64_t Library::FrameStartTick() const
{
    return early_ ? tie_tick_ : std::max(tie_tick_, last_fixed_tick_);
}

// alSeqpSendMidi for the event last read, `offset` ticks into the frame.
void Library::SendTimed(int32_t offset)
{
    const int64_t tick = FileTick(0);
    Post(UbiCallKind::kSendMidi, offset, status_, data1_, data2_, tick);
    if (offset == 0)
    {
        tie_tick_ = std::max(tie_tick_, tick);
    }
}

// A call that the reader makes when it reads an event, `delta` of the file's ticks after the event last read. The game
// plays it at the start of the frame. The fix plays it at its tick of the file.
void Library::PostEarly(UbiCallKind kind, uint8_t channel, uint8_t value, uint32_t delta)
{
    int64_t tick = FrameStartTick();
    if (!early_)
    {
        tick = FileTick(delta);
        log_.fixed = log_.fixed || tick != tie_tick_;
        last_fixed_tick_ = std::max(last_fixed_tick_, tick);
    }

    Post(kind, 0, channel, value, 0, tick);
}

// The tempo with the record's factor (0x800B0F2C), rounded towards zero.
int Library::FactoredBeatsPerMinute() const
{
    return static_cast<int>(static_cast<float>(static_cast<double>(beats_per_minute_)) * tempo_factor_);
}

// The tempo of a tempo event and of a record (0x800B1760, 0x800B0F9C).
void Library::RecordTempo()
{
    microseconds_per_tick_ = UbiMicrosecondsPerTick(FactoredBeatsPerMinute(), file_division_);
    ticks_per_microsecond_ = 1.0F / microseconds_per_tick_;
}

// The tempo of the loader of a MIDI file and of the resend (0x800B1200, 0x800B0A18), which can differ from the other in
// the last bit.
void Library::LoaderTempo()
{
    const double beat =
        kSecondsPerMinute / static_cast<double>(static_cast<float>(static_cast<double>(FactoredBeatsPerMinute())));
    microseconds_per_tick_ =
        static_cast<float>(beat * kMicrosecondsPerSecond / static_cast<double>(static_cast<float>(file_division_)));
    ticks_per_microsecond_ = 1.0F / microseconds_per_tick_;
}

// A tempo of the song from `tick` on. The song keeps the beats a minute: the last bit of the library's microseconds a
// tick stays out of it.
void Library::AddTempo(int64_t tick, std::optional<uint32_t> file_value)
{
    const int beats_per_minute = std::max(FactoredBeatsPerMinute(), 1);
    if (!log_.tempos.empty() && log_.tempos.back().beats_per_minute == beats_per_minute)
    {
        return;
    }

    const TempoSegment segment{tick, log_.calls.size(), beats_per_minute,
                               TempoEventMicroseconds(beats_per_minute, file_value)};
    if (!log_.tempos.empty() && log_.tempos.back().tick == tick)
    {
        log_.tempos.back() = segment;
    }
    else
    {
        log_.tempos.push_back(segment);
    }
}

// The loader (0x800B1058), and a record's settings (0x800B0D88).
void Library::Load()
{
    const ListFile& file = files_[file_];
    programs_.fill(kNoProgram);
    programs_[midi::kDrumChannel] = kPercussionProgram;
    volumes_.fill(kTop);
    pans_.fill(kCentre);
    effects_.fill(0);
    file_division_ = kRecordDivision;
    beats_per_minute_ = kDefaultBeatsPerMinute;
    dirty_ = true;
    loaded_ = true;
    place_ = 0;
    place_ticks_ = 0.0;
    scale_ = static_cast<double>(division_) / static_cast<double>(file.header ? kRecordDivision : file.division);
    if (file.header)
    {
        const UbiHeader& header = file.record;
        tempo_factor_ = static_cast<float>(static_cast<double>(header.tempo_percent) / static_cast<double>(kPercent));
        for (int channel = 0; channel < kChannels; channel++)
        {
            mutes_[static_cast<std::size_t>(channel)] = ((header.mutes >> channel) & 1) != 0;
        }

        volume_scales_ = header.volume_scales;
        pan_offsets_ = header.pan_offsets;
        effect_offsets_ = header.effect_offsets;
        RecordTempo();
    }
    else
    {
        file_division_ = file.division;
        LoaderTempo();
    }

    AddTempo(std::llround(origin_), std::nullopt);
}

// The resend (0x800B084C), at the top of the tick's loop after a load or a program change: each channel's CC7, CC10 and
// CC91 where they differ from what the library last sent. The scaled CC7 has no clamp (0x800B08B4).
void Library::Resend()
{
    for (int channel = 0; channel < kChannels; channel++)
    {
        const std::size_t index = static_cast<std::size_t>(channel);
        const uint8_t status = static_cast<uint8_t>(midi::status::kControl | channel);
        const auto volume = static_cast<uint8_t>((volumes_[index] * volume_scales_[index]) >> 7);
        const uint8_t pan = ClampToByte(pans_[index] + pan_offsets_[index]);
        const uint8_t effect = ClampToByte(effects_[index] + effect_offsets_[index]);
        if (volume != sent_volumes_[index])
        {
            sent_volumes_[index] = volume;
            Post(UbiCallKind::kSendMidi, 0, status, midi::cc::kVolume, volume, FrameStartTick());
        }

        if (pan != sent_pans_[index])
        {
            sent_pans_[index] = pan;
            Post(UbiCallKind::kSendMidi, 0, status, midi::cc::kPan, pan, FrameStartTick());
        }

        if (effect != sent_effects_[index])
        {
            sent_effects_[index] = effect;
            Post(UbiCallKind::kSendMidi, 0, status, midi::cc::kReverb, effect, FrameStartTick());
        }
    }

    LoaderTempo();
    dirty_ = false;
}

// The flush at a file's end (0x800B13B4): it recentres the bent channels, then turns off the held notes.
void Library::Flush()
{
    for (int channel = 0; channel < kChannels; channel++)
    {
        if (bent_[static_cast<std::size_t>(channel)])
        {
            Post(UbiCallKind::kSendMidi, 0, static_cast<uint8_t>(midi::status::kPitchBend | channel), 0,
                 kBendCentreHigh, FrameStartTick());
        }
    }

    bent_.reset();
    for (int channel = 0; channel < kChannels; channel++)
    {
        std::bitset<kHeldKeys>& held = held_[static_cast<std::size_t>(channel)];
        for (int key = 0; key < kHeldKeys; key++)
        {
            if (held[static_cast<std::size_t>(key)])
            {
                Post(UbiCallKind::kSendMidi, 0, static_cast<uint8_t>(midi::status::kNoteOn | channel),
                     static_cast<uint8_t>(key), 0, FrameStartTick());
            }
        }

        held.reset();
    }
}

// The second byte of a note, a key pressure or a bend (0x800B1944).
uint8_t Library::Velocity(int channel, uint8_t value) const
{
    int velocity = mutes_[static_cast<std::size_t>(channel)] ? 0 : value;
    if (channel == midi::kDrumChannel)
    {
        velocity = std::min((velocity * kPercussionScale) >> 7, 0x7F);
    }

    velocity = (velocity * settings_.velocity_scale) >> 7;

    return static_cast<uint8_t>(velocity < 0x80 ? velocity : 0x7F);
}

// The reader: it acts on the events up to the next one that it returns, and returns the sum of their deltas. A file's
// end, a program change of 0 and a track that runs out return the status of an end of track.
uint32_t Library::Read()
{
    const ListFile& file = files_[file_];
    const std::span<const MidiEvent> events = file.header ? file.record.events : file.events;
    uint32_t delta = 0;
    while (place_ < events.size())
    {
        const MidiEvent& event = events[place_++];
        delta += event.delta;
        if (event.status == midi::status::kMeta)
        {
            if (event.type == midi::meta::kEndOfTrack)
            {
                status_ = midi::meta::kEndOfTrack;
                return delta;
            }

            // A tempo (0x800B1658) counts from the event last read on. The fix starts it at its tick.
            if (event.type == midi::meta::kTempo && event.payload.size() >= 3)
            {
                const uint32_t microseconds = event.TempoMicroseconds();
                beats_per_minute_ = UbiBeatsPerMinute(microseconds, 1.0F);
                RecordTempo();
                log_.fixed = log_.fixed || (!early_ && delta != 0);
                AddTempo(FileTick(early_ ? 0 : delta), microseconds);
            }

            continue;
        }

        if (!event.IsChannel())
        {
            continue;
        }

        const int channel = event.status & midi::status::kChannelMask;
        const std::size_t index = static_cast<std::size_t>(channel);
        const uint8_t kind = event.status & midi::status::kKindMask;
        status_ = event.status;
        data1_ = event.data1;
        switch (kind)
        {
        case midi::status::kNoteOff:
        case midi::status::kNoteOn:
        case midi::status::kKeyPressure:
        case midi::status::kPitchBend:
            // A channel without a program drops all four (0x800B19F4 to 0x800B1A08).
            data2_ = Velocity(channel, event.data2);
            if (programs_[index] >= kNoProgram)
            {
                continue;
            }

            if (kind == midi::status::kNoteOn && data2_ != 0)
            {
                if (event.data1 < kHeldKeys)
                {
                    held_[index].set(event.data1);
                }
            }
            else if (kind == midi::status::kNoteOn || kind == midi::status::kNoteOff)
            {
                if (event.data1 < kHeldKeys)
                {
                    held_[index].reset(event.data1);
                }
            }
            else if (kind == midi::status::kPitchBend)
            {
                bent_.set(index);
            }

            return delta;

        case midi::status::kControl:
            // CC7, CC10 and CC91 go out at once, scaled and offset by the record's settings. The sustain pedal is
            // timed. The reader drops the other controllers.
            if (event.data1 == midi::cc::kVolume)
            {
                volumes_[index] = event.data2;
                const int scaled = (event.data2 * volume_scales_[index]) >> 7;
                sent_volumes_[index] = static_cast<uint8_t>((scaled & 0xFF) < 0x80 ? scaled : 0x7F);
                PostEarly(UbiCallKind::kVolume, static_cast<uint8_t>(channel), sent_volumes_[index], delta);
            }
            else if (event.data1 == midi::cc::kPan)
            {
                pans_[index] = event.data2;
                sent_pans_[index] = ClampToByte(event.data2 + pan_offsets_[index]);
                PostEarly(UbiCallKind::kPan, static_cast<uint8_t>(channel), sent_pans_[index], delta);
            }
            else if (event.data1 == midi::cc::kReverb)
            {
                effects_[index] = event.data2;
                sent_effects_[index] = ClampToByte(event.data2 + effect_offsets_[index]);
                PostEarly(UbiCallKind::kEffect, static_cast<uint8_t>(channel), sent_effects_[index], delta);
            }
            else if (event.data1 == midi::cc::kSustain)
            {
                data2_ = event.data2;
                return delta;
            }

            continue;

        case midi::status::kProgram:
            // 0x800B1D08. A program change of 0 ends the file. Channel 10 gets program 127 for every other.
            if (event.data1 == 0)
            {
                status_ = midi::meta::kEndOfTrack;
                return delta;
            }

            programs_[index] = event.data1;
            PostEarly(UbiCallKind::kProgram, static_cast<uint8_t>(channel),
                      channel == midi::kDrumChannel ? kPercussionProgram : event.data1, delta);
            sent_volumes_[index] = kTop;
            sent_pans_[index] = kCentre;
            sent_effects_[index] = 0;
            dirty_ = true;
            data2_ = 0;
            return delta;

        default:
            continue;
        }
    }

    status_ = midi::meta::kEndOfTrack;

    return delta;
}

// The song's event of a call. In mono, every pan is the centre.
MidiEvent CallEvent(const UbiCall& call, bool stereo)
{
    switch (call.kind)
    {
    case UbiCallKind::kSendMidi:
        {
            MidiEvent event = ChannelEvent(call.status, call.data1, call.data2);
            if (!stereo && (call.status & midi::status::kKindMask) == midi::status::kControl &&
                call.data1 == midi::cc::kPan)
            {
                event.data2 = kCentre;
            }

            return event;
        }

    case UbiCallKind::kProgram:
        return ChannelEvent(static_cast<uint8_t>(midi::status::kProgram | call.status), call.data1, 0);

    case UbiCallKind::kVolume:
        return ChannelEvent(static_cast<uint8_t>(midi::status::kControl | call.status), midi::cc::kVolume, call.data1);

    case UbiCallKind::kPan:
        return ChannelEvent(static_cast<uint8_t>(midi::status::kControl | call.status), midi::cc::kPan,
                            stereo ? call.data1 : kCentre);

    case UbiCallKind::kEffect:
        return ChannelEvent(static_cast<uint8_t>(midi::status::kControl | call.status), midi::cc::kReverb, call.data1);
    }

    return {};
}

auto SortKey(const Sent& sent)
{
    return std::tuple(sent.tick, sent.order, sent.rank);
}

// The tempo of the song just before `place` in the song's order.
const TempoSegment* TempoBefore(std::span<const TempoSegment> tempos, const Sent& place)
{
    const TempoSegment* before = nullptr;
    for (const TempoSegment& segment : tempos)
    {
        if (std::tuple(segment.tick, segment.order, Rank::kTempo) < SortKey(place))
        {
            before = &segment;
        }
    }

    return before;
}

// Whether the pass of the loop from `starts[pass]` plays the next pass call for call: the frames and the song's ticks
// from the pass's start, the calls and the tempos.
bool SamePasses(const LibraryLog& log, std::span<const LoadMark> starts, std::size_t pass)
{
    const LoadMark& a = starts[pass];
    const LoadMark& b = starts[pass + 1];
    const LoadMark& c = starts[pass + 2];
    if (b.calls - a.calls != c.calls - b.calls || b.frame - a.frame != c.frame - b.frame ||
        b.tick - a.tick != c.tick - b.tick)
    {
        return false;
    }

    for (std::size_t i = 0; i < b.calls - a.calls; i++)
    {
        UbiCall first = log.calls[a.calls + i];
        UbiCall second = log.calls[b.calls + i];
        first.frame -= a.frame;
        second.frame -= b.frame;
        if (first != second || log.ticks[a.calls + i] - a.tick != log.ticks[b.calls + i] - b.tick)
        {
            return false;
        }
    }

    // The tempos of each pass, from its start, by their ticks and places among the calls.
    const auto pass_tempos = [&](const LoadMark& start, const LoadMark& end)
    {
        std::vector<std::tuple<int64_t, std::size_t, int>> tempos;
        for (const TempoSegment& segment : log.tempos)
        {
            const auto key = std::tuple(segment.tick, segment.order, Rank::kTempo);
            if (std::tuple(start.tick, start.calls, Rank::kLoopStart) < key &&
                key < std::tuple(end.tick, end.calls, Rank::kLoopEnd))
            {
                tempos.emplace_back(segment.tick - start.tick, segment.order - start.calls, segment.beats_per_minute);
            }
        }

        return tempos;
    };

    return pass_tempos(a, b) == pass_tempos(b, c);
}

// The song of the calls, up to the loop's end or the end of the files. A call before the loop's start stays before it,
// and a call of the loop stays inside it.
UbiSong BuildSong(const LibraryLog& log, std::optional<std::pair<LoadMark, LoadMark>> loop, int division, bool stereo)
{
    MidiEvent marker;
    marker.status = midi::status::kMeta;
    marker.type = loop ? kCompressedLoopStart : midi::meta::kEndOfTrack;
    const Sent start = loop ? Sent{loop->first.tick, loop->first.calls, Rank::kLoopStart, marker} : Sent{};
    Sent end{log.end_tick, log.calls.size(), Rank::kLoopEnd, marker};
    if (loop)
    {
        end = {loop->second.tick, loop->second.calls, Rank::kLoopEnd, marker};
        end.event.type = kCompressedLoopEnd;
        end.event.payload = {0xFF, 0xFF};
    }

    std::vector<Sent> sent;
    if (loop)
    {
        sent.push_back(start);
    }

    for (std::size_t i = 0; i < end.order; i++)
    {
        int64_t tick = std::min(log.ticks[i], end.tick);
        if (loop)
        {
            tick = i < loop->first.calls ? std::min(tick, loop->first.tick) : std::max(tick, loop->first.tick);
        }

        sent.push_back({tick, i, Rank::kEvent, CallEvent(log.calls[i], stereo)});
    }

    // The tempos up to the loop's end. Where the tempo at the loop's end differs from the tempo at its start, the loop
    // starts with its tempo again.
    if (loop)
    {
        const TempoSegment* at_start = TempoBefore(log.tempos, start);
        const TempoSegment* at_end = TempoBefore(log.tempos, end);
        if (at_start != nullptr && at_end != nullptr && at_start->beats_per_minute != at_end->beats_per_minute)
        {
            sent.push_back({start.tick, start.order, Rank::kTempo, TempoEvent(at_start->event_microseconds)});
        }
    }

    for (const TempoSegment& segment : log.tempos)
    {
        const Sent tempo{segment.tick, segment.order, Rank::kTempo, TempoEvent(segment.event_microseconds)};
        if (SortKey(tempo) < SortKey(end))
        {
            sent.push_back(tempo);
        }
    }

    sent.push_back(end);
    std::ranges::stable_sort(sent, {}, SortKey);

    UbiSong song;
    song.division = division;
    song.fixed_early_controllers = log.fixed;
    int64_t last = 0;
    int32_t loop_start = -1;
    for (Sent& item : sent)
    {
        if (item.rank == Rank::kLoopStart)
        {
            loop_start = static_cast<int32_t>(song.events.size());
        }
        else if (item.rank == Rank::kLoopEnd && loop)
        {
            item.event.loop_start = loop_start;
        }

        item.event.delta = static_cast<uint32_t>(item.tick - last);
        last = item.tick;
        song.events.push_back(std::move(item.event));
    }

    return song;
}

// The files of a list, and the song's division: the lowest common multiple of the MIDI files' divisions.
struct ListFiles
{
    std::vector<ListFile> files;
    int division = 0;
};

ListFiles ReadListFiles(std::span<const std::span<const uint8_t>> files)
{
    ListFiles list;
    for (const std::span<const uint8_t> bytes : files)
    {
        list.files.push_back(ReadListFile(bytes));
        const ListFile& file = list.files.back();
        if (!file.header)
        {
            list.division = list.division == 0 ? file.division : std::lcm(list.division, file.division);
        }
    }

    // A list of records alone has no events to time. Any division serves.
    if (list.division == 0)
    {
        list.division = kRecordsOnlyDivision;
    }

    if (list.division > 0x7FFF)
    {
        throw xsflib::FormatError("the MIDI files of the list have no common division");
    }

    return list;
}

// The state of a list's walk at an item: the item, the start of the stretch that repeats, and the count of repeats
// that are left.
struct WalkState
{
    friend bool operator==(const WalkState&, const WalkState&) = default;

    std::size_t item = 0;
    std::optional<std::size_t> repeat_start;
    int32_t count = -1;
};

// The item after `state.item` (0x800A3710), and the walk's new state.
WalkState NextItem(std::span<const UbiListItem> items, std::size_t loop_to, WalkState state)
{
    const UbiListItem& current = items[state.item];

    // A stretch that ends at this item and has repeats left plays again from its start, or from the list's first item
    // (0x800A3730 to 0x800A3798). A stretch without repeats left closes. The walk's first count is -1, which the game
    // counts down 2^32 times: the model keeps it.
    std::size_t next = state.item + 1;
    if (current.repeat_end && state.count != 0)
    {
        state.count = state.count > 0 ? state.count - 1 : state.count;
        next = state.repeat_start.value_or(0);
    }
    else if (state.count == 0)
    {
        state.repeat_start.reset();
    }

    // The item that the list goes back to after its last, with the start of a stretch that holds it (0x800A379C to
    // 0x800A3818).
    if (next >= items.size())
    {
        next = loop_to;
        for (std::size_t i = loop_to;;)
        {
            if (items[i].repeat_start)
            {
                state.repeat_start = i;
                state.count = items[i].repeats;
                break;
            }

            if (i == 0 || items[i - 1].repeat_end)
            {
                break;
            }

            i--;
        }
    }

    // An item that starts a stretch, where none is open (0x800A3828).
    state.item = next;
    if (items[next].repeat_start && !state.repeat_start)
    {
        state.repeat_start = next;
        state.count = items[next].repeats;
    }

    return state;
}

} // namespace

bool IsUbiHeader(std::span<const uint8_t> file)
{
    return file.size() >= kHeaderTag.size() && std::ranges::equal(file.first(kHeaderTag.size()), kHeaderTag);
}

UbiHeader ParseUbiHeader(std::span<const uint8_t> file)
{
    if (!IsUbiHeader(file) || file.size() < kHeaderSize)
    {
        throw xsflib::FormatError("Ubi's record of channel settings is cut short");
    }

    UbiHeader header;
    header.tempo_percent = xsflib::LoadBe16(file.data() + kHeaderTempo);
    header.effect = file[kHeaderEffect];
    header.mutes = xsflib::LoadBe16(file.data() + kHeaderMutes);

    // A byte for each channel whose bit is set, channel by channel, for each of the three masks in turn (0x800B0E74).
    std::size_t place = kHeaderSize;
    header.volume_scales = ReadChannelBytes(file, kHeaderVolumes, place, kTop);
    const std::array<uint8_t, kChannels> pans = ReadChannelBytes(file, kHeaderPans, place, 0);
    const std::array<uint8_t, kChannels> effects = ReadChannelBytes(file, kHeaderEffects, place, 0);
    for (std::size_t channel = 0; channel < kChannels; channel++)
    {
        header.pan_offsets[channel] = static_cast<int8_t>(pans[channel]);
        header.effect_offsets[channel] = static_cast<int8_t>(effects[channel]);
    }

    header.events = DecodeStandardEvents(file.subspan(place));

    return header;
}

int UbiBeatsPerMinute(uint32_t microseconds_per_beat, float tempo_factor)
{
    const float beats = kMicrosecondsPerMinute / static_cast<float>(std::max<uint32_t>(microseconds_per_beat, 1));
    const uint32_t whole = static_cast<uint32_t>(beats);

    return static_cast<int>(static_cast<float>(static_cast<double>(whole)) * tempo_factor);
}

float UbiMicrosecondsPerTick(int beats_per_minute, int division)
{
    const float tick = static_cast<float>(kHalfSecond / static_cast<double>(static_cast<float>(division)));
    const float scale = kNominalBeatsPerMinute / static_cast<float>(static_cast<double>(beats_per_minute));

    return tick * scale;
}

double UbiFrameMicroseconds(uint32_t output_rate)
{
    return static_cast<double>(output_rate) / machine::kNtscFieldRate * kMicrosecondsPerSecond / kUbiTickRate;
}

UbiLevel UbiMusicLevel(int volume)
{
    const int level = volume * kLibraryVolume * 2;
    if (level >= kLevelSplit)
    {
        return {kTopPlayerVolume, static_cast<int>(static_cast<double>(level) * kVelocityPerLevel) & 0xFF};
    }

    return {static_cast<int16_t>(static_cast<int>(static_cast<double>(level) * kVolumePerLevel)), kFullVelocityScale};
}

UbiListOrder WalkUbiList(std::span<const UbiListItem> items, std::size_t loop_to)
{
    UbiListOrder order;
    if (items.empty())
    {
        return order;
    }

    if (loop_to >= items.size())
    {
        throw xsflib::FormatError("a list of Ubi's library goes back to an item that it doesn't hold");
    }

    // The start (0x800A38CC), then each next item until the walk's state comes round again.
    WalkState state;
    if (items[0].repeat_start)
    {
        state.repeat_start = 0;
        state.count = items[0].repeats;
    }

    std::vector<WalkState> states;
    while (states.size() < kMostListSteps)
    {
        const auto seen = std::ranges::find(states, state);
        if (seen != states.end())
        {
            const std::size_t loop_start = static_cast<std::size_t>(seen - states.begin());
            for (std::size_t i = 0; i < states.size(); i++)
            {
                (i < loop_start ? order.intro : order.loop).push_back(states[i].item);
            }

            break;
        }

        states.push_back(state);
        state = NextItem(items, loop_to, state);
    }

    if (order.loop.empty())
    {
        for (const WalkState& walked : states)
        {
            order.intro.push_back(walked.item);
        }

        return order;
    }

    // The loop starts as early as the items allow.
    while (!order.intro.empty() && order.intro.back() == order.loop.back())
    {
        order.intro.pop_back();
        std::ranges::rotate(order.loop, std::prev(order.loop.end()));
    }

    return order;
}

UbiSong PlayUbiFiles(std::span<const std::span<const uint8_t>> files, std::size_t loop_start,
                     const UbiPlaySettings& settings)
{
    if (!(settings.frame_microseconds > 0.0))
    {
        throw xsflib::FormatError("an audio frame of Ubi's library has no length");
    }

    // The intro's files, then the loop's files for each pass.
    const ListFiles read = ReadListFiles(files);
    const std::size_t intro = std::min(loop_start, read.files.size());
    const std::size_t loop_size = read.files.size() - intro;
    Library library(read.files, intro, intro + loop_size * kLoopPasses, settings, read.division);
    const auto frame = static_cast<float>(settings.frame_microseconds);
    for (std::size_t frames = 0; library.Tick(frame); frames++)
    {
        if (frames >= kMostFrames)
        {
            throw xsflib::FormatError("a list of Ubi's library doesn't end");
        }
    }

    // The passes start at the loads of the loop's first file. The song loops through the first pass that the next
    // pass plays call for call, and the passes before it go into the intro. Where no two passes agree, the frames
    // fall differently in each pass, and the song loops through the second: the first can differ by the intro's state.
    const LibraryLog& log = library.Log();
    std::vector<LoadMark> starts;
    for (const LoadMark& mark : log.marks)
    {
        if (loop_size > 0 && mark.file >= intro && (mark.file - intro) % loop_size == 0)
        {
            starts.push_back(mark);
        }
    }

    if (starts.size() < 2)
    {
        return BuildSong(log, std::nullopt, read.division, settings.stereo);
    }

    std::size_t pass = 0;
    while (pass + 2 < starts.size() && !SamePasses(log, starts, pass))
    {
        pass++;
    }

    if (pass + 2 >= starts.size())
    {
        pass = std::min<std::size_t>(1, starts.size() - 2);
    }

    return BuildSong(log, std::pair(starts[pass], starts[pass + 1]), read.division, settings.stereo);
}

UbiCallLog UbiCalls(std::span<const std::span<const uint8_t>> files, std::size_t loop_start,
                    std::span<const uint32_t> frame_samples, const UbiPlaySettings& settings)
{
    const ListFiles read = ReadListFiles(files);
    Library library(read.files, loop_start, std::numeric_limits<std::size_t>::max(), settings, read.division);
    const double rate = kMicrosecondsPerSecond / kUbiTickRate;
    UbiCallLog log;
    for (const uint32_t samples : frame_samples)
    {
        log.frames++;
        if (!library.Tick(static_cast<float>(static_cast<double>(samples) * rate)))
        {
            break;
        }
    }

    log.calls = library.Log().calls;
    log.ticks = library.Log().ticks;

    return log;
}

} // namespace ultralib::n64
