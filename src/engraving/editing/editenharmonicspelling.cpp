/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "editenharmonicspelling.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

#include "editnote.h"
#include "navigation.h"
#include "transpose.h"

#include "../dom/chord.h"
#include "../dom/key.h"
#include "../dom/measure.h"
#include "../dom/note.h"
#include "../dom/part.h"
#include "../dom/pitchspelling.h"
#include "../dom/score.h"
#include "../dom/segment.h"
#include "../dom/select.h"
#include "../dom/staff.h"

using namespace mu::engraving;

// table of alternative spellings for one octave
// each entry is the TPC of the note
//    tab1 does not contain double sharps
//    tab2 does not contain double flats

static constexpr int tab1[24] = {
    14,  2,    // 60  C   Dbb
    21,  9,    // 61  C#  Db
    16,  4,    // 62  D   Ebb
    23, 11,    // 63  D#  Eb
    18,  6,    // 64  E   Fb
    13,  1,    // 65  F   Gbb
    20,  8,    // 66  F#  Gb
    15,  3,    // 67  G   Abb
    22, 10,    // 68  G#  Ab
    17,  5,    // 69  A   Bbb
    24, 12,    // 70  A#  Bb
    19,  7,    // 71  B   Cb
};

static constexpr int tab2[24] = {
    26, 14,    // 60  B#  C
    21,  9,    // 61  C#  Db
    28, 16,    // 62  C## D
    23, 11,    // 63  D#  Eb
    30, 18,    // 64  D## E
    25, 13,    // 65  E#  F
    20,  8,    // 66  F#  Gb
    27, 15,    // 67  F## G
    22, 10,    // 68  G#  Ab
    29, 17,    // 69  G## A
    24, 12,    // 70  A#  Bb
    31, 19,    // 71  A## B
};

static constexpr int intervalPenalty[13] = {
    0, 0, 0, 0, 0, 0, 1, 3, 1, 1, 1, 3, 3
};

static constexpr int enharmonicSpelling[15][34] = {
    {
//Ces f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        0, 0, 0, 0, 0, 0, 0, // b
        1, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1, 1, 1, // #
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//Ges f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 0, 0, 0, 0, 0, 0, // b
        0, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1, 1, 1, // #
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//Des f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 0, 0, 0, 0, 0, // b
        0, 0, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1, 1, 1, // #
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//As  f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 0, 0, 0, 0, 0, // b
        0, 0, 0, 1, 1, 1, 1,
        0, 1, 1, 1, 1, 1, 1, // #
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//Es  f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 0, 0, 0, 0, 0, // b
        0, 0, 0, 0, 1, 1, 1,
        0, 0, 1, 1, 1, 1, 1, // #
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//Bb  f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 0, 0, 0, 0, 0, // b
        0, 0, 0, 0, 0, 1, 1,
        1, 0, 0, 1, 1, 1, 1, // #     // (ws) penalty for f#
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//F   f  c  g  d  a  e  b           // extra penalty for a# b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 0, 0, 0, 0, 0, // b
        0, 0, 0, 0, 0, 0, 1,
        0, 0, 0, 0, 1, 1, 1, // #
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//C   f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 0, 0, 0, 0, 0, // b
        0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 1, 1, // #
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//G   f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 1, 0, 0, 0, 0, // b
        1, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 1, 1, // #
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//D   f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 1, 1, 0, 0, 0, // b
        1, 1, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 1, 1, // #
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//A   f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 1, 1, 1, 0, 0, // b
        1, 1, 1, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 1, 1, // #
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//E   f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 1, 1, 1, 1, 0, // b
        1, 1, 1, 1, 0, 0, 0,
        0, 0, 0, 0, 0, 1, 1, // #
        0, 0, 1, 1, 1, 1, 1 // ##
    },
    {
//H   f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 1, 1, 1, 1, 1, // b
        1, 1, 1, 1, 1, 0, 0,
        0, 0, 0, 0, 0, 1, 1, // #
        1, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//Fis f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 1, 1, 1, 1, 1, // b
        100, 1, 1, 1, 1, 1, 0,
        0, 0, 0, 0, 0, 0, 0, // #
        0, 1, 1, 1, 1, 1, 1 // ##
    },
    {
//Cis f  c  g  d  a  e  b
        1, 1, 1, 1, 1, 1,  // bb
        1, 1, 0, 0, 0, 0, 0, // b  //Fis
        100, 1, 1, 1, 1, 0, 0,
        0, 0, 0, 0, 0, 0, 0, // #
        0, 0, 1, 1, 1, 1, 1 // ##
    }
};

