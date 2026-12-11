// SPDX-License-Identifier: MIT

// Tests of EffectResponse (ultralib/n64/effect_response.h) on a hand-made effect: a list that copies the wet buffers
// of the standard form to the dry ones. Its response is the impulse itself, at the first sample of the left and the
// right, and silence after it.

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "xsflib/testing/check.h"

#include "ultralib/n64/al_synth.h"
#include "ultralib/n64/audio_list.h"
#include "ultralib/n64/audio_memory.h"
#include "ultralib/n64/effect_response.h"
#include "ultralib/n64/frame_player.h"

namespace
{

namespace n64 = ultralib::n64;

constexpr int kFrameSamples = n64::kAlMaxChunkSamples;
constexpr uint32_t kBothSides = n64::kAlMaxChunkSamples * 4;
constexpr int16_t kImpulse = 0x6000;

// Builds the frames of the copy. Where `voices_end` is false, the list marks only the end of the chunk. Where `lines`
// is set, the first sample of the left and the right wet buffer comes from the sample at its first and its second
// address, two delay lines of one sample. The frame after the one that reads the lines clears them.
struct CopyEffect
{
    void Build(n64::AudioMemory& memory, n64::AudioList& list, uint32_t output, int samples)
    {
        frames++;
        list.ClearBuffer(n64::kAlMainLeft, kBothSides);
        list.ClearBuffer(n64::kAlAuxLeft, kBothSides);
        if (!lines.empty())
        {
            if (frames > 2)
            {
                const std::array<uint8_t, 2> zero = {};
                memory.Write(lines[0], zero.data(), zero.size());
                memory.Write(lines[1], zero.data(), zero.size());
            }

            list.SetBuffer(0, n64::kAlAuxLeft, 0, 2);
            list.LoadBuffer(lines[0]);
            list.SetBuffer(0, n64::kAlAuxRight, 0, 2);
            list.LoadBuffer(lines[1]);
        }

        if (voices_end)
        {
            list.MarkVoicesEnd();
        }
        else
        {
            list.MarkChunkEnd();
        }

        list.DmemMove(n64::kAlAuxLeft, n64::kAlMainLeft, kBothSides);
        list.SetBuffer(0, 0, 0, static_cast<uint32_t>(samples) * 2);
        list.Interleave(n64::kAlMainLeft, n64::kAlMainRight);
        list.SetBuffer(0, 0, 0, static_cast<uint32_t>(samples) * 4);
        list.SaveBuffer(output);
    }

    bool voices_end = true;
    std::vector<uint32_t> lines;
    int frames = 0;
};

// Runs `effect` with the impulse at the input of effect number `number`, or in the delay lines where `in_line` is set.
std::vector<std::vector<double>> Respond(CopyEffect& effect, double seconds, int number, bool in_line = false)
{
    n64::AudioMemory memory({}, 0x10000);
    n64::EffectImpulse impulse = {.sample = kImpulse, .effect = number};
    if (in_line)
    {
        effect.lines = {memory.Allocate(16), memory.Allocate(16)};
        impulse.line_places = effect.lines;
    }

    const n64::FrameFormat format = n64::AlFrameFormat(n64::AlSynthConfig{});
    const auto build = [&effect, &memory](n64::AudioList& list, uint32_t output, int samples)
    {
        effect.Build(memory, list, output, samples);
    };

    return n64::EffectResponse(format, memory, build, kFrameSamples, seconds, impulse);
}

// Checks that `sides` contains the impulse at the start of each side, then silence, over `samples` samples.
void CheckImpulse(const std::vector<std::vector<double>>& sides, std::size_t samples)
{
    XSFLIB_CHECK(sides.size() == 2);
    for (const std::vector<double>& side : sides)
    {
        XSFLIB_CHECK(side.size() == samples);
        XSFLIB_CHECK(side[0] == kImpulse);
        for (std::size_t i = 1; i < side.size(); i++)
        {
            XSFLIB_CHECK(side[i] == 0);
        }
    }
}

// At 32 kHz, 10 ms are two frames of 160 samples. The run gives one frame more, after an empty first frame.
void TestRespondsAfterAnEmptyFrame()
{
    CopyEffect effect;

    const std::vector<std::vector<double>> sides = Respond(effect, 0.01, 0);

    CheckImpulse(sides, kFrameSamples * 3);
    XSFLIB_CHECK(effect.frames == 4);
}

void TestTakesTheChunkEndWithoutVoicesEnd()
{
    CopyEffect effect;
    effect.voices_end = false;

    const std::vector<std::vector<double>> sides = Respond(effect, 0.0, 0);

    CheckImpulse(sides, kFrameSamples);
}

void TestTakesTheSampleInEachDelayLine()
{
    CopyEffect effect;

    const std::vector<std::vector<double>> sides = Respond(effect, 0.01, 0, true);

    CheckImpulse(sides, kFrameSamples * 3);
}

void TestHasNoResponseWithoutTheEffect()
{
    CopyEffect effect;

    const std::vector<std::vector<double>> sides = Respond(effect, 0.01, 1);

    XSFLIB_CHECK(sides.empty());
}

} // namespace

int main()
{
    return xsflib::testing::RunTest("n64_effect_response",
                                    []
                                    {
                                        TestRespondsAfterAnEmptyFrame();
                                        TestTakesTheChunkEndWithoutVoicesEnd();
                                        TestTakesTheSampleInEachDelayLine();
                                        TestHasNoResponseWithoutTheEffect();
                                    });
}
