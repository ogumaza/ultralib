// SPDX-License-Identifier: MIT

// Tests of the model of Ubi Soft's SND library (ultralib/n64/ubi_midi.h). Each test builds its files by hand, and the
// expected values were worked out by hand from the rules that the header and the model give, with frames of 16,000
// microseconds and 1041.67 microseconds a tick (120 beats a minute at 480 ticks a beat): 15.36 ticks a frame. A record
// counts 120 ticks a beat, four of the song's.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <span>
#include <vector>

#include "seqlib/midi/encoder.h"
#include "xsflib/testing/check.h"
#include "xsflib/testing/near.h"

#include "n64_bytes.h"
#include "ultralib/n64/ubi_midi.h"

namespace
{

namespace n64 = ultralib::n64;
namespace midi = seqlib::midi;

using ultralib::testing::Append;
using ultralib::testing::Bytes;
using ultralib::testing::kSongDivision;
using ultralib::testing::MakeSong;

constexpr double kFrame = 16000.0;

// An event of a track, `delta` ticks after the one before it.
void Put(Bytes& track, uint32_t delta, std::initializer_list<uint8_t> event)
{
    seqlib::midi::AppendVlq(track, delta);
    Append(track, event);
}

// A record that scales the CC7 of channel 0 by `volume_scale` and changes nothing else. Its events end it at once.
Bytes MakePlainRecord(uint8_t volume_scale)
{
    Bytes record = {'M', 'T', 'H', 'X', 'V', 'E', 'R', '1', 0x00, 0x64, 0x00};
    Append(record, {0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00});
    Append(record, {volume_scale});
    Append(record, {0x00, 0xC0, 0x00});

    return record;
}

// A record that mutes the channel of status nibble 1, scales the CC7 of channel 0 by 64, moves the pans of channel 1
// by -10 and the effect sends of channel 2 by 5. Its events end it at once.
Bytes MakeHeader()
{
    Bytes record = {'M', 'T', 'H', 'X', 'V', 'E', 'R', '1', 0x00, 0x64, 0x02};
    Append(record, {0x00, 0x02, 0x00, 0x01, 0x00, 0x02, 0x00, 0x04});
    Append(record, {0x40, 0xF6, 0x05});
    Append(record, {0x00, 0xC0, 0x00, 0x00, 0x00, 0x2F, 0x00});

    return record;
}

// An event of the player's track at its tick.
struct Placed
{
    int64_t tick = 0;
    n64::MidiEvent event;
};

std::vector<Placed> Place(const n64::UbiSong& song)
{
    std::vector<Placed> placed;
    int64_t tick = 0;
    for (const n64::MidiEvent& event : song.events)
    {
        tick += event.delta;
        placed.push_back({tick, event});
    }

    return placed;
}

// The tick of the first channel event with `status` and `data1`, or -1.
int64_t TickOf(const std::vector<Placed>& placed, uint8_t status, uint8_t data1, uint8_t data2)
{
    for (const Placed& item : placed)
    {
        if (item.event.status == status && item.event.data1 == data1 && item.event.data2 == data2)
        {
            return item.tick;
        }
    }

    return -1;
}

n64::UbiPlaySettings Settings(bool fix)
{
    n64::UbiPlaySettings settings;
    settings.frame_microseconds = kFrame;
    settings.bugs = xsflib::KnownBugs(fix ? xsflib::KnownBugSetting::kFix : xsflib::KnownBugSetting::kPlay, false);

    return settings;
}

n64::UbiSong Play(std::initializer_list<std::span<const uint8_t>> files, std::size_t loop_start, bool fix = false)
{
    const std::vector<std::span<const uint8_t>> list(files);

    return n64::PlayUbiFiles(list, loop_start, Settings(fix));
}

// The calls of `files`, played once, for frames of `frame_samples`.
n64::UbiCallLog Calls(std::initializer_list<std::span<const uint8_t>> files, std::span<const uint32_t> frame_samples)
{
    const std::vector<std::span<const uint8_t>> list(files);

    return n64::UbiCalls(list, list.size(), frame_samples, Settings(false));
}

void TestHeader()
{
    const Bytes record = MakeHeader();
    const Bytes song = MakeSong({0x00, 0xFF, 0x2F, 0x00});

    const n64::UbiHeader header = n64::ParseUbiHeader(record);

    XSFLIB_CHECK(n64::IsUbiHeader(record) && !n64::IsUbiHeader(song));
    XSFLIB_CHECK(header.tempo_percent == 100 && header.effect == 2 && header.mutes == 0x0002);
    XSFLIB_CHECK(header.volume_scales[0] == 0x40 && header.volume_scales[1] == 0x7F);
    XSFLIB_CHECK(header.pan_offsets[1] == -10 && header.pan_offsets[0] == 0);
    XSFLIB_CHECK(header.effect_offsets[2] == 5 && header.effect_offsets[1] == 0);
    XSFLIB_REQUIRE(!header.events.empty());
    XSFLIB_CHECK(header.events[0].status == 0xC0 && header.events[0].data1 == 0);
}

void TestTempoAndLevel()
{
    XSFLIB_CHECK(n64::UbiBeatsPerMinute(500000, 1.0F) == 120);
    XSFLIB_CHECK(n64::UbiBeatsPerMinute(461538, 1.0F) == 130);
    XSFLIB_CHECK(n64::UbiBeatsPerMinute(461539, 1.0F) == 129);
    XSFLIB_CHECK(n64::UbiBeatsPerMinute(500000, 1.5F) == 180);
    XSFLIB_CHECK(n64::UbiMicrosecondsPerTick(120, 480) == static_cast<float>(500000.0 / 480.0));

    // An audio frame lasts a video field of an NTSC mode that doesn't interlace: 526 half-lines of 1547 video clocks.
    // At twice the tick rate, the same frame counts twice as many of the tick's microseconds.
    const double field = 526.0 * 1547.0 / 48681812.0 * 1e6;
    XSFLIB_CHECK(xsflib::testing::Near(n64::UbiFrameMicroseconds(22050), field, 0.1));
    XSFLIB_CHECK(xsflib::testing::Near(n64::UbiFrameMicroseconds(44100), 2.0 * field, 0.2));

    // The title's volume of 79 times the list's 127, out of 128, is 78: a level of 19,812.
    XSFLIB_CHECK(n64::UbiMusicLevel(78).player_volume == 25161 && n64::UbiMusicLevel(78).velocity_scale == 0x80);
    XSFLIB_CHECK(n64::UbiMusicLevel(101).player_volume == 32580 && n64::UbiMusicLevel(101).velocity_scale == 0x80);
    XSFLIB_CHECK(n64::UbiMusicLevel(102).player_volume == 0x7FFF && n64::UbiMusicLevel(102).velocity_scale == 129);
    XSFLIB_CHECK(n64::UbiMusicLevel(127).player_volume == 0x7FFF && n64::UbiMusicLevel(127).velocity_scale == 161);
}

void TestListWalk()
{
    // The title: a record, a file that plays twice, and a file once.
    const std::vector<n64::UbiListItem> title = {
        {.file = 5}, {.file = 0x0D, .repeat_start = true, .repeat_end = true, .repeats = 1}, {.file = 0x0E}};
    // A stretch with two repeats, then one with one.
    const std::vector<n64::UbiListItem> stretches = {
        {.file = 0x0B},
        {.file = 0x2D, .repeat_start = true, .repeat_end = true, .repeats = 2},
        {.file = 0x2E, .repeat_start = true, .repeat_end = true, .repeats = 1}};
    const std::vector<n64::UbiListItem> plain = {{.file = 1}, {.file = 2}, {.file = 3}};
    // An end without a start goes back to the first item until its count runs out: 2^32 times.
    const std::vector<n64::UbiListItem> open_end = {{.file = 1}, {.file = 2, .repeat_end = true, .repeats = 1}};

    const n64::UbiListOrder title_order = n64::WalkUbiList(title, 0);
    const n64::UbiListOrder stretch_order = n64::WalkUbiList(stretches, 0);
    const n64::UbiListOrder plain_order = n64::WalkUbiList(plain, 1);
    const n64::UbiListOrder open_order = n64::WalkUbiList(open_end, 0);

    XSFLIB_CHECK(title_order.intro.empty() && title_order.loop == std::vector<std::size_t>({0, 1, 1, 2}));
    XSFLIB_CHECK(stretch_order.intro.empty() && stretch_order.loop == std::vector<std::size_t>({0, 1, 1, 1, 2, 2}));
    XSFLIB_CHECK(plain_order.intro == std::vector<std::size_t>({0}));
    XSFLIB_CHECK(plain_order.loop == std::vector<std::size_t>({1, 2}));
    XSFLIB_CHECK(open_order.intro.empty() && open_order.loop == std::vector<std::size_t>({0, 1}));
}

// A file: a program, CC7 and a note at tick 0; the note's end at 480, CC7 at 960, a note from 1440 to 1680, and the end
// at 1910. A note and a bend on channel 2, which has no program, play nothing.
Bytes MakeEarlyControllerSong()
{
    Bytes track;
    Put(track, 0, {0xFF, 0x51, 0x03, 0x07, 0xA1, 0x20});
    Put(track, 0, {0xC0, 0x05});
    Put(track, 0, {0xB0, 0x07, 100});
    Put(track, 0, {0x90, 60, 100});
    Put(track, 0, {0x92, 62, 100});
    Put(track, 0, {0xE2, 0x00, 0x50});
    Put(track, 480, {0x90, 60, 0});
    Put(track, 480, {0xB0, 0x07, 50});
    Put(track, 480, {0x90, 64, 100});
    Put(track, 240, {0x80, 64, 0});
    Put(track, 230, {0xC0, 0x00});

    return MakeSong(track);
}

void TestEarlyControllers()
{
    const Bytes song = MakeEarlyControllerSong();

    const n64::UbiSong played = Play({song}, 1);
    const n64::UbiSong fixed = Play({song}, 1, true);

    // The program change makes the resend send CC7 at its value of a file's start, 127 scaled by 127: 126. The reader
    // sends CC7 at the start of the frame of the note's end at 480: frame 31, from 476.16 ticks, which rounds down to
    // tick 476. The fix sends it at 960.
    const std::vector<Placed> placed = Place(played);
    const std::vector<Placed> fixed_placed = Place(fixed);
    XSFLIB_CHECK(played.division == kSongDivision);
    XSFLIB_CHECK(TickOf(placed, 0xC0, 5, 0) == 0 && TickOf(placed, 0xB0, 7, 126) == 0);
    XSFLIB_CHECK(TickOf(placed, 0xB0, 7, 99) == 0 && TickOf(placed, 0x90, 60, 100) == 0);
    XSFLIB_CHECK(TickOf(placed, 0x90, 60, 0) == 480);
    XSFLIB_CHECK(TickOf(placed, 0xB0, 7, 49) == 476);
    XSFLIB_CHECK(TickOf(fixed_placed, 0xB0, 7, 49) == 960);
    XSFLIB_CHECK(TickOf(placed, 0x90, 64, 100) == 1440 && TickOf(placed, 0x80, 64, 0) == 1680);
    XSFLIB_CHECK(TickOf(placed, 0x92, 62, 100) == -1 && TickOf(placed, 0xE2, 0x00, 0x50) == -1);
    XSFLIB_CHECK(!played.fixed_early_controllers && fixed.fixed_early_controllers);

    // The song starts with its tempo. The end at 1910 lies past the frame of the last note, so the next file would
    // start at the end's tick.
    XSFLIB_REQUIRE(placed.size() >= 2);
    XSFLIB_CHECK(placed.front().event.IsMeta(midi::meta::kTempo) && placed.front().tick == 0);
    XSFLIB_CHECK(placed.back().event.IsMeta(midi::meta::kEndOfTrack) && placed.back().tick == 1910);
}

// A record, then a file whose note on the muted channel plays with a velocity of 0 and whose held note the end turns
// off.
void TestHeaderAndFlush()
{
    const Bytes record = MakeHeader();
    Bytes track;
    Put(track, 0, {0xC0, 0x05});
    Put(track, 0, {0xC1, 0x06});
    Put(track, 0, {0x90, 60, 100});
    Put(track, 0, {0x91, 62, 100});
    Put(track, 0, {0xB0, 0x07, 100});
    Put(track, 10, {0xC0, 0x00});
    const Bytes song = MakeSong(track);

    const std::vector<Placed> placed = Place(Play({record, song}, 2));

    // The record's resend sends the scaled CC7 of channel 0, the pan of channel 1 and the effect send of channel 2. The
    // record ends at once and waits for the next frame: 3.84 of its ticks, 15.36 of the song's. The file starts there,
    // at tick 15, and the record's scale of 64 halves its CC7. Its end at 25 lies inside frame 1, so the flush waits
    // for frame 2, from 30.36 ticks, and turns off the held note. The next file would start at the frame's start,
    // rounded: tick 30.
    XSFLIB_CHECK(TickOf(placed, 0xB0, 7, 63) == 0 && TickOf(placed, 0xB1, 0x0A, 53) == 0);
    XSFLIB_CHECK(TickOf(placed, 0xB2, 0x5B, 5) == 0);
    XSFLIB_CHECK(TickOf(placed, 0x90, 60, 100) == 15);
    XSFLIB_CHECK(TickOf(placed, 0x91, 62, 0) == 15);
    XSFLIB_CHECK(TickOf(placed, 0xB0, 7, 50) == 15);
    XSFLIB_CHECK(TickOf(placed, 0x90, 60, 0) == 30);
    XSFLIB_REQUIRE(!placed.empty());
    XSFLIB_CHECK(placed.back().event.IsMeta(midi::meta::kEndOfTrack) && placed.back().tick == 30);
}

// A file whose note ends at 30 ticks, and the end of the file at once.
Bytes MakeShortSong()
{
    Bytes track;
    Put(track, 0, {0xC0, 0x05});
    Put(track, 0, {0x90, 60, 100});
    Put(track, 30, {0x80, 60, 0});
    Put(track, 0, {0xFF, 0x2F, 0x00});

    return MakeSong(track);
}

// The game's frames last 320 or 480 samples: 14,512.47 or 21,768.71 microseconds. The note's end at 31,250 microseconds
// lies in frame 1 either way, 16.07 ticks into it after a short frame and 9.10 after a long one.
void TestUnequalFrames()
{
    const Bytes song = MakeShortSong();
    const std::vector<uint32_t> short_first = {320, 480, 320, 480};
    const std::vector<uint32_t> long_first = {480, 320, 480, 320};

    const n64::UbiCallLog a = Calls({song}, short_first);
    const n64::UbiCallLog b = Calls({song}, long_first);

    // The program, the resend of CC7, the note, its end and the flush of nothing: four calls. The end waits for frame
    // 2, where the files run out.
    XSFLIB_REQUIRE(a.calls.size() == 4 && b.calls.size() == 4);
    XSFLIB_CHECK(a.calls[0].kind == n64::UbiCallKind::kProgram && a.calls[0].status == 0 && a.calls[0].data1 == 5);
    XSFLIB_CHECK(a.calls[1].status == 0xB0 && a.calls[1].data1 == 7 && a.calls[1].data2 == 126);
    XSFLIB_CHECK(a.calls[2].frame == 0 && a.calls[2].offset == 0 && a.calls[2].tick_microseconds == 1041);
    XSFLIB_CHECK(a.calls[3].frame == 1 && a.calls[3].offset == 16 && a.calls[3].status == 0x80);
    XSFLIB_CHECK(b.calls[3].frame == 1 && b.calls[3].offset == 9 && b.calls[3].status == 0x80);
    XSFLIB_CHECK(a.ticks[3] == 30 && b.ticks[3] == 30);
    XSFLIB_CHECK(a.frames == 3 && b.frames == 3);
}

// A record that scales CC7 by 255: the resend sends 127 times 255, out of 128, without a clamp.
void TestResendWithoutClamp()
{
    const Bytes record = MakePlainRecord(0xFF);
    const std::vector<uint32_t> frames = {320};

    const n64::UbiCallLog log = Calls({record}, frames);

    XSFLIB_REQUIRE(!log.calls.empty());
    XSFLIB_CHECK(log.calls[0].frame == 0 && log.calls[0].kind == n64::UbiCallKind::kSendMidi);
    XSFLIB_CHECK(log.calls[0].status == 0xB0 && log.calls[0].data1 == 7 && log.calls[0].data2 == 253);
}

// A note whose end at tick 16 goes out with no offset at the start of frame 1, which lies at 15.36 ticks. The reader
// then sends CC7 at the start of the frame. The player plays the note's end first, and so does the song: at tick 16.
void TestOrderAtOneInstant()
{
    Bytes track;
    Put(track, 0, {0xC0, 0x05});
    Put(track, 0, {0x90, 60, 100});
    Put(track, 16, {0x80, 60, 0});
    Put(track, 0, {0xB0, 0x07, 100});
    Put(track, 0, {0xFF, 0x2F, 0x00});
    const Bytes song = MakeSong(track);

    const std::vector<Placed> placed = Place(Play({song}, 1));

    const auto end = std::ranges::find_if(placed, [](const Placed& item) { return item.event.status == 0x80; });
    XSFLIB_REQUIRE(end != placed.end() && std::next(end) != placed.end());
    XSFLIB_CHECK(end->tick == 16);
    XSFLIB_CHECK(std::next(end)->event.status == 0xB0 && std::next(end)->event.data2 == 99);
    XSFLIB_CHECK(std::next(end)->tick == 16);
}

// The channel events of the song from `first` up to the next meta event, with their ticks.
std::vector<Placed> ChannelRun(const std::vector<Placed>& placed, std::size_t first)
{
    std::vector<Placed> run;
    for (std::size_t i = first; i < placed.size() && placed[i].event.IsChannel(); i++)
    {
        run.push_back(placed[i]);
    }

    return run;
}

// A loop of a record and a file that sets CC7 to 50. At the second load of the record, the resend sends CC7 at 126
// again, and the song keeps that send at the end of each pass.
//
// Pass 0: the record waits for frame 1, at 15.36 ticks. The file starts at tick 15: its program, the resend after it,
// CC7 at 49 and a note, then the note's end at 115, in frame 7. The end waits for frame 8, at 122.52 ticks, where the
// record loads again and the resend sends CC7 at 126, at tick 122. The next pass starts there. In it, the record starts
// at 123 and waits for frame 9, at 138.36, and the file starts at 138. Its end waits for frame 16, at 245.52 ticks.
// Passes 0 and 1 differ in their ticks: 15 and 16 from their starts to the file's. Passes 1 and 2 are the same, so the
// loop runs from 122 to 245.
void TestLoopResend()
{
    const Bytes record = MakePlainRecord(0x7F);
    Bytes track;
    Put(track, 0, {0xC0, 0x05});
    Put(track, 0, {0xB0, 0x07, 50});
    Put(track, 0, {0x90, 60, 100});
    Put(track, 100, {0x80, 60, 0});
    Put(track, 0, {0xFF, 0x2F, 0x00});
    const Bytes song = MakeSong(track);

    const std::vector<Placed> placed = Place(Play({record, song}, 0));

    const auto start =
        std::ranges::find_if(placed, [](const Placed& item) { return item.event.IsMeta(n64::kCompressedLoopStart); });
    XSFLIB_REQUIRE(start != placed.end() && placed.back().event.IsMeta(n64::kCompressedLoopEnd));
    const auto start_index = static_cast<std::size_t>(start - placed.begin());
    const std::vector<Placed> intro = ChannelRun(placed, 1);
    const std::vector<Placed> loop = ChannelRun(placed, start_index + 1);
    XSFLIB_CHECK(start->tick == 122 && placed.back().tick == 245);
    XSFLIB_CHECK(placed.back().event.loop_start == static_cast<int32_t>(start_index));
    XSFLIB_REQUIRE(intro.size() == 6 && loop.size() == 6);
    XSFLIB_CHECK(intro[0].event.status == 0xC0 && intro[0].tick == 15);
    XSFLIB_CHECK(intro[1].event.data1 == 7 && intro[1].event.data2 == 126 && intro[1].tick == 15);
    XSFLIB_CHECK(intro[2].event.data1 == 7 && intro[2].event.data2 == 49 && intro[2].tick == 15);
    XSFLIB_CHECK(intro[3].event.status == 0x90 && intro[3].tick == 15);
    XSFLIB_CHECK(intro[4].event.status == 0x80 && intro[4].tick == 115);
    XSFLIB_CHECK(intro[5].event.data1 == 7 && intro[5].event.data2 == 126 && intro[5].tick == 122);
    XSFLIB_CHECK(loop[0].event.status == 0xC0 && loop[0].tick == 138);
    XSFLIB_CHECK(loop[3].event.status == 0x90 && loop[3].tick == 138);
    XSFLIB_CHECK(loop[4].event.status == 0x80 && loop[4].tick == 238);
    XSFLIB_CHECK(loop[5].event.data1 == 7 && loop[5].event.data2 == 126 && loop[5].tick == 245);
}

} // namespace

int main()
{
    return xsflib::testing::RunTest("n64_ubi",
                                    []
                                    {
                                        TestHeader();
                                        TestTempoAndLevel();
                                        TestListWalk();
                                        TestEarlyControllers();
                                        TestHeaderAndFlush();
                                        TestUnequalFrames();
                                        TestResendWithoutClamp();
                                        TestOrderAtOneInstant();
                                        TestLoopResend();
                                    });
}