static constexpr int spellingIntervalPenalty(int firstTpc, int secondTpc)
{
    const int distance = firstTpc > secondTpc ? firstTpc - secondTpc : secondTpc - firstTpc;
    return distance > 12 ? 3 : intervalPenalty[distance];
}

static constexpr int penalty(int lof1, int lof2, int k, int keyWeight = 4, int intervalWeight = 1)
{
    IF_ASSERT_FAILED((k >= 0 && k < 15)) {
        return 0;
    }
    assert(lof1 >= 0 && lof1 < 34);
    assert(lof2 >= 0 && lof2 < 34);
    return (enharmonicSpelling[k][lof1] + enharmonicSpelling[k][lof2]) * keyWeight
           + spellingIntervalPenalty(lof1, lof2) * intervalWeight;
}

static std::vector<const Chord*> midiMelodicNeighbors(const Chord* chord)
{
    ChordRestNavigateOptions options;
    options.skipGrace = true;
    options.disableOverRepeats = true;

    const Measure* measure = chord->measure();
    const Measure* previousMeasure = measure->prevMeasure();
    const Fraction firstTick = previousMeasure ? previousMeasure->tick() : measure->tick();
    std::vector<const Chord*> neighbors;
    for (const ChordRest* event = Navigation::prevChordRest(chord, options);
         event && event->tick() >= firstTick; event = Navigation::prevChordRest(event, options)) {
        if (event->isChord() && event->staff()->isPitchedStaff(event->tick())) {
            neighbors.push_back(toChord(event));
        }
    }

    // An insertion can also connect to the next existing event on the same track.
    const ChordRest* next = Navigation::nextChordRest(chord, options);
    if (next && next->isChord() && next->staff()->isPitchedStaff(next->tick())) {
        neighbors.push_back(toChord(next));
    }
    return neighbors;
}

struct MidiMelodicContext {
    std::array<double, Tpc::TPC_MAX - Tpc::TPC_MIN + 1> weights {};
    int eventCount = 0;

    double intervalCost(int tpc) const
    {
        if (eventCount == 0) {
            return 0.0;
        }

        double cost = 0.0;
        for (int neighbor = Tpc::TPC_MIN; neighbor <= Tpc::TPC_MAX; ++neighbor) {
            cost += weights[neighbor - Tpc::TPC_MIN] * spellingIntervalPenalty(tpc, neighbor);
        }
        return cost / eventCount;
    }
};

static int midiSpellingPitch(const Note* note, bool concertPitch)
{
    return concertPitch ? note->pitch() : note->pitch() - note->transposition();
}

static Key midiSpellingKey(const Chord* chord, bool concertPitch)
{
    const Staff* staff = chord->staff();
    const Fraction tick = chord->tick();
    const Key concertKey = staff->concertKey(tick);
    if (concertPitch || concertKey == Key::INVALID) {
        return concertKey;
    }

    // The staff's displayed key can be in concert pitch even when spelling the written notes.
    const Part* part = staff->originPart(tick);
    Interval interval = part->instrument(tick)->transpose();
    if (interval.isZero()) {
        return concertKey;
    }
    interval.flip();
    return Transpose::transposeKey(concertKey, interval, part->preferSharpFlat());
}

static MidiMelodicContext midiMelodicContext(const Note* enteredNote, const std::vector<const Chord*>& neighbors, bool concertPitch)
{
    MidiMelodicContext context;
    const int pitch = midiSpellingPitch(enteredNote, concertPitch);
    for (const Chord* neighbor : neighbors) {
        int closestDistance = std::numeric_limits<int>::max();
        int closestCount = 0;
        for (const Note* note : neighbor->notes()) {
            const int tpc = concertPitch ? note->tpc1() : note->tpc2();
            if (!tpcIsValid(tpc)) {
                continue;
            }

            const int distance = std::abs(midiSpellingPitch(note, concertPitch) - pitch);
            if (distance < closestDistance) {
                closestDistance = distance;
                closestCount = 0;
            }
            if (distance == closestDistance) {
                ++closestCount;
            }
        }
        if (closestCount == 0) {
            continue;
        }

        // Equidistant notes share the weight of their event.
        const double weight = 1.0 / closestCount;
        for (const Note* note : neighbor->notes()) {
            const int tpc = concertPitch ? note->tpc1() : note->tpc2();
            if (tpcIsValid(tpc) && std::abs(midiSpellingPitch(note, concertPitch) - pitch) == closestDistance) {
                context.weights[tpc - Tpc::TPC_MIN] += weight;
            }
        }
        ++context.eventCount;
    }
    return context;
}

