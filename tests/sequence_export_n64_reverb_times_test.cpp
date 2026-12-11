// SPDX-License-Identifier: MIT

// Tests of the reverb times of libultra's effects, of the EAD engines' reverbs and of Paper Mario's engine
// (ultralib/sequence_export/n64/reverb_times.h). The standard form's echo preset is one delay of 179 units of 40
// samples with a feedback of 12000/32768 and nothing else. Each repeat is 20 log10(32768/12000) dB quieter than the
// last. The repeats therefore fall 60 dB in 60/8.7255 repeats of 7160 samples.
//
// The EAD engines' reverbs are one ring for each side, with the ring's length as the delay and the gain as the feedback
// out of 32768. Their times follow in the same way.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <vector>

#include "seqlib/midi/reverb.h"
#include "xsflib/testing/check.h"

#include "ultralib/n64/al_synth.h"
#include "ultralib/n64/ead_early.h"
#include "ultralib/n64/ead_middle.h"
#include "ultralib/sequence_export/n64/reverb_times.h"

namespace
{

namespace n64 = ultralib::n64;
namespace sx = ultralib::sequence_export::n64;
namespace steps = ntdlib::sequence_export::steps;

void TestEchoFallsByItsFeedback()
{
    n64::AlSynthConfig config;
    config.output_rate = 32006;
    config.effect = n64::AlEffect::kEcho;
    const double repeats = 60.0 / (20.0 * std::log10(32768.0 / 12000.0));
    const double expected = repeats * 179 * 40 / config.output_rate;

    const std::optional<double> time = sx::AlEffectTime(config);

    XSFLIB_CHECK(time.has_value());
    XSFLIB_CHECK(std::abs(seqlib::midi::ReverbTimeValue(*time) - seqlib::midi::ReverbTimeValue(expected)) <= 1);
    XSFLIB_CHECK(sx::AlEffectKind(config) == steps::ReverbKind::kEcho);
}

void TestNoEffectHasNoTime()
{
    const n64::AlSynthConfig config;

    const std::optional<double> time = sx::AlEffectTime(config);

    XSFLIB_CHECK(!time.has_value());
}

// The rooms have several sections, and the chorus and the flange one modulated delay each.
void TestKindsFollowTheParameters()
{
    n64::AlSynthConfig config;
    config.effect = n64::AlEffect::kBigRoom;
    XSFLIB_CHECK(sx::AlEffectKind(config) == steps::ReverbKind::kReverb);
    config.effect = n64::AlEffect::kFlange;
    XSFLIB_CHECK(sx::AlEffectKind(config) == steps::ReverbKind::kChorus);
    config.effect = n64::AlEffect::kChorus;
    XSFLIB_CHECK(sx::AlEffectKind(config) == steps::ReverbKind::kChorus);
}

// The repeats of a delay of `samples` with a feedback of `gain` out of 32768 fall 60 dB in this time.
double CombTime(double samples, double gain, double rate)
{
    return 60.0 / (20.0 * std::log10(32768.0 / gain)) * samples / rate;
}

bool SameValue(std::optional<double> time, double expected)
{
    return time && std::abs(seqlib::midi::ReverbTimeValue(*time) - seqlib::midi::ReverbTimeValue(expected)) <= 1;
}

// One section whose output is 150 samples behind its input, less than a chunk, responds to the edges of the chunks,
// and the frames move the edges. The time of each frame length is that of the response in those frames, whichever
// length comes first. The two times differ, so a cache that left out the frame length would fail.
void TestTimesFollowTheFrames()
{
    constexpr std::array<int32_t, 10> kShortDelay = {1, 800, 0, 150, 30000, 0, 32767, 0, 0, 0};
    constexpr int kOtherFrame = 1072;
    n64::AlSynthConfig config;
    config.output_rate = 22047;
    config.effect = n64::AlEffect::kCustom;
    config.custom_effect.assign(kShortDelay.begin(), kShortDelay.end());
    const auto respond_in = [&config](int frame_samples)
    {
        return [&config, frame_samples](double seconds)
        {
            return sx::AlEffectResponse(config, seconds, {.sample = 0x5000}, frame_samples);
        };
    };

    const std::optional<double> in_default = sx::AlEffectTime(config);
    const std::optional<double> in_other = sx::AlEffectTime(config, kOtherFrame);

    XSFLIB_CHECK(respond_in(sx::kEffectFrameSamples)(1.0) != respond_in(kOtherFrame)(1.0));
    XSFLIB_CHECK(in_default && in_other && *in_default != *in_other);
    XSFLIB_CHECK(in_default == steps::MeasureEffect(respond_in(sx::kEffectFrameSamples), config.output_rate));
    XSFLIB_CHECK(in_other == steps::MeasureEffect(respond_in(kOtherFrame), config.output_rate));
}

// Super Mario 64's audio set-up 0: a ring of 3072 samples and a gain of 0x2FFF.
void TestEarlyReverbFallsByItsGain()
{
    n64::EadEarlyConfig config;
    config.reverb_window = 0xC00;
    config.reverb_gain = 0x2FFF;

    const std::optional<double> time = sx::EadEarlyEffectTime(config);

    XSFLIB_CHECK(SameValue(time, CombTime(0xC00, 0x2FFF, config.ai_frequency)));
}

void TestEarlyWithoutAReverbHasNoTime()
{
    n64::EadEarlyConfig config;
    config.reverb_window = 0;

    const std::optional<double> time = sx::EadEarlyEffectTime(config);

    XSFLIB_CHECK(!time.has_value());
}

// Mario Kart 64's engine with its first reverb: 40 units of 64 samples and a gain of 0x4FFF.
n64::EadMiddleConfig KartConfig()
{
    n64::EadMiddleConfig kart;
    kart.frequency = 26800;
    kart.voices = 24;
    kart.reverbs = {{.window = 0x28, .gain = 0x4FFF}};

    return kart;
}

// Wave Race 64's engine with the first two reverbs of its session 0. The second runs at a quarter of the rate, with
// 0x18 units and 0x2FFF.
n64::EadMiddleConfig RaceConfig()
{
    n64::EadMiddleConfig race;
    race.frequency = 32000;
    race.standard_microcode = true;
    race.reverbs = {{.window = 8, .gain = 0x3FFF}, {.downsample = 4, .window = 0x18, .gain = 0x2FFF}};

    return race;
}

// Mario Kart 64's first reverb, and Wave Race 64's reverb at a quarter of the rate.
void TestMiddleReverbsFallByTheirGains()
{
    const n64::EadMiddleConfig kart = KartConfig();
    const n64::EadMiddleConfig race = RaceConfig();

    const std::optional<double> kart_time = sx::EadMiddleEffectTime(kart, 0, 26807.0);
    const std::optional<double> race_time = sx::EadMiddleEffectTime(race, 1, 32006.0);
    const std::optional<double> missing = sx::EadMiddleEffectTime(race, 2, 32006.0);

    XSFLIB_CHECK(SameValue(kart_time, CombTime(0x28 * 64, 0x4FFF, 26807.0)));
    XSFLIB_CHECK(SameValue(race_time, CombTime(0x18 * 64 * 4, 0x2FFF, 32006.0)));
    XSFLIB_CHECK(!missing.has_value());
}

// Returns whether a sample written into both delay lines of a reverb, at the first loads of a list, comes out of each
// side and falls as fast as an impulse at the reverb's input.
bool FallsAsTheInput(const std::vector<std::vector<double>>& sides, double rate, std::optional<double> input_time)
{
    const auto sounds = [](const std::vector<double>& side)
    {
        return std::ranges::any_of(side, [](double sample) { return sample != 0.0; });
    };
    const std::optional<double> time = seqlib::midi::MeasureReverbTime(sides, rate);

    return sides.size() == 2 && sounds(sides[0]) && sounds(sides[1]) && input_time && SameValue(time, *input_time);
}

// The early engine's ring, Mario Kart 64's first reverb and Wave Race 64's reverb at a quarter of the rate, with a
// sample written at the first loads of a frame. The reverb at the lower rate skips its first frames.
void TestEadSampleInTheLines()
{
    n64::EadEarlyConfig early;
    const n64::EadMiddleConfig kart = KartConfig();
    const n64::EadMiddleConfig race = RaceConfig();

    const n64::EffectImpulse early_impulse = sx::EadEarlyLineImpulse(early, 0x6000);
    const std::vector<std::vector<double>> early_sides = sx::EadEarlyEffectResponse(early, 6.0, early_impulse);
    const n64::EffectImpulse kart_impulse = sx::EadMiddleLineImpulse(kart, 0, 0x6000);
    const std::vector<std::vector<double>> kart_sides = sx::EadMiddleEffectResponse(kart, 6.0, kart_impulse);
    const n64::EffectImpulse race_impulse = sx::EadMiddleLineImpulse(race, 1, 0x6000);
    const std::vector<std::vector<double>> race_sides = sx::EadMiddleEffectResponse(race, 6.0, race_impulse);
    const n64::EffectImpulse missing = sx::EadMiddleLineImpulse(kart, 1, 0x6000);

    XSFLIB_CHECK(early_impulse.line_places.size() == 2);
    XSFLIB_CHECK(FallsAsTheInput(early_sides, early.ai_frequency, sx::EadEarlyEffectTime(early)));
    XSFLIB_CHECK(kart_impulse.line_places.size() == 2);
    XSFLIB_CHECK(FallsAsTheInput(kart_sides, 26807.0, sx::EadMiddleEffectTime(kart, 0, 26807.0)));
    XSFLIB_CHECK(race_impulse.line_places.size() == 2 && race_impulse.line_frame > 1);
    XSFLIB_CHECK(FallsAsTheInput(race_sides, 32006.0, sx::EadMiddleEffectTime(race, 1, 32006.0)));
    XSFLIB_CHECK(missing.line_places.empty());
}

// Paper Mario's echo is one delay of 13 chunks of 184 samples with a feedback of 20000/32768, and a low-pass that
// passes the low range.
void TestSbnEchoFallsByItsFeedback()
{
    constexpr int kRate = 32006;
    constexpr uint8_t kEcho = 5;
    const double repeats = 60.0 / (20.0 * std::log10(32768.0 / 20000.0));
    const double expected = repeats * 13 * 184 / kRate;

    const std::optional<double> time = sx::SbnEffectTime(kRate, kEcho);

    XSFLIB_CHECK(time.has_value());
    XSFLIB_CHECK(std::abs(seqlib::midi::ReverbTimeValue(*time) - seqlib::midi::ReverbTimeValue(expected)) <= 1);
    XSFLIB_CHECK(sx::SbnEffectKind(kEcho) == steps::ReverbKind::kEcho);
}

// A sample written into the echo's delay line ahead of its input comes out of the effect, and decays at the same rate
// as an impulse at the input.
void TestSbnSampleInTheLine()
{
    constexpr int kRate = 32006;
    constexpr uint8_t kEcho = 5;
    constexpr int kAhead = 2 * 184;
    const n64::EffectImpulse impulse = {.sample = 0x5000,
                                        .line_places = {sx::SbnEffectLinePlace(kRate, kEcho, 0, kAhead)}};

    const std::vector<std::vector<double>> sides = sx::SbnEffectResponse(kRate, kEcho, 10.0, impulse);
    const std::optional<double> written = seqlib::midi::MeasureReverbTime(sides, kRate);
    const std::optional<double> time = sx::SbnEffectTime(kRate, kEcho);

    XSFLIB_CHECK(sides.size() == 2);
    XSFLIB_CHECK(std::ranges::any_of(sides[0], [](double sample) { return sample != 0.0; }));
    XSFLIB_CHECK(std::ranges::all_of(sides[1], [](double sample) { return sample == 0.0; }));
    XSFLIB_CHECK(written.has_value() && time.has_value());
    XSFLIB_CHECK(std::abs(seqlib::midi::ReverbTimeValue(*written) - seqlib::midi::ReverbTimeValue(*time)) <= 1);
}

// A sample at the default place, one sample behind the input, comes out of the effect, and decays at the same rate as
// an impulse at the input.
void TestSbnSampleBehindTheInput()
{
    constexpr int kRate = 32006;
    constexpr uint8_t kEcho = 5;
    const n64::EffectImpulse impulse = {.sample = 0x5000, .line_places = {sx::SbnEffectLinePlace(kRate, kEcho, 0)}};

    const std::vector<std::vector<double>> sides = sx::SbnEffectResponse(kRate, kEcho, 10.0, impulse);
    const std::optional<double> written = seqlib::midi::MeasureReverbTime(sides, kRate);

    XSFLIB_CHECK(sides.size() == 2);
    XSFLIB_CHECK(std::ranges::any_of(sides[0], [](double sample) { return sample != 0.0; }));
    XSFLIB_CHECK(written.has_value() && SameValue(written, *sx::SbnEffectTime(kRate, kEcho)));
}

// The rooms are reverbs, and the chorus and the flange are delay lines. Types without a preset have no effect.
void TestSbnKinds()
{
    XSFLIB_CHECK(sx::SbnEffectKind(1) == steps::ReverbKind::kReverb);
    XSFLIB_CHECK(sx::SbnEffectKind(2) == steps::ReverbKind::kReverb);
    XSFLIB_CHECK(sx::SbnEffectKind(10) == steps::ReverbKind::kReverb);
    XSFLIB_CHECK(sx::SbnEffectKind(3) == steps::ReverbKind::kChorus);
    XSFLIB_CHECK(sx::SbnEffectKind(4) == steps::ReverbKind::kChorus);
    XSFLIB_CHECK(!sx::SbnEffectKind(0).has_value());
    XSFLIB_CHECK(!sx::SbnEffectKind(6).has_value());
    XSFLIB_CHECK(!sx::SbnEffectTime(32006, 0).has_value());
}

} // namespace

int main()
{
    return xsflib::testing::RunTest("sequence_export_n64_reverb_times",
                                    []
                                    {
                                        TestEchoFallsByItsFeedback();
                                        TestNoEffectHasNoTime();
                                        TestKindsFollowTheParameters();
                                        TestTimesFollowTheFrames();
                                        TestEarlyReverbFallsByItsGain();
                                        TestEarlyWithoutAReverbHasNoTime();
                                        TestMiddleReverbsFallByTheirGains();
                                        TestEadSampleInTheLines();
                                        TestSbnEchoFallsByItsFeedback();
                                        TestSbnSampleInTheLine();
                                        TestSbnSampleBehindTheInput();
                                        TestSbnKinds();
                                    });
}
