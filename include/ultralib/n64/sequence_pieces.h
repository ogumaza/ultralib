// SPDX-License-Identifier: MIT

// The tables of a game's pieces of music. A piece is a sequence with the state that the game plays it in. A game's
// table lists each sequence's pieces with the one that the game plays first or most at the front.
//
// Header-only, with the standard library alone.

#pragma once

#include <array>
#include <cstddef>

namespace ultralib::n64
{

// A value for each sequence, by its number, from the first of `pieces` that plays the sequence. `sequence_of` gives a
// piece's sequence and `value_of` the piece's value. A sequence that no piece plays gets `missing`.
template <std::size_t kSequences, typename Value, typename Piece, std::size_t kPieces, typename SequenceOf,
          typename ValueOf>
constexpr std::array<Value, kSequences> FirstOfEachSequence(const Piece (&pieces)[kPieces], SequenceOf sequence_of,
                                                            ValueOf value_of, Value missing = Value{})
{
    std::array<Value, kSequences> values = {};
    values.fill(missing);
    std::array<bool, kSequences> seen = {};
    for (const Piece& piece : pieces)
    {
        const std::size_t sequence = sequence_of(piece);
        if (!seen[sequence])
        {
            seen[sequence] = true;
            values[sequence] = value_of(piece);
        }
    }

    return values;
}

} // namespace ultralib::n64