static int bestContextualTpc(int pitchClass, int current, const MidiMelodicContext& context, int key,
                             int keyWeight, int intervalWeight)
{
    current = clampEnharmonic(current, /*useDoubleSharpsFlats=*/false);
    const auto spellingCost = [&context, key, keyWeight, intervalWeight](int tpc) {
        return enharmonicSpelling[key][tpc] * keyWeight + context.intervalCost(tpc) * intervalWeight;
    };

    // The existing notes are fixed, so only intervals touching the new note can change the score.
    int best = current;
    double bestScore = spellingCost(current);
    for (const int* table : { tab1, tab2 }) {
        for (int candidate : { table[pitchClass * 2], table[pitchClass * 2 + 1] }) {
            if (candidate < Tpc::TPC_F_B || candidate > Tpc::TPC_B_S) {
                continue;
            }
            const double score = spellingCost(candidate);
            if (score < bestScore) {
                best = candidate;
                bestScore = score;
            }
        }
    }
    return best;
}

void EditEnharmonicSpelling::spellMidiMelody(Score* score, Note* note)
{
    const Chord* chord = note->chord();
    const auto neighbors = midiMelodicNeighbors(chord);
    const int keyWeight = score->style().styleI(Sid::midiMelodicKeyWeight);
    const int intervalWeight = score->style().styleI(Sid::midiMelodicIntervalWeight);
    const auto spellForMode = [&](bool concertPitch) {
        const int current = concertPitch ? note->tpc1() : note->tpc2();
        const int key = int(midiSpellingKey(chord, concertPitch)) - int(Key::MIN);
        if (key < 0 || key >= int(Key::NUM_OF)) {
            return current;
        }

        const int pitch = midiSpellingPitch(note, concertPitch);
        const int pitchClass = (pitch % PITCH_DELTA_OCTAVE + PITCH_DELTA_OCTAVE) % PITCH_DELTA_OCTAVE;
        const auto context = midiMelodicContext(note, neighbors, concertPitch);
        return bestContextualTpc(pitchClass, current, context, key, keyWeight, intervalWeight);
    };

    const int concertTpc = spellForMode(true);
    const int writtenTpc = spellForMode(false);
    if (concertTpc != note->tpc1() || writtenTpc != note->tpc2()) {
        EditNote::undoChangePitch(score, note, note->pitch(), concertTpc, writtenTpc);
    }
}

struct ChordSpellingPitch {
    int tpc;
    MidiMelodicContext context;
};

static int enharmonicClass(int tpc)
{
    return (tpc % TPC_DELTA_ENHARMONIC + TPC_DELTA_ENHARMONIC) % TPC_DELTA_ENHARMONIC;
}

static std::optional<int> chordSpellingWindow(const std::vector<ChordSpellingPitch>& pitches, Key key,
                                              int homonymPenalty, double keyInfluence)
{
    std::array<bool, TPC_DELTA_ENHARMONIC> present {};
    for (const auto& pitch : pitches) {
        present[enharmonicClass(pitch.tpc)] = true;
    }

    const double keyTarget = double(Tpc::TPC_D) + int(key) * keyInfluence;
    std::optional<std::tuple<int, double, double, int> > best;
    for (int start = Tpc::TPC_F_B; start <= Tpc::TPC_B_S; ++start) {
        if (!present[enharmonicClass(start)]) {
            continue;
        }

        int end = start;
        int homonyms = 0;
        for (int tpc = start; tpc < start + TPC_DELTA_ENHARMONIC; ++tpc) {
            if (!present[enharmonicClass(tpc)]) {
                continue;
            }
            end = tpc;
            // Notes seven TPC positions apart have the same letter name.
            if (tpc - start >= TPC_DELTA_SEMITONE && present[enharmonicClass(tpc - TPC_DELTA_SEMITONE)]) {
                ++homonyms;
            }
        }
        if (end > Tpc::TPC_B_S) {
            continue;
        }

        const int harmonicCost = end - start + homonyms * homonymPenalty;
        if (best && harmonicCost > std::get<0>(*best)) {
            continue;
        }

        double melodicCost = 0.0;
        for (const auto& pitch : pitches) {
            const int candidate = start + enharmonicClass(pitch.tpc - start);
            melodicCost += pitch.context.intervalCost(candidate);
        }

        // Resolve harmonic ties through melodic continuity, then the key signature and flats.
        const auto score = std::make_tuple(harmonicCost, melodicCost, std::abs((start + end) / 2.0 - keyTarget), start);
        if (!best || score < *best) {
            best = score;
        }
    }
    if (!best) {
        return std::nullopt;
    }
    return std::get<3>(*best);
}

