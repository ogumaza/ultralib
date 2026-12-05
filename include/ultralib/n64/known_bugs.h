// SPDX-License-Identifier: MIT

// The known bugs of the Nintendo 64 drivers that ultralib models (xsflib/known_bugs.h).

#pragma once

#include "xsflib/known_bugs.h"

namespace ultralib::n64
{

// Ubi Soft's SND library (ubi_midi.h) acts on CC7, CC10, CC91, programs and tempos when its reader reads them. The
// reader reads them right after the timed event before them, and sends them at the start of that event's frame. A
// tempo counts from that event on. The reader keeps each event's delta and adds it to the next timed event, so the
// file's timing stands for every other event. The fix sets each one at the tick that the file gives it.
inline constexpr xsflib::KnownBug kUbiEarlyControllers{
    .id = "ultralib-ubi-early-controllers",
    .console = "Nintendo 64",
    .driver = "Ubi Soft's SND library",
    .description =
        "The game sends volumes, pans, effect sends, programs and tempos at the start of the frame of the note, "
        "pitch bend or pedal before them. The fix plays each one at the time that the file gives it.",
};

} // namespace ultralib::n64
