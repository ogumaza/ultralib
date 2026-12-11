// SPDX-License-Identifier: MIT

// The response of an engine's effect to one impulse, for the reverb time of a conversion. The engine's lists run on the
// model of the audio microcode with no voice, and one impulse enters the effect's input.

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "ultralib/n64/audio_list.h"
#include "ultralib/n64/audio_memory.h"
#include "ultralib/n64/effect_line.h"
#include "ultralib/n64/frame_player.h"

namespace ultralib::n64
{

// Appends the commands of a frame of `samples` output samples to `list`. The list saves the samples at `output`.
using BuildFrameFunction = std::function<void(AudioList& list, uint32_t output, int samples)>;

// Where the impulse of EffectResponse enters.
struct EffectImpulse
{
    int16_t sample = 0x4000;

    // The number of the effect whose input takes the sample, in the order of a frame's list. The sample is added to the
    // first sample of each wet area of the format (FrameFormat::areas), at the `effect`-th MarkVoicesEnd of the list,
    // or at its `effect`-th MarkChunkEnd where the list has no MarkVoicesEnd.
    int effect = 0;

    // Where set, the sample goes into the effect's delay lines instead: it replaces the 16-bit sample at each of these
    // addresses of the work area (AudioMemory::Work), before frame `line_frame`, such as one place in the left line and
    // one in the right. That is where a run of a game's code writes it. An effect may load its lines only from a later
    // frame on, such as a reverb at a lower rate that skips its first frames.
    std::vector<uint32_t> line_places;
    int line_frame = 1;
};

// The samples past the first load of a delay line where a written sample goes (LinePlace). A microcode may load a few
// samples before the ones that it uses, as a resampler at a lower rate does.
constexpr int kLineAhead = 8;

// Returns the address of the sample `ahead` samples past the first one that the first load of `list` from `line` reads,
// wrapping within the line, or no value where no load reads the line. A load is a command with `load_opcode` whose
// second word is an address. The addresses compare in their low 24 bits, as the microcodes take them.
std::optional<uint32_t> LinePlace(std::span<const AudioCommand> list, uint8_t load_opcode, const EffectLine& line,
                                  int ahead = kLineAhead);

// Returns the left and the right output of an engine's effect on one impulse, as doubles at the format's output rate.
// The run lasts `seconds` and one frame more, in frames of `frame_samples` samples, a multiple of the format's step.
// `build` builds each frame of an engine that plays no voice, so that the output contains only the effect's.
//
// The first frame runs empty, and the impulse enters in the second, or before `line_frame` where it goes into the
// lines. The output starts with the second frame. It is empty where the second frame has no input for the effect: the
// effect doesn't run.
std::vector<std::vector<double>> EffectResponse(const FrameFormat& format, AudioMemory& memory,
                                                const BuildFrameFunction& build, int frame_samples, double seconds,
                                                const EffectImpulse& impulse);

} // namespace ultralib::n64