void EditEnharmonicSpelling::spellMidiChord(Score* score, Chord* chord)
{
    const auto& notes = chord->notes();
    const int intervalWeight = score->style().styleI(Sid::midiMelodicIntervalWeight);
    const auto neighbors = intervalWeight != 0 ? midiMelodicNeighbors(chord) : std::vector<const Chord*> {};
    const int homonymPenalty = score->style().styleI(Sid::midiChordHomonymPenalty);
    const double keyInfluence = score->style().styleD(Sid::midiChordKeyInfluence);
    const auto findWindow = [&](bool concertPitch) -> std::optional<int> {
        const Key key = midiSpellingKey(chord, concertPitch);
        if (key == Key::INVALID) {
            return std::nullopt;
        }

        std::vector<ChordSpellingPitch> pitches;
        pitches.reserve(notes.size());
        for (const Note* note : notes) {
            pitches.push_back({ concertPitch ? note->tpc1() : note->tpc2(), midiMelodicContext(note, neighbors, concertPitch) });
        }
        return chordSpellingWindow(pitches, key, homonymPenalty, keyInfluence);
    };

    const auto concertStart = findWindow(true);
    const auto writtenStart = findWindow(false);
    if (!concertStart && !writtenStart) {
        return;
    }

    for (Note* note : notes) {
        const int concertTpc = concertStart ? *concertStart + enharmonicClass(note->tpc1() - *concertStart) : note->tpc1();
        const int writtenTpc = writtenStart ? *writtenStart + enharmonicClass(note->tpc2() - *writtenStart) : note->tpc2();
        if (concertTpc != note->tpc1() || writtenTpc != note->tpc2()) {
            EditNote::undoChangePitch(score, note, note->pitch(), concertTpc, writtenTpc);
        }
    }
}

static int computeWindow(const std::vector<Note*>& notes, int start, int end)
{
    int p   = 10000;
    int idx = -1;
    int pitch[10];
    int key[10];

    int i = start;
    int k = 0;
    while (i < end) {
        pitch[k] = notes[i]->pitch() % 12;
        Fraction tick = notes[i]->chord()->tick();
        key[k]   = int(notes[i]->staff()->key(tick)) + 7;
        if (key[k] < 0 || key[k] > 14) {
            LOGD("illegal key at tick %d: %d, window %d-%d",
                 tick.ticks(), key[k] - 7, start, end);
            return 0;
            // abort();
        }
        ++k;
        ++i;
    }

    for (; k < 10; ++k) {
        pitch[k] = pitch[k - 1];
        key[k]   = key[k - 1];
    }

    for (i = 0; i < 512; ++i) {
        int pa    = 0;
        int pb    = 0;
        int l     = pitch[0] * 2 + (i & 1);
        assert(l >= 0 && l <= static_cast<int>(sizeof(tab1) / sizeof(*tab1)));
        int lof1a = tab1[l];
        int lof1b = tab2[l];

        for (k = 1; k < 10; ++k) {
            int l1 = pitch[k] * 2 + ((i & (1 << k)) >> k);
            assert(l1 >= 0 && l1 <= static_cast<int>(sizeof(tab1) / sizeof(*tab1)));
            int lof2a = tab1[l1];
            int lof2b = tab2[l1];
            pa += penalty(lof1a, lof2a, key[k]);
            pb += penalty(lof1b, lof2b, key[k]);
            lof1a = lof2a;
            lof1b = lof2b;
        }
        if (pa < pb) {
            if (pa < p) {
                p   = pa;
                idx = i;
            }
        } else {
            if (pb < p) {
                p   = pb;
                idx = i * -1;
            }
        }
    }

    return idx;
}

