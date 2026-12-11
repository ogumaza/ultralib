// SPDX-License-Identifier: MIT

// Wave Race 64 (USA, Rev 1): how the game plays each piece of its music, sequences 0x02 to 0x20. A piece is a sequence
// with the session, the function that starts it, the fade-in and the variation that the game gives it. The facts come
// from the game's code and from runs of the game to a race:
//
// - The session set at 0x800C1714 takes a session, 0 to 10, from the table at 0x800EC884. It resets the sound and
//   waits for the reset. Sessions 0 and 10 run at 32000 samples a second, sessions 1 to 9 at 26900. The sessions differ
//   in their reverbs and memory pools. Only three requests call it: 0 (0x800C2304), 7 (0x800C2718) and 11
//   (0x800C2DB4).
// - The game's sound requests go through 0x800C21F4, with a number and an argument. Request 0 sets session 0 before
//   the title's music. Request 7 starts course c, 0 to 8: it sets session c + 1 and loads sequence c + 6, the course's
//   music. A timer starts the music on sequence player 2 when the race starts (0x800BF520).
// - When a race plays 0x1A on player 3 (0x800C3A48 or 0x800C3AA8), the game fades player 2 out over 10 frames
//   (0x800C1674) and sets the countdown at 0x800E7CEC to 18. When the countdown reaches 0, the call at 0x800BF67C
//   starts the course music again with variation 1 and a fade-in of 120 frames.
// - The music of a race plays in the session of the course that was raced. Request 6 picks the result's jingle by the
//   mode and the result, never by the course. Request 3 starts 0x16 when the state word at 0x801D7DC8 is 4. Request 4
//   sets that state at a race's end. Request 12 starts 0x16 when the state is 5. It sets no session either, and 0x16
//   then plays in the session of the race before it: a reading. The function at 0x800C30F8 also starts 0x16 when the
//   byte at 0x800E7C94 is 4. No call in the main segment reaches it.
// - The course select's preview (request 2 with argument 1) starts 0x19 in the session that request 7 set for the
//   course under the cursor.
// - Request 11 sets session 10 for the ending.
// - The functions that start a sequence take its number in a0 and a fade-in in frames in a1. Each sets its player's
//   volume.
//
// Header-only, with the standard library and `n64/sequence_pieces.h`.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "ultralib/n64/sequence_pieces.h"

namespace ultralib::n64::wave_race_64
{

// The sequences, the courses, and the sessions that no course uses.
inline constexpr std::size_t kSequences = 0x21;
inline constexpr uint32_t kCourses = 9;
inline constexpr uint32_t kMenuSession = 0;
inline constexpr uint32_t kEndingSession = 10;

// The session of course `course`, 0 to 8.
constexpr uint32_t CourseSession(uint32_t course)
{
    return course + 1;
}

// The rate that a session's row gives, in samples a second. The reset of a session passes it to osAiSetFrequency
// (0x800CA5A0, called at 0x800B8720). The video interface's divider gives 32006 and 26896.
inline constexpr uint32_t kMenuRate = 32000;
inline constexpr uint32_t kCourseRate = 26900;

constexpr uint32_t SessionRate(uint32_t session)
{
    return session == kMenuSession || session == kEndingSession ? kMenuRate : kCourseRate;
}

// The first race of the championship is on Sunny Beach, course 1. The music of a race plays first in its session.
inline constexpr uint32_t kFirstRaceSession = CourseSession(1);

// The functions that start a sequence. 0x800C1540 is 0x800C1588 with a store of its third argument at 0x8003FF4F,
// the variation of sequence player 2. The players' structures start at 0x8003FCC8, 0x140 bytes apart, and the variation
// is the byte at offset 7.
inline constexpr uint32_t kStartOnPlayer1 = 0x800C1500;
inline constexpr uint32_t kStartCourseMusic = 0x800C1540;
inline constexpr uint32_t kStartOnPlayer2 = 0x800C1588;
inline constexpr uint32_t kStartOnPlayer3 = 0x800C15C8;

// The variations that the calls of 0x800C1540 store. The race start passes 0 (a2, set at 0x800BF51C). The restart
// after 0x1A passes 1 (0x800BF680) with a fade-in of 120 frames (0x800BF678). The other functions store none. The
// engine sets -1 at the boot. Of the game's music, only the course music, 0x07 to 0x0E, tests the variation. It plays
// one arrangement with 0, and another with 1 or -1.
inline constexpr int8_t kRaceStartVariation = 0;
inline constexpr int8_t kRestartVariation = 1;
inline constexpr uint32_t kRestartFade = 120;
inline constexpr int8_t kBootVariation = -1;

// The sequence player that `start` starts a sequence on.
constexpr uint32_t Player(uint32_t start)
{
    if (start == kStartOnPlayer1)
    {
        return 1;
    }

    return start == kStartOnPlayer3 ? 3 : 2;
}

// Each sequence player's volume, as the functions that start a sequence set it.
inline constexpr float kPlayer1Volume = 0.55F;
inline constexpr float kPlayer2Volume = 0.55F;
inline constexpr float kPlayer3Volume = 0.7F;

constexpr float PlayerVolume(uint32_t player)
{
    return player == 3 ? kPlayer3Volume : player == 2 ? kPlayer2Volume : kPlayer1Volume;
}

struct Piece
{
    uint32_t sequence;
    uint32_t session;
    uint32_t start; // The function that starts it.
    uint32_t fade;  // The fade-in that the game's call gives, in frames.

