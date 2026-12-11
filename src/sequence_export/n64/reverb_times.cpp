// SPDX-License-Identifier: MIT

#include "ultralib/sequence_export/n64/reverb_times.h"

#include <cstddef>
#include <string>

#include "ntdlib/rounding.h"

#include "n64/ead_lists.h"
#include "ultralib/n64/audio_list.h"
#include "ultralib/n64/sbn.h"
#include "ultralib/n64/sbn_player.h"

namespace ultralib::sequence_export::n64
{
namespace
{

namespace un64 = ultralib::n64;
namespace steps = ntdlib::sequence_export::steps;

// The sample that libultra's effect takes on each side. The effect's input is 0.707 of the sum of the sides, near
// full scale without clipping.
constexpr int16_t kAlImpulse = 0x5000;

// The sample that an EAD engine's reverb takes on each side. Each side has a ring of its own, and the reverb's output
// adds to the dry signal. The sample stays near full scale without clipping.
constexpr int16_t kEadImpulse = 0x6000;

// The rate of the video fields that the early and later engines take their frames from.
constexpr int kEadRefreshRate = 60;

// The samples of a frame of an EAD engine: `frame_samples`, or where it is 0, the engine's target, a video field's
// share of the rate rounded up to 16. The engines split a frame into a fixed number of updates, each within a chunk of
// DMEM. A longer frame would overrun the chunks.
int FrameSamplesOr(int frame_samples, int rate, int refresh_rate)
{
    return frame_samples > 0 ? frame_samples : ntdlib::AlignUp(rate / refresh_rate, 16);
}

// An idle model of an EAD engine, as the runs of its effect take it: it has no files and plays no voice.
template <typename Player, typename Files, typename Config>
struct EadEffectRun
{
    explicit EadEffectRun(const Config& config) : player(config, files, memory)
    {
    }

    un64::AudioMemory memory{{}, kEffectWorkBytes};
    Files files;
    Player player;
};

using EadEarlyRun = EadEffectRun<un64::EadEarlyPlayer, un64::EadEarlyFiles, un64::EadEarlyConfig>;
using EadMiddleRun = EadEffectRun<un64::EadMiddlePlayer, un64::EadEarlyFiles, un64::EadMiddleConfig>;
using EadLaterRun = EadEffectRun<un64::EadLaterPlayer, un64::EadLaterFiles, un64::EadLaterConfig>;

template <typename Run, typename Config>
std::vector<std::vector<double>> EadResponse(const Config& config, const un64::FrameFormat& format, int frame_samples,
                                             double seconds, const un64::EffectImpulse& impulse)
{
    Run run(config);
    const auto build = [&run](un64::AudioList& list, uint32_t output, int samples)
    {
        run.player.RunFrame(list, run.memory, output, samples);
    };

    return un64::EffectResponse(format, run.memory, build, frame_samples, seconds, impulse);
}

// A sample written into the two delay lines that `line_of(player, side)` gives, at their places (LinePlace) in the
// first frame of EadResponse's run from kSteadyFrame on whose list loads from both. A reverb at a lower rate ignores
// what it loads in its first two frames, so an earlier frame would lose the sample. The places depend only on the
// lists, so the lists don't run. No places where no frame loads from both lines.
template <typename Run, typename Config, typename LineOf>
un64::EffectImpulse EadLineImpulse(const Config& config, int frame_samples, uint8_t load, int16_t sample,
                                   const LineOf& line_of)
{
    constexpr int kSteadyFrame = 3;
    constexpr int kLastFrame = 8;
    Run run(config);
    const uint32_t output = run.memory.Allocate(static_cast<std::size_t>(frame_samples) * 4);
    un64::AudioList list;
    for (int frame = 0; frame <= kLastFrame; frame++)
    {
        list.Clear();
        run.player.RunFrame(list, run.memory, output, frame_samples);
        const std::optional<uint32_t> left = un64::LinePlace(list.commands, load, line_of(run.player, 0));
        const std::optional<uint32_t> right = un64::LinePlace(list.commands, load, line_of(run.player, 1));
        if (frame >= kSteadyFrame && left && right)
        {
            return {.sample = sample, .line_places = {*left, *right}, .line_frame = frame};
        }
    }

    return {.sample = sample};
}

// The effects measured so far.
steps::EffectTimes<EffectKey> times;

// The sample that the effect of Paper Mario's engine takes on each side: near full scale without clipping.
constexpr int16_t kSbnImpulse = 0x5000;

// An idle model of Paper Mario's engine with an effect requested on the music's bus. It plays no song: the archive is
// empty.
struct SbnEffectRun
{
    SbnEffectRun(int output_rate, uint8_t type) : config{.output_rate = output_rate}, player(config, archive, memory)
    {
        player.SetBusEffect(un64::SbnPlayer::kMusicBus, type);
    }