static void changeAllTpcs(Note* n, int tpc1)
{
    if (!n) {
        return;
    }
    Interval v;
    Fraction tick = n->chord() ? n->chord()->tick() : Fraction(-1, 1);
    if (n->part() && n->part()->instrument(tick)) {
        v = n->staff()->transpose(tick);
        v.flip();
    }
    int tpc2 = Transpose::transposeTpc(tpc1, v, true);
    n->undoChangeProperty(Pid::TPC1, tpc1);
    n->undoChangeProperty(Pid::TPC2, tpc2);
    for (Note* tied : n->tiedNotes()) {
        tied->undoChangeProperty(Pid::TPC1, tpc1);
        tied->undoChangeProperty(Pid::TPC2, tpc2);
    }
}

static void spellNotelist(std::vector<Note*>& notes)
{
    static constexpr int WINDOW = 9;

    int n = int(notes.size());

    int start = 0;
    while (start < n) {
        int end = start + WINDOW;
        if (end > n) {
            end = n;
        }
        int opt = computeWindow(notes, start, end);
        const int* tab;
        if (opt < 0) {
            tab = tab2;
            opt *= -1;
        } else {
            tab = tab1;
        }

        if (start == 0) {
            changeAllTpcs(notes[0], tab[(notes[0]->pitch() % 12) * 2 + (opt & 1)]);
            if (n > 1) {
                changeAllTpcs(notes[1], tab[(notes[1]->pitch() % 12) * 2 + ((opt & 2) >> 1)]);
            }
            if (n > 2) {
                changeAllTpcs(notes[2], tab[(notes[2]->pitch() % 12) * 2 + ((opt & 4) >> 2)]);
            }
        }
        if ((end - start) >= 6) {
            changeAllTpcs(notes[start + 3], tab[(notes[start + 3]->pitch() % 12) * 2 + ((opt & 8) >> 3)]);
            changeAllTpcs(notes[start + 4], tab[(notes[start + 4]->pitch() % 12) * 2 + ((opt & 16) >> 4)]);
            changeAllTpcs(notes[start + 5], tab[(notes[start + 5]->pitch() % 12) * 2 + ((opt & 32) >> 5)]);
        }
        if (end == n) {
            int n1 = end - start;
            int k;
            switch (n1 - 6) {
            case 3:
                k = end - start - 3;
                changeAllTpcs(notes[end - 3], tab[(notes[end - 3]->pitch() % 12) * 2 + ((opt & (1 << k)) >> k)]);
                [[fallthrough]];
            case 2:
                k = end - start - 2;
                changeAllTpcs(notes[end - 2], tab[(notes[end - 2]->pitch() % 12) * 2 + ((opt & (1 << k)) >> k)]);
                [[fallthrough]];
            case 1:
                k = end - start - 1;
                changeAllTpcs(notes[end - 1], tab[(notes[end - 1]->pitch() % 12) * 2 + ((opt & (1 << k)) >> k)]);
            }
            break;
        }
        // advance to next window
        start += 3;
    }
}

void EditEnharmonicSpelling::spell(Score* score)
{
    IF_ASSERT_FAILED(score) {
        return;
    }

    for (staff_idx_t i = 0; i < score->nstaves(); ++i) {
        std::vector<Note*> notes;
        for (Segment* s = score->firstSegment(SegmentType::ChordRest); s; s = s->next1(SegmentType::ChordRest)) {
            track_idx_t strack = i * VOICES;
            track_idx_t etrack = strack + VOICES;
            for (track_idx_t track = strack; track < etrack; ++track) {
                EngravingItem* e = s->element(track);
                if (!e || !e->isChord()) {
                    continue;
                }

                Chord* chord = toChord(e);
                std::copy_if(chord->notes().begin(), chord->notes().end(), std::back_inserter(notes), [score](EngravingItem* chordElement) {
                    return score->selection().isNone() || chordElement->selected();
                });

                for (Chord* graceChord : chord->graceNotes()) {
                    std::copy_if(graceChord->notes().begin(), graceChord->notes().end(), std::back_inserter(notes),
                                 [score](EngravingItem* chordElement) {
                        return score->selection().isNone() || chordElement->selected();
                    });
                }
            }
        }

        spellNotelist(notes);
    }
}