    // The variation that the call stores, or kBootVariation for a function that stores none.
    int8_t variation;

    // The piece plays in whichever course's session the player last chose: each course's session gives a version.
    bool in_every_course_session;
};

// The first piece of each sequence is the one that the game plays first. The comments give the calls that start each
// sequence, and whether a run of the game showed the start ("run") or only the code does ("reading"). Nobody found the
// call that starts 0x02: its player and fade-in are those of the first rips, with neither a run nor a reading behind
// them. The requests of 0x17 and 0x18 (5 and 9) set no session, and their session 0 is a reading. The course music
// restarts after 0x1A with a fade-in. 0x06 doesn't test the variation, and its restart differs only in that fade-in.
// clang-format off
inline constexpr Piece kPieces[] = {
    {0x02, kMenuSession, kStartOnPlayer1, 0, kBootVariation, false}, // no call found
    {0x03, kMenuSession, kStartOnPlayer1, 0, kBootVariation, false}, // 0x800C2380, request 0, run
    // 0x800C243C and 0x800C24BC, requests 1 and 10, run
    {0x04, kMenuSession, kStartOnPlayer2, 80, kBootVariation, false},
    {0x05, kMenuSession, kStartOnPlayer1, 10, kBootVariation, false}, // 0x800C2610, request 2, run

    // The race start, 0x800BF520, for 0x06 to 0x0E: run. The restart after 0x1A, 0x800BF67C: a reading, with runs of
    // patched previews that pass its arguments.
    {0x06, CourseSession(0), kStartCourseMusic, 0, kRaceStartVariation, false},
    {0x07, CourseSession(1), kStartCourseMusic, 0, kRaceStartVariation, false},
    {0x07, CourseSession(1), kStartCourseMusic, kRestartFade, kRestartVariation, false},
    {0x08, CourseSession(2), kStartCourseMusic, 0, kRaceStartVariation, false},
    {0x08, CourseSession(2), kStartCourseMusic, kRestartFade, kRestartVariation, false},
    {0x09, CourseSession(3), kStartCourseMusic, 0, kRaceStartVariation, false},
    {0x09, CourseSession(3), kStartCourseMusic, kRestartFade, kRestartVariation, false},
    {0x0A, CourseSession(4), kStartCourseMusic, 0, kRaceStartVariation, false},
    {0x0A, CourseSession(4), kStartCourseMusic, kRestartFade, kRestartVariation, false},
    {0x0B, CourseSession(5), kStartCourseMusic, 0, kRaceStartVariation, false},
    {0x0B, CourseSession(5), kStartCourseMusic, kRestartFade, kRestartVariation, false},
    {0x0C, CourseSession(6), kStartCourseMusic, 0, kRaceStartVariation, false},
    {0x0C, CourseSession(6), kStartCourseMusic, kRestartFade, kRestartVariation, false},
    {0x0D, CourseSession(7), kStartCourseMusic, 0, kRaceStartVariation, false},
    {0x0D, CourseSession(7), kStartCourseMusic, kRestartFade, kRestartVariation, false},
    {0x0E, CourseSession(8), kStartCourseMusic, 0, kRaceStartVariation, false},
    {0x0E, CourseSession(8), kStartCourseMusic, kRestartFade, kRestartVariation, false},

    // The result jingles of request 6 (0x0F to 0x12, 0x14, 0x15 and 0x1B), from the timer at 0x800BF3CC: reading.
    {0x0F, kFirstRaceSession, kStartOnPlayer3, 10, kBootVariation, true},
    {0x10, kFirstRaceSession, kStartOnPlayer3, 10, kBootVariation, true},
    {0x11, kFirstRaceSession, kStartOnPlayer3, 10, kBootVariation, true},
    {0x12, kFirstRaceSession, kStartOnPlayer3, 10, kBootVariation, true},
    {0x13, kFirstRaceSession, kStartOnPlayer3, 0, kBootVariation, true}, // 0x800C30E0, request 4, run
    {0x14, kFirstRaceSession, kStartOnPlayer3, 10, kBootVariation, true},
    {0x15, kFirstRaceSession, kStartOnPlayer3, 10, kBootVariation, true},
    // 0x800C2640 and 0x800C2E74, requests 3 and 12, run
    {0x16, kFirstRaceSession, kStartOnPlayer1, 40, kBootVariation, true},
    {0x17, kMenuSession, kStartOnPlayer1, 10, kBootVariation, false}, // 0x800C26F8, request 5, reading
    {0x18, kMenuSession, kStartOnPlayer2, 40, kBootVariation, false}, // 0x800C23FC, request 9, reading
    // 0x800C25F4, request 2, run in sessions 1, 5 and 8
    {0x19, CourseSession(0), kStartOnPlayer1, 10, kBootVariation, true},
    {0x1A, kFirstRaceSession, kStartOnPlayer3, 0, kBootVariation, true}, // 0x800C3A48 and 0x800C3AA8, reading
    {0x1B, kFirstRaceSession, kStartOnPlayer3, 10, kBootVariation, true},
    {0x1C, kEndingSession, kStartOnPlayer1, 20, kBootVariation, false}, // 0x800C4874, reading

    // 0x800C417C to 0x800C47CC for 0x1D to 0x20: reading.
    {0x1D, kEndingSession, kStartOnPlayer3, 0, kBootVariation, false},
    {0x1E, kEndingSession, kStartOnPlayer3, 0, kBootVariation, false},
    {0x1F, kEndingSession, kStartOnPlayer3, 0, kBootVariation, false},
    {0x20, kEndingSession, kStartOnPlayer3, 0, kBootVariation, false},
};
// clang-format on

// The session of each sequence, by its number: that of its first piece. A sequence without a piece has session 0.
constexpr std::array<uint8_t, kSequences> FirstSessions()
{
    return FirstOfEachSequence<kSequences, uint8_t>(
        kPieces, [](const Piece& piece) { return piece.sequence; },
        [](const Piece& piece) { return static_cast<uint8_t>(piece.session); });
}

// The volume of each sequence's player, by the sequence's number: that of its first piece. A sequence without a piece
// takes player 1's.
constexpr std::array<float, kSequences> FirstPlayerVolumes()
{
    return FirstOfEachSequence<kSequences, float>(
        kPieces, [](const Piece& piece) { return piece.sequence; },
        [](const Piece& piece) { return PlayerVolume(Player(piece.start)); }, kPlayer1Volume);
}

} // namespace ultralib::n64::wave_race_64