    un64::AudioMemory memory{{}, kEffectWorkBytes};
    un64::SbnArchive archive;
    un64::SbnPlayerConfig config;
    un64::SbnPlayer player;
};

} // namespace

std::optional<double> ModelEffectTime(const EffectKey& key,
                                      const std::function<std::vector<std::vector<double>>(double)>& respond,
                                      double sample_rate)
{
    return times.Time(key, respond, sample_rate);
}

std::vector<std::vector<double>> AlEffectResponse(const un64::AlSynthConfig& config, double seconds,
                                                  const un64::EffectImpulse& impulse, int frame_samples)
{
    un64::AudioMemory memory({}, kEffectWorkBytes);
    un64::AlSynth synth(config, memory);
    const auto build = [&synth, &memory](un64::AudioList& list, uint32_t output, int samples)
    {
        synth.BuildCommands(list, memory, output, samples);
    };

    return un64::EffectResponse(un64::AlFrameFormat(config), memory, build, frame_samples, seconds, impulse);
}

std::optional<double> AlEffectTime(const un64::AlSynthConfig& config, int frame_samples)
{
    if (config.effect == un64::AlEffect::kNone)
    {
        return std::nullopt;
    }

    EffectKey key = {static_cast<int64_t>(EffectEngine::kAlSynth),
                     static_cast<int64_t>(config.form),
                     config.output_rate,
                     static_cast<int64_t>(config.effect),
                     config.filters_stay_clear,
                     frame_samples};
    if (config.effect == un64::AlEffect::kCustom)
    {
        key.insert(key.end(), config.custom_effect.begin(), config.custom_effect.end());
    }

    const auto respond = [&config, frame_samples](double seconds)
    {
        return AlEffectResponse(config, seconds, {.sample = kAlImpulse}, frame_samples);
    };

    return ModelEffectTime(key, respond, config.output_rate);
}

std::vector<std::vector<double>> EadEarlyEffectResponse(const un64::EadEarlyConfig& config, double seconds,
                                                        const un64::EffectImpulse& impulse, int frame_samples)
{
    const int samples = FrameSamplesOr(frame_samples, config.ai_frequency, kEadRefreshRate);

    return EadResponse<EadEarlyRun>(config, un64::EadEarlyFrameFormat(config), samples, seconds, impulse);
}

std::vector<std::vector<double>> EadMiddleEffectResponse(const un64::EadMiddleConfig& config, double seconds,
                                                         const un64::EffectImpulse& impulse, int frame_samples)
{
    const int samples = FrameSamplesOr(frame_samples, config.frequency, config.refresh_rate);

    return EadResponse<EadMiddleRun>(config, un64::EadMiddleFrameFormat(config), samples, seconds, impulse);
}

std::vector<std::vector<double>> EadLaterEffectResponse(const un64::EadLaterConfig& config, double seconds,
                                                        const un64::EffectImpulse& impulse, int frame_samples)
{
    const int samples = FrameSamplesOr(frame_samples, config.sampling_frequency, kEadRefreshRate);

    return EadResponse<EadLaterRun>(config, un64::EadLaterFrameFormat(config), samples, seconds, impulse);
}

un64::EffectImpulse EadEarlyLineImpulse(const un64::EadEarlyConfig& config, int16_t sample, int frame_samples)
{
    const int samples = FrameSamplesOr(frame_samples, config.ai_frequency, kEadRefreshRate);
    const auto line_of = [](const un64::EadEarlyPlayer& player, int side)
    {
        return player.ReverbLine(side);
    };

    return EadLineImpulse<EadEarlyRun>(config, samples, un64::kAudioLoadBuffer, sample, line_of);
}

un64::EffectImpulse EadMiddleLineImpulse(const un64::EadMiddleConfig& config, int reverb, int16_t sample,
                                         int frame_samples)
{
    if (reverb < 0 || static_cast<std::size_t>(reverb) >= config.reverbs.size())
    {
        return {.sample = sample};
    }

    const int samples = FrameSamplesOr(frame_samples, config.frequency, config.refresh_rate);
    const uint8_t load = un64::EadMiddleLoadOpcode(config);
    const auto line_of = [reverb](const un64::EadMiddlePlayer& player, int side)
    {
        return player.ReverbLine(reverb, side);
    };

    return EadLineImpulse<EadMiddleRun>(config, samples, load, sample, line_of);
}

un64::EffectImpulse EadLaterLineImpulse(const un64::EadLaterConfig& config, int reverb, int16_t sample,
                                        int frame_samples)
{
    if (reverb < 0 || static_cast<std::size_t>(reverb) >= config.reverbs.size())
    {
        return {.sample = sample};
    }

    const int samples = FrameSamplesOr(frame_samples, config.sampling_frequency, kEadRefreshRate);
    const auto line_of = [reverb](const un64::EadLaterPlayer& player, int side)
    {
        return player.ReverbLine(reverb, side);
    };

    return EadLineImpulse<EadLaterRun>(config, samples, un64::ead_lists::kLoadOpcode, sample, line_of);
}

std::optional<double> EadEarlyEffectTime(const un64::EadEarlyConfig& config)
{
    if (config.reverb_window == 0)
    {
        return std::nullopt;
    }

    const EffectKey key = {static_cast<int64_t>(EffectEngine::kEadEarly), config.ai_frequency, config.reverb_window,
                           config.reverb_gain};
    const auto respond = [&config](double seconds)
    {
        return EadEarlyEffectResponse(config, seconds, {.sample = kEadImpulse});
    };

    return ModelEffectTime(key, respond, config.ai_frequency);
}

std::optional<double> EadMiddleEffectTime(const un64::EadMiddleConfig& config, int reverb, double output_rate)
{
    if (reverb < 0 || static_cast<std::size_t>(reverb) >= config.reverbs.size())
    {
        return std::nullopt;
    }

    // Each reverb has rings of its own, and the others don't change its response. The run has this one alone.
    un64::EadMiddleConfig alone = config;
    alone.reverbs = {config.reverbs[static_cast<std::size_t>(reverb)]};
    const un64::EadMiddleReverb& settings = alone.reverbs.front();
    const EffectKey key = {static_cast<int64_t>(EffectEngine::kEadMiddle),
                           static_cast<int64_t>(output_rate),
                           alone.frequency,
                           alone.frames_per_list,
                           alone.refresh_rate,
                           alone.standard_microcode,
                           settings.downsample,
                           settings.window,
                           settings.gain,
                           settings.in_use};
    const auto respond = [&alone](double seconds)
    {
        return EadMiddleEffectResponse(alone, seconds, {.sample = kEadImpulse});
    };

    return ModelEffectTime(key, respond, output_rate);
}

std::optional<double> EadLaterEffectTime(const un64::EadLaterConfig& config, int reverb, double output_rate)
{
    if (reverb < 0 || static_cast<std::size_t>(reverb) >= config.reverbs.size())
    {
        return std::nullopt;
    }

    // A reverb may add to another, so the run has every reverb of the session.
    EffectKey key = {static_cast<int64_t>(EffectEngine::kEadLater), static_cast<int64_t>(output_rate),
                     static_cast<int64_t>(config.version), config.sampling_frequency, reverb};
    for (const un64::EadLaterReverb& settings : config.reverbs)
    {
        key.insert(key.end(),
                   {settings.downsample, settings.window, settings.decay, settings.second_delay, settings.second_gain,
                    settings.volume, settings.leak_right_to_left, settings.leak_left_to_right, settings.send_to,
                    settings.send_gain, settings.low_pass_left, settings.low_pass_right});
    }

    const auto respond = [&config, reverb](double seconds)
    {
        return EadLaterEffectResponse(config, seconds, {.sample = kEadImpulse, .effect = reverb});
    };

    return ModelEffectTime(key, respond, output_rate);
}

std::vector<std::vector<double>> SbnEffectResponse(int output_rate, uint8_t type, double seconds,
                                                   const un64::EffectImpulse& impulse)
{
    SbnEffectRun run(output_rate, type);
    const auto build = [&run](un64::AudioList& list, uint32_t output, int samples)
    {
        run.player.RunFrame(list, run.memory, output, samples);
    };

    return un64::EffectResponse(un64::SbnFrameFormat(run.config), run.memory, build, kEffectFrameSamples, seconds,
                                impulse);
}

uint32_t SbnEffectLinePlace(int output_rate, uint8_t type, int side, int ahead)
{
    // The first frame's list loads the effect and moves the input to the second frame's first chunk. The place depends
    // only on the list, so the list doesn't run.
    SbnEffectRun run(output_rate, type);
    un64::AudioList list;
    const uint32_t output = run.memory.Allocate(static_cast<std::size_t>(kEffectFrameSamples) * 4);
    run.player.RunFrame(list, run.memory, output, kEffectFrameSamples);

    return run.player.EffectLinePlace(un64::SbnPlayer::kMusicBus, side, ahead);
}

std::optional<steps::ReverbKind> SbnEffectKind(uint8_t type)
{
    // The engine's presets (PresetOf in src/n64/sbn_player_synthesis.cpp).
    switch (type)
    {
    case 1:
    case 2:
    case 10:
        return steps::ReverbKind::kReverb;

    case 3:
    case 4:
        return steps::ReverbKind::kChorus;

    case 5:
        return steps::ReverbKind::kEcho;

    default:
        return std::nullopt;
    }
}

std::optional<double> SbnEffectTime(int output_rate, uint8_t type)
{
    if (!SbnEffectKind(type))
    {
        return std::nullopt;
    }

    const EffectKey key = {static_cast<int64_t>(EffectEngine::kSbn), output_rate, type};
    const auto respond = [output_rate, type](double seconds)
    {
        return SbnEffectResponse(output_rate, type, seconds, {.sample = kSbnImpulse});
    };

    return ModelEffectTime(key, respond, output_rate);
}

steps::ReverbKind AlEffectKind(const un64::AlSynthConfig& config)
{
    // alFxNew's parameters: the sections and the length, then 8 for each section. The sixth of a section is the rate
    // of its modulation.
    constexpr std::size_t kFirstRate = 7;
    const std::vector<int32_t>& parameters = un64::AlEffectParameters(config);
    if (parameters.empty() || parameters[0] != 1)
    {
        return steps::ReverbKind::kReverb;
    }

    return parameters.size() > kFirstRate && parameters[kFirstRate] != 0 ? steps::ReverbKind::kChorus
                                                                         : steps::ReverbKind::kEcho;
}

un64::AlSynthConfig AlEffectSynth(const AlEffectSettings& settings)
{
    un64::AlSynthConfig config;
    config.form = settings.form;
    config.output_rate = settings.output_rate;
    config.effect = settings.effect.value_or(un64::AlEffect::kNone);
    config.custom_effect.assign(settings.custom_effect.begin(), settings.custom_effect.end());
    config.filters_stay_clear = settings.filters_stay_clear;

    return config;
}

int AlEffectFrameSamples(const AlEffectSettings& settings)
{
    return settings.frame_samples.value_or(kEffectFrameSamples);
}

bool AlEffectIsChorus(const AlEffectSettings& settings)
{
    return settings.effect && AlEffectKind(AlEffectSynth(settings)) == steps::ReverbKind::kChorus;
}

seqlib::midi::EventKind AlSendKind(const AlEffectSettings& settings)
{
    return AlEffectIsChorus(settings) ? seqlib::midi::EventKind::kChorus : seqlib::midi::EventKind::kReverb;
}

bool NeedsReverbOff(const seqlib::midi::TrackOutput& output, seqlib::midi::EventKind kind)
{
    return kind == seqlib::midi::EventKind::kChorus &&
           !output.sent.contains({output.part, seqlib::midi::EventKind::kReverb});
}

void SetAlEffectTime(ntdlib::sequence_export::PerformanceBase& performance, const AlEffectSettings& settings)
{
    if (settings.effect == un64::AlEffect::kNone || AlEffectIsChorus(settings))
    {
        return;
    }

    const un64::AlSynthConfig config = AlEffectSynth(settings);
    const steps::ReverbKind kind = settings.effect ? AlEffectKind(config) : steps::ReverbKind::kReverb;
    steps::ReverbEffect effect = {.name = steps::NameOnBusA(kind), .kind = kind, .sends = steps::SendsOf(performance)};
    const bool known = settings.effect && (settings.effect != un64::AlEffect::kCustom || !config.custom_effect.empty());
    if (known)
    {
        if (const std::optional<double> seconds = AlEffectTime(config, AlEffectFrameSamples(settings)))
        {
            effect.times = {{.tick = 0, .seconds = *seconds}};
        }
    }

    steps::SetReverbTimes(performance, std::span<const steps::ReverbEffect>(&effect, 1));
}

std::string BusEffectName(steps::ReverbKind kind, int bus)
{
    std::string name = steps::NameOnBusA(kind);
    name.back() = static_cast<char>('A' + bus);

    return name;
}

std::string ChorusOnBus(int bus)
{
    return BusEffectName(steps::ReverbKind::kChorus, bus) + " as CC93, the synth's chorus";
}

} // namespace ultralib::sequence_export::n64
