// SPDX-License-Identifier: MIT

#include "ultralib/n64/effect_response.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <stdexcept>

#include "xsflib/bytes.h"

#include "ultralib/n64/audio_rsp.h"

namespace ultralib::n64
{
namespace
{

// Returns the command before which effect number `effect` takes its input, or no value where the list has none.
std::optional<std::size_t> EffectInput(const AudioList& list, int effect)
{
    const auto ends_voices = [](const AudioMark& mark)
    {
        return !mark.voice && !mark.chunk_end;
    };
    const bool voices_end = std::ranges::any_of(list.marks, ends_voices);
    int found = 0;
    for (const AudioMark& mark : list.marks)
    {
        const bool ends = voices_end ? ends_voices(mark) : mark.chunk_end;
        if (ends && found++ == effect)
        {
            return mark.command;
        }
    }

    return std::nullopt;
}

// Adds `impulse` to the first sample of each wet area in DMEM.
void AddImpulse(AudioRsp& rsp, const FrameFormat& format, int16_t impulse)
{
    for (const VoiceArea& area : format.areas)
    {
        if (area.wet)
        {
            uint8_t* const sample = rsp.Dmem().data() + area.place;
            const int sum = std::clamp(static_cast<int16_t>(xsflib::LoadBe16(sample)) + impulse, -32768, 32767);
            xsflib::StoreBe16(sample, static_cast<uint16_t>(sum));
        }
    }
}

} // namespace

std::optional<uint32_t> LinePlace(std::span<const AudioCommand> list, uint8_t load_opcode, const EffectLine& line,
                                  int ahead)
{
    constexpr uint32_t kAddressMask = 0xFFFFFF;
    const uint32_t start = line.address & kAddressMask;
    for (const AudioCommand& command : list)
    {
        const uint32_t address = command.w1 & kAddressMask;
        if (command.Opcode() == load_opcode && address >= start && address - start < line.bytes)
        {
            return start + (address - start + static_cast<uint32_t>(ahead) * 2) % line.bytes;
        }
    }

    return std::nullopt;
}

std::vector<std::vector<double>> EffectResponse(const FrameFormat& format, AudioMemory& memory,
                                                const BuildFrameFunction& build, int frame_samples, double seconds,
                                                const EffectImpulse& impulse)
{
    if (frame_samples < format.frame_step || frame_samples % format.frame_step != 0)
    {
        throw std::invalid_argument("A frame's samples aren't a multiple of the format's step.");
    }

    const auto frames = static_cast<int>(seconds * format.output_rate / frame_samples) + 1;
    const uint32_t output = memory.Allocate(static_cast<std::size_t>(frame_samples) * 4);
    AudioRsp rsp(format.microcode);
    AudioList list;
    std::vector<std::vector<double>> sides(2);
    for (int frame = 0; frame <= frames; frame++)
    {
        list.Clear();
        build(list, output, frame_samples);
        rsp.StartTask();
        const std::span<const AudioCommand> commands = list.commands;
        if (frame == impulse.line_frame && !impulse.line_places.empty())
        {
            for (const uint32_t place : impulse.line_places)
            {
                xsflib::StoreBe16(memory.Work().data() + place, static_cast<uint16_t>(impulse.sample));
            }

            rsp.Run(commands, memory);
        }
        else if (frame == 1 && impulse.line_places.empty())
        {
            const std::optional<std::size_t> input = EffectInput(list, impulse.effect);
            if (!input)
            {
                return {};
            }

            rsp.Run(commands.first(*input), memory);
            AddImpulse(rsp, format, impulse.sample);
            rsp.Run(commands.subspan(*input), memory);
        }
        else
        {
            rsp.Run(commands, memory);
        }

        if (frame >= 1)
        {
            const uint8_t* const samples = memory.Work().data() + output;
            for (int i = 0; i < frame_samples * 2; i++)
            {
                const auto sample =
                    static_cast<int16_t>(xsflib::LoadBe16(samples + static_cast<std::ptrdiff_t>(i) * 2));
                sides[static_cast<std::size_t>(i % 2)].push_back(sample);
            }
        }
    }

    return sides;
}

} // namespace ultralib::n64
