// SPDX-License-Identifier: MIT

// A delay line of an engine's effect, where a model of the engine keeps it.

#pragma once

#include <cstdint>

namespace ultralib::n64
{

// A delay line of an effect in the work area (AudioMemory::Work): its first byte and its size in bytes.
struct EffectLine
{
    uint32_t address = 0;
    uint32_t bytes = 0;
};

} // namespace ultralib::n64
