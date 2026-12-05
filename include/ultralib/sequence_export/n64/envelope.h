// SPDX-License-Identifier: MIT

// Fits an engine's envelope to SoundFont's: a delay, an attack in a straight line of amplitude, a decay in a straight
// line of decibels, a sustain and a release. An engine's envelope is a list of straight lines.

#pragma once

#include <vector>

#include "ultralib/sequence_export/n64/instruments.h"

namespace ultralib::sequence_export::n64
{

// The milliseconds of a SoundFont release that has the energy of a straight line from a level to nothing in `line_ms`,
// whose square is the amplitude: (1 - t / T)^4 has an energy of T / 5 (seqlib's envelope_fall.h). The release falls
// 100 dB in 2 ln 10 times the line's time.
double SquaredLineReleaseMs(double line_ms);

// Where an envelope stands, on the scale whose square is the note's amplitude.
struct EnvelopePoint
{
    double updates = 0.0;
    double level = 0.0;
};

struct EnvelopeShape
{
    std::vector<EnvelopePoint> points;
    bool ends = false;          // the end of the list ends the note
    bool squared_lines = false; // the amplitude is the square of the line, and not the line
    double held_updates = 0.0;  // the updates that the top holds before the fall, left out of the points
};

// The level of `shape` after `updates` of its updates.
double LevelAt(const EnvelopeShape& shape, double updates);

// Fits an envelope's shape to a SoundFont's envelope. Returns the amplitude at the top of the envelope. `fade` is what
// the note's release takes from the level in each update. A shape's first point may stand above 0.
double FitEnvelope(Zone& zone, const EnvelopeShape& shape, double updates_per_second, double fade);

} // namespace ultralib::sequence_export::n64
