// SPDX-License-Identifier: MIT

// The reverb times of the N64's effects, from a run of each engine's model on one impulse (ultralib/n64/
// effect_response.h). The conversions write them as General MIDI 2's reverb time.

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "ntdlib/sequence_export/performance_base.h"
#include "ntdlib/sequence_export/steps/reverb_times.h"
#include "seqlib/midi/performance.h"
#include "seqlib/midi/recorder.h"

#include "ultralib/n64/al_synth.h"
#include "ultralib/n64/audio_memory.h"
#include "ultralib/n64/ead_early.h"
#include "ultralib/n64/ead_later.h"
#include "ultralib/n64/ead_middle.h"
#include "ultralib/n64/effect_response.h"
#include "ultralib/n64/frame_player.h"

namespace ultralib::sequence_export::n64
{

// The samples of each frame of the runs: a multiple of the step of every form of the microcode.
inline constexpr int kEffectFrameSamples = 736;

// The work area of the runs, in bytes. The longest delay line fits in it.
inline constexpr std::size_t kEffectWorkBytes = 0x200000;

// The engines whose effects have a time. The first value of an effect's key.
enum class EffectEngine : uint8_t
{
    kAlSynth,
    kSbn,
    kEadEarly,
    kEadMiddle,
    kEadLater,
};

// A key that names an effect's model and every setting that changes its response: the engine first.
using EffectKey = std::vector<int64_t>;

// The time of the effect `key` (ntdlib's steps::EffectTimes, one cache for every engine). `respond(seconds)` runs
// the effect's model from one impulse and returns its left and right output at `sample_rate` (EffectResponse). It
// returns no channels where the effect doesn't run.
std::optional<double> ModelEffectTime(const EffectKey& key,
                                      const std::function<std::vector<std::vector<double>>(double)>& respond,
                                      double sample_rate);

// The response of libultra's synthesizer with `config` and no voice to `impulse` (EffectResponse), in frames of
// `frame_samples`. Its effect takes the sample as both sides of the auxiliary bus, as a note at the centre sends it.
std::vector<std::vector<double>> AlEffectResponse(const ultralib::n64::AlSynthConfig& config, double seconds,
                                                  const ultralib::n64::EffectImpulse& impulse,
                                                  int frame_samples = kEffectFrameSamples);

// The reverb time of the effect of libultra's synthesizer with `config`: its form, its rate, its effect, the parameters
// of a custom effect and whether its filters stay clear, in frames of `frame_samples`. The times are cached by those
// alone, as AlEffectSynth sets them. The other fields of `config` must keep their defaults. A section whose output is
// less than a chunk behind its input responds to the edges of the chunks, so the length of the frames can change the
// time. No value without an effect, or where the response gives none.
std::optional<double> AlEffectTime(const ultralib::n64::AlSynthConfig& config, int frame_samples = kEffectFrameSamples);

// The kind of the effect of libultra's synthesizer with `config`, for the approximations, by its parameters: one
// section with a modulated delay is a chorus, one section without is an echo, and more sections are a reverb. The
// presets of the two forms differ under the same name: the compact form's kEcho has a modulated delay.
ntdlib::sequence_export::steps::ReverbKind AlEffectKind(const ultralib::n64::AlSynthConfig& config);

// The effect of libultra's synthesizer in a game, as the game's profile gives it. No value of `effect` means that the
// effect isn't known. The form, the output rate, the parameters of a custom effect in alFxNew's order and the filters
// set the effect's reverb time (AlSynthConfig). So does the length of the game's frames, where the effect's response
// in them differs from its response in frames of kEffectFrameSamples.
struct AlEffectSettings
{
    std::optional<ultralib::n64::AlEffect> effect = ultralib::n64::AlEffect::kNone;
    ultralib::n64::AlSynthForm form = ultralib::n64::AlSynthForm::kStandard;
    int output_rate = 22050;
    std::span<const int32_t> custom_effect;
    bool filters_stay_clear = false;
    std::optional<int> frame_samples;
};

// The settings of the effect in `settings`: a profile or a song's settings with the fields of AlEffectSettings, named
// as in LibultraProfile. The fields `filters_stay_clear` and `effect_frame_samples` may be missing.
template <typename Settings>
AlEffectSettings AlEffectSettingsOf(const Settings& settings)
{
    AlEffectSettings out = {.effect = settings.effect,
                            .form = settings.form,
                            .output_rate = static_cast<int>(settings.output_rate),
                            .custom_effect = settings.custom_effect};
    if constexpr (requires { settings.filters_stay_clear; })
    {
        out.filters_stay_clear = settings.filters_stay_clear;
    }

    if constexpr (requires { settings.effect_frame_samples; })
    {
        out.frame_samples = settings.effect_frame_samples;
    }

    return out;
}

// The synthesizer of `settings`, as far as its effect goes.
ultralib::n64::AlSynthConfig AlEffectSynth(const AlEffectSettings& settings);

// The frames of the effect's reverb time of `settings`: the game's, or kEffectFrameSamples.
int AlEffectFrameSamples(const AlEffectSettings& settings);

// The controller of the channels' sends to the effect of `settings`: CC93 to a chorus or a flange, and CC91 to any
// other effect or to an effect that isn't known.
seqlib::midi::EventKind AlSendKind(const AlEffectSettings& settings);

// Whether the effect of `settings` is a chorus or a flange (AlEffectKind). The channels' sends to it go out as CC93.
bool AlEffectIsChorus(const AlEffectSettings& settings);

// Whether a send through `kind` to the current part of `output` must follow CC91 0: a CC93 to a part that hasn't been
// sent CC91. A player that follows General MIDI 2 starts CC91 at 40, and the game sends nothing to a reverb there.
bool NeedsReverbOff(const seqlib::midi::TrackOutput& output, seqlib::midi::EventKind kind);

// Sets the reverb time of `performance` to that of the effect of `settings`, where its notes send to it through CC91.
// An effect that isn't known, or a custom effect without its parameters, has no time. A chorus or a flange sets
// nothing: its notes send through CC93 (ChorusOnBus). Call it after the performance's approximations are set: it adds
// to them.
void SetAlEffectTime(ntdlib::sequence_export::PerformanceBase& performance, const AlEffectSettings& settings);

// The name of an effect of `kind` on bus `bus`, counted from 0 for bus A, for the approximations: "the reverb on bus
// B".
std::string BusEffectName(ntdlib::sequence_export::steps::ReverbKind kind, int bus);

// The approximation of a note that starts with a send above 0 to a chorus or a flange on bus `bus`, counted from 0 for
// bus A: "the chorus on bus A as CC93, the synth's chorus". The conversions add it once for each such note.
std::string ChorusOnBus(int bus);

// The responses of the EAD engines' models with `config` and no voice to `impulse` (EffectResponse), at the session's
// rate, in frames of `frame_samples`. 0 takes the engine's target: a video field's share of the rate, rounded up to 16.
std::vector<std::vector<double>> EadEarlyEffectResponse(const ultralib::n64::EadEarlyConfig& config, double seconds,
                                                        const ultralib::n64::EffectImpulse& impulse,
                                                        int frame_samples = 0);
std::vector<std::vector<double>> EadMiddleEffectResponse(const ultralib::n64::EadMiddleConfig& config, double seconds,
                                                         const ultralib::n64::EffectImpulse& impulse,
                                                         int frame_samples = 0);
std::vector<std::vector<double>> EadLaterEffectResponse(const ultralib::n64::EadLaterConfig& config, double seconds,
                                                        const ultralib::n64::EffectImpulse& impulse,
                                                        int frame_samples = 0);

// A sample written into the reverb's delay lines, left and right, for Ead...EffectResponse with the same
// `frame_samples`: at each line's place in a list (LinePlace), in a frame once the reverb takes what it loads. A run of
// the game's code that writes its sample before a list runs places it the same way, at the places in that list. No
// places without the reverb.
ultralib::n64::EffectImpulse EadEarlyLineImpulse(const ultralib::n64::EadEarlyConfig& config, int16_t sample,
                                                 int frame_samples = 0);
ultralib::n64::EffectImpulse EadMiddleLineImpulse(const ultralib::n64::EadMiddleConfig& config, int reverb,
                                                  int16_t sample, int frame_samples = 0);
ultralib::n64::EffectImpulse EadLaterLineImpulse(const ultralib::n64::EadLaterConfig& config, int reverb,
                                                 int16_t sample, int frame_samples = 0);

// The reverb times of the EAD engines' reverbs, at the console's output rate `output_rate`. The early engine has one
// reverb. The middle and later engines' `reverb` is the number of the reverb in `config`. No value without the reverb,
// or where the response gives none.
std::optional<double> EadEarlyEffectTime(const ultralib::n64::EadEarlyConfig& config);
std::optional<double> EadMiddleEffectTime(const ultralib::n64::EadMiddleConfig& config, int reverb, double output_rate);
std::optional<double> EadLaterEffectTime(const ultralib::n64::EadLaterConfig& config, int reverb, double output_rate);

// The response of Paper Mario's engine (n64/sbn_player.h) at `output_rate`, with effect `type` on the music's bus and
// no voice, to `impulse` (EffectResponse). Its effect takes the sample as both sides of the bus, as a note at the
// centre sends it. The engine loads the effect in the first frame.
std::vector<std::vector<double>> SbnEffectResponse(int output_rate, uint8_t type, double seconds,
                                                   const ultralib::n64::EffectImpulse& impulse);

// Where a sample written into the delay line of Paper Mario's effects goes: one sample behind the input of the first
// chunk of the next list. That is the newest sample in the line, the last that the input stage saved before the list.
// The anchor of libultra's effect writes its sample by the same rule.
inline constexpr int kSbnLineAhead = -1;

// The line place of SbnEffectResponse's run for a sample `ahead` samples past the input of the second frame's first
// chunk, in the delay line on `side` (0 the left, 1 the right). A run of the game's code that writes its sample before
// a list runs places it the same way, from the input of that list's first chunk.
uint32_t SbnEffectLinePlace(int output_rate, uint8_t type, int side, int ahead = kSbnLineAhead);

// The kind of the effect `type` of Paper Mario's engine, for the approximations: 1, 2 and 10 are rooms, 5 the echo, and
// 3 and 4 the chorus and the flange. No value for a type without an effect.
std::optional<ntdlib::sequence_export::steps::ReverbKind> SbnEffectKind(uint8_t type);

// The reverb time of the effect `type` of Paper Mario's engine at `output_rate`. No value for a type without an effect,
// or where the response gives none.
std::optional<double> SbnEffectTime(int output_rate, uint8_t type);

} // namespace ultralib::sequence_export::n64