void EditEnharmonicSpelling::spellWithSharpsOrFlats(Score* score, Prefer prefer)
{
    IF_ASSERT_FAILED(score) {
        return;
    }

    std::vector<Note*> notes = score->selection().noteList();
    for (Note* note : notes) {
        Interval interval = note->part()->instrument(note->chord()->tick())->transpose();
        int tpc1 = TPC_INVALID;
        int tpc2 = TPC_INVALID;
        if (note->staff()->concertPitch() || interval.isZero()) {
            // Note: using Key::C always and ignoring actual key signature. Otherwise, "respell with flats" would still use sharps
            // sometimes if they're in the key, and vice versa, which seems contrary to the intent of the command.
            tpc1 = pitch2tpc(note->pitch(), Key::C, prefer);
            interval.flip();
            tpc2 = Transpose::transposeTpc(tpc1, interval, true);
        } else {
            // Spell the transposed pitch first, then convert to concert pitch
            int writtenPitch = note->pitch() - interval.chromatic;
            tpc2 = pitch2tpc(writtenPitch, Key::C, prefer);
            tpc1 = Transpose::transposeTpc(tpc2, interval, true);
        }

        note->undoChangeProperty(Pid::TPC1, tpc1);
        note->undoChangeProperty(Pid::TPC2, tpc2);
        for (Note* tiedNote : note->tiedNotes()) {
            tiedNote->undoChangeProperty(Pid::TPC1, tpc1);
            tiedNote->undoChangeProperty(Pid::TPC2, tpc2);
        }
    }
}

static bool isEnharmonicCycleSpelling(int tpc)
{
    return tpc != Tpc::TPC_F_BB && tpc != Tpc::TPC_C_BB && tpc != Tpc::TPC_E_SS && tpc != Tpc::TPC_B_SS;
}

static int nextSingleEnharmonic(int tpc, int origin)
{
    const bool downward = origin == Tpc::TPC_C_B || origin == Tpc::TPC_C
                          || origin == Tpc::TPC_F_B || origin == Tpc::TPC_F;
    const auto order = [origin, downward](int candidate) {
        const int distance = downward ? candidate - origin : origin - candidate;
        // Keep the original direction when two alternatives need equally many accidentals.
        return std::tuple { std::abs(int(tpc2alter(candidate))), distance < 0, distance };
    };

    int first = origin;
    while (first - TPC_DELTA_ENHARMONIC >= Tpc::TPC_F_BB) {
        first -= TPC_DELTA_ENHARMONIC;
    }
    if (first < Tpc::TPC_F_BB) {
        first += TPC_DELTA_ENHARMONIC;
    }

    int firstAlternative = Tpc::TPC_INVALID;
    int next = Tpc::TPC_INVALID;
    for (int candidate = first; candidate <= Tpc::TPC_B_SS; candidate += TPC_DELTA_ENHARMONIC) {
        if (candidate == origin || !isEnharmonicCycleSpelling(candidate)) {
            continue;
        }
        if (firstAlternative == Tpc::TPC_INVALID || order(candidate) < order(firstAlternative)) {
            firstAlternative = candidate;
        }
        if ((tpc == origin || order(tpc) < order(candidate))
            && (next == Tpc::TPC_INVALID || order(candidate) < order(next))) {
            next = candidate;
        }
    }
    if (next != Tpc::TPC_INVALID) {
        return next;
    }
    return isEnharmonicCycleSpelling(origin) || firstAlternative == Tpc::TPC_INVALID ? origin : firstAlternative;
}

static int chordEnharmonicDelta(const std::vector<Note*>& notes, bool both)
{
    int bestDelta = 0;
    std::pair<int, int> bestCost { std::numeric_limits<int>::max(), 0 };
    for (int delta : { -TPC_DELTA_ENHARMONIC, TPC_DELTA_ENHARMONIC }) {
        std::pair<int, int> cost { 0, 0 };
        bool valid = true;
        for (const Note* note : notes) {
            const int candidate = note->tpc() + delta;
            if (candidate < Tpc::TPC_F_BB || candidate > Tpc::TPC_B_SS
                || !isEnharmonicCycleSpelling(candidate)
                || (both && !tpcIsValid((note->concertPitch() ? note->tpc2() : note->tpc1()) + delta))) {
                valid = false;
                break;
            }
            const int accidental = int(tpc2alter(candidate));
            cost.first += std::abs(accidental) == 2;
            cost.second += accidental * accidental;
        }
        if (valid && cost < bestCost) {
            bestDelta = delta;
            bestCost = cost;
        }
    }
    return bestDelta;
}

