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
#include <iterator>
#include <limits>
#include <map>
#include <unordered_set>
#include <vector>

#include "editnote.h"
#include "navigation.h"
#include "transpose.h"

#include "../dom/chord.h"
#include "../dom/key.h"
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

static constexpr int penalty(int lof1, int lof2, int k, int keyWeight = 4, int intervalWeight = 1)
{
    IF_ASSERT_FAILED((k >= 0 && k < 15)) {
        return 0;
    }
    assert(lof1 >= 0 && lof1 < 34);
    assert(lof2 >= 0 && lof2 < 34);
    int penalty = (enharmonicSpelling[k][lof1] + enharmonicSpelling[k][lof2]) * keyWeight;
    int distance = lof2 > lof1 ? lof2 - lof1 : lof1 - lof2;
    if (distance > 12) {
        penalty += 3 * intervalWeight;
    } else {
        penalty += intervalPenalty[distance] * intervalWeight;
    }
    return penalty;
}

static int bestContextualTpc(int pitchClass, int current, int previous, int next, int key,
                             int keyWeight = 4, int intervalWeight = 1)
{
    const auto supported = [](int tpc) {
        return tpc >= 0 && tpc < int(std::size(enharmonicSpelling[0]));
    };
    if (!supported(current) || (!supported(previous) && !supported(next))) {
        return current;
    }

    const auto transitionPenalty = [key, keyWeight, intervalWeight, supported](int neighbor, int candidate) {
        return supported(neighbor) ? penalty(neighbor, candidate, key, keyWeight, intervalWeight) : 0;
    };

    // The existing notes are fixed, so only intervals touching the new note can change the score.
    int best = current;
    int bestScore = transitionPenalty(previous, current) + transitionPenalty(next, current);
    for (const int* table : { tab1, tab2 }) {
        for (int candidate : { table[pitchClass * 2], table[pitchClass * 2 + 1] }) {
            const int score = transitionPenalty(previous, candidate) + transitionPenalty(next, candidate);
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
    const Staff* staff = chord->staff();
    const int key = int(staff->concertKey(chord->tick())) - int(Key::MIN);
    if (key < 0 || key >= int(Key::NUM_OF)) {
        return;
    }

    const auto melodyTpc = [](const ChordRest* neighbor) {
        if (!neighbor || !neighbor->isChord()) {
            return int(Tpc::TPC_INVALID);
        }
        const auto& notes = toChord(neighbor)->notes();
        if (notes.empty()) {
            return int(Tpc::TPC_INVALID);
        }
        const int spelling = notes.front()->tpc1();
        return std::all_of(notes.begin(), notes.end(), [spelling](const Note* other) {
            return other->tpc1() == spelling;
        }) ? spelling : int(Tpc::TPC_INVALID);
    };

    ChordRestNavigateOptions options;
    options.skipGrace = true;
    options.disableOverRepeats = true;
    const int previous = melodyTpc(Navigation::prevChordRest(chord, options));
    const int next = melodyTpc(Navigation::nextChordRest(chord, options));
    const int tpc = bestContextualTpc(note->pitch() % 12, note->tpc1(), previous, next, key,
                                     score->style().styleI(Sid::midiMelodicKeyWeight),
                                     score->style().styleI(Sid::midiMelodicIntervalWeight));
    if (tpc != note->tpc1()) {
        Interval interval = staff->transpose(chord->tick());
        interval.flip();
        EditNote::undoChangePitch(score, note, note->pitch(), tpc, Transpose::transposeTpc(tpc, interval, true));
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

static int nextSingleEnharmonic(int tpc, int origin)
{
    const bool downward = origin == Tpc::TPC_C_B || origin == Tpc::TPC_C
                          || origin == Tpc::TPC_F_B || origin == Tpc::TPC_F;
    const int delta = downward ? TPC_DELTA_ENHARMONIC : -TPC_DELTA_ENHARMONIC;
    const int candidate = tpc + delta;
    if (candidate >= Tpc::TPC_F_BB && candidate <= Tpc::TPC_B_SS) {
        return candidate;
    }

    int wrapped = tpc;
    while (wrapped - delta >= Tpc::TPC_F_BB && wrapped - delta <= Tpc::TPC_B_SS) {
        wrapped -= delta;
    }
    return wrapped;
}

static int chordEnharmonicDelta(const std::vector<Note*>& notes, bool both)
{
    int bestDelta = 0;
    int bestCost = std::numeric_limits<int>::max();
    for (int delta : { -TPC_DELTA_ENHARMONIC, TPC_DELTA_ENHARMONIC }) {
        int cost = 0;
        bool valid = true;
        for (const Note* note : notes) {
            const int candidate = note->tpc() + delta;
            if (candidate < Tpc::TPC_F_BB || candidate > Tpc::TPC_B_SS
                || (both && !tpcIsValid((note->concertPitch() ? note->tpc2() : note->tpc1()) + delta))) {
                valid = false;
                break;
            }
            const int accidental = int(tpc2alter(candidate));
            cost += accidental * accidental;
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
            delta = cycle.origin - current;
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