void EditEnharmonicSpelling::changeEnharmonicSpelling(Score* score, bool both, bool currentOnlyInTransposedPitch)
{
    IF_ASSERT_FAILED(score) {
        return;
    }

    const bool moveToNextString = both;
    const bool updateBothSpellings = both && (!currentOnlyInTransposedPitch || score->style().styleB(Sid::concertPitch));
    Selection& selection = score->selection();
    std::map<Chord*, std::vector<Note*> > groups;
    for (Note* note : selection.uniqueNotes(muse::nidx, /*tied*/ false)) {
        const Staff* staff = note->staff();
        if (note->originPart()->instrument(note->tick())->useDrumset()) {
            continue;
        }

        if (staff->isTabStaff(note->tick())) {
            int string = note->line() + (moveToNextString ? 1 : -1);
            int fret = note->originPart()->stringData(note->tick(), staff->idx())->fret(note->pitch(), string, staff);
            if (fret != -1) {
                note->undoChangeProperty(Pid::FRET, fret);
                note->undoChangeProperty(Pid::STRING, string);
            }
            continue;
        }

        groups[note->chord()].push_back(note);
    }

    std::unordered_set<const Note*> changed;
    for (const auto& group : groups) {
        const auto& notes = group.second;
        if (std::any_of(notes.begin(), notes.end(), [&changed](const Note* note) {
            return note->centOffset() != 0.0 || !tpcIsValid(note->tpc()) || changed.count(note);
        })) {
            continue;
        }

        Note* first = notes.front();
        const int current = first->tpc();
        auto& cycle = selection.enharmonicCycle(first);
        const bool continuing = cycle.last == current && cycle.both == updateBothSpellings;
        if (!continuing) {
            cycle = { current, current, updateBothSpellings };
        }

        int delta = 0;
        if (notes.size() == 1) {
            delta = nextSingleEnharmonic(current, cycle.origin) - current;
        } else if (current != cycle.origin) {
            const int toOrigin = cycle.origin - current;
            const bool canReturnToOrigin = std::all_of(notes.begin(), notes.end(), [toOrigin](const Note* note) {
                return isEnharmonicCycleSpelling(note->tpc() + toOrigin);
            });
            if (canReturnToOrigin) {
                delta = toOrigin;
            } else {
                delta = chordEnharmonicDelta(notes, updateBothSpellings);
            }
        } else {
            delta = chordEnharmonicDelta(notes, updateBothSpellings);
        }

        if (delta == 0) {
            continue;
        }

        cycle.last = current + delta;
        for (Note* note : notes) {
            const int tpc = note->tpc() + delta;
            for (Note* tied : note->tiedNotes()) {
                if (!changed.insert(tied).second) {
                    continue;
                }
                tied->undoSetTpc(tpc);
                if (updateBothSpellings || tied->staff()->part()->instrument(tied->tick())->transpose().isZero()) {
                    const int otherTpc = tied->concertPitch() ? tied->tpc2() : tied->tpc1();
                    const int transposedTpc = notes.size() > 1 ? otherTpc + delta : tied->transposeTpc(tpc);
                    if (tpcIsValid(transposedTpc)) {
                        tied->undoChangeProperty(tied->concertPitch() ? Pid::TPC2 : Pid::TPC1, transposedTpc);
                    }
                }
            }
        }
    }
}

int EditEnharmonicSpelling::bestEnharmonicFit(const std::vector<int> tpcs, Key key)
{
    int keyIndex = int(key) - int(Key::MIN);
    if (keyIndex < 0 || keyIndex >= int(Key::NUM_OF)) {
        return tpcs.front();
    }

    // Highest penalty in enharmonicSpelling available (100) + 1
    int bestPenalty = 101;
    int closestTpc = Tpc::TPC_INVALID;

    for (int tpc : tpcs) {
        if (tpc == Tpc::TPC_INVALID) {
            continue;
        }

        int lof = tpc - Tpc::TPC_MIN;
        if (lof < 0 || lof >= 34) {
            continue;
        }

        int penalty = enharmonicSpelling[keyIndex][lof];

        if (penalty < bestPenalty) {
            bestPenalty = penalty;
            closestTpc = tpc;
        }
    }

    return closestTpc;
}
