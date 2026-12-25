/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "chordpredictor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <vector>

#include "../dom/chord.h"
#include "../dom/factory.h"
#include "../dom/harmony.h"
#include "../dom/measure.h"
#include "../dom/note.h"
#include "../dom/pitchspelling.h"
#include "../dom/score.h"
#include "../dom/segment.h"
#include "../dom/staff.h"
#include "../dom/stafftype.h"
#include "../types/constants.h"
#include "../types/types.h"

namespace mu::engraving {
namespace {
struct ChordTemplate {
    const char16_t* suffix = u"";
    int intervals[4] = { 0, -1, -1, -1 };
    int count = 0;
    double parsimonyPenalty = 0.0;
};

static constexpr ChordTemplate CHORD_TEMPLATES[] = {
    { u"",     { 0, 4, 7, -1 }, 3, 0.00 }, // Major
    { u"m",    { 0, 3, 7, -1 }, 3, 0.00 }, // Minor
    { u"dim",  { 0, 3, 6, -1 }, 3, 0.25 }, // Diminished
    { u"aug",  { 0, 4, 8, -1 }, 3, 0.35 }, // Augmented
    { u"sus2", { 0, 2, 7, -1 }, 3, 0.65 }, // Suspended 2nd
    { u"sus4", { 0, 5, 7, -1 }, 3, 0.50 }, // Suspended 4th
    { u"7",    { 0, 4, 7, 10 }, 4, 0.16 }, // Dominant 7th
    { u"maj7", { 0, 4, 7, 11 }, 4, 0.20 }, // Major 7th
    { u"m7",   { 0, 3, 7, 10 }, 4, 0.18 }, // Minor 7th
    { u"m7b5", { 0, 3, 6, 10 }, 4, 0.32 }, // Half-diminished 7th
    { u"dim7", { 0, 3, 6, 9  }, 4, 0.32 }, // Diminished 7th
    { u"6",    { 0, 4, 7, 9  }, 4, 0.30 }, // Major 6th
};

static constexpr size_t NUM_TEMPLATES = sizeof(CHORD_TEMPLATES) / sizeof(CHORD_TEMPLATES[0]);

struct NoteSpan {
    int startTick = 0;
    int endTick = 0;
    int pitch = 0;
    int tpc = Tpc::TPC_INVALID;
    staff_idx_t staffIdx = 0;
    bool isBassStaff = false;
};

struct AnalysisWindow {
    Measure* measure = nullptr;
    Fraction startTick;
    Fraction endTick;
    bool isMeasureStart = false;
};

struct DetectedChord {
    int rootPc = -1;
    int templateIdx = -1;
    int rootTpc = Tpc::TPC_INVALID;
    int bassTpc = Tpc::TPC_INVALID;
    int anchorTick = -1;
    double score = -1e9;
    bool valid = false;
};

static int mod12(int x)
{
    int r = x % 12;
    return r < 0 ? r + 12 : r;
}

static int preferredTpcForPitchClass(int pc, Key key, const std::array<std::array<double, 35>, 12>& tpcWeights)
{
    static constexpr int FLAT_TPC[12] = {
        Tpc::TPC_C, Tpc::TPC_D_B, Tpc::TPC_D, Tpc::TPC_E_B, Tpc::TPC_E, Tpc::TPC_F,
        Tpc::TPC_G_B, Tpc::TPC_G, Tpc::TPC_A_B, Tpc::TPC_A, Tpc::TPC_B_B, Tpc::TPC_B
    };
    static constexpr int SHARP_TPC[12] = {
        Tpc::TPC_C, Tpc::TPC_C_S, Tpc::TPC_D, Tpc::TPC_D_S, Tpc::TPC_E, Tpc::TPC_F,
        Tpc::TPC_F_S, Tpc::TPC_G, Tpc::TPC_G_S, Tpc::TPC_A, Tpc::TPC_A_S, Tpc::TPC_B
    };
    static constexpr int NEUTRAL_TPC[12] = {
        Tpc::TPC_C, Tpc::TPC_C_S, Tpc::TPC_D, Tpc::TPC_E_B, Tpc::TPC_E, Tpc::TPC_F,
        Tpc::TPC_F_S, Tpc::TPC_G, Tpc::TPC_A_B, Tpc::TPC_A, Tpc::TPC_B_B, Tpc::TPC_B
    };

    const int p = mod12(pc);
    const int k = (key == Key::INVALID) ? 0 : int(key);
    if (k < 0) {
        return FLAT_TPC[p];
    }
    if (k > 0) {
        return SHARP_TPC[p];
    }

    // In C major / A minor, prefer the most strongly represented real TPC in the window.
    int bestTpc = NEUTRAL_TPC[p];
    double bestW = 0.0;
    for (int i = 0; i < 35; ++i) {
        const int candTpc = i + Tpc::TPC_MIN;
        if (tpcWeights[p][i] > bestW && tpcIsValid(candTpc)) {
            bestW = tpcWeights[p][i];
            bestTpc = candTpc;
        }
    }
    return bestTpc;
}

static bool containsPitchClass(const ChordTemplate& tmpl, int rootPc, int targetPc)
{
    const int rel = mod12(targetPc - rootPc);
    for (int i = 0; i < tmpl.count; ++i) {
        if (tmpl.intervals[i] == rel) {
            return true;
        }
    }
    return false;
}

static NoteSpellingType detectTargetSpelling(const Score* score)
{
    if (!score) {
        return NoteSpellingType::SOLFEGGIO;
    }
    for (const Staff* staff : score->staves()) {
        const StaffType* st = staff ? staff->staffType(Fraction(0, 1)) : nullptr;
        if (st && st->noteHeadScheme() == NoteHeadScheme::HEAD_PITCHNAME_ROUNDED_SQUARE) {
            return NoteSpellingType::STANDARD;
        }
    }
    return NoteSpellingType::SOLFEGGIO;
}

static std::vector<AnalysisWindow> buildWindows(Measure* m)
{
    std::vector<AnalysisWindow> out;
    if (!m) {
        return out;
    }

    const Fraction mStart = m->tick();
    const Fraction mLen = m->ticks();
    if (mLen <= Fraction(0, 1)) {
        return out;
    }

    const Fraction ts = m->timesig();
    int numWindows = 1;
    if ((ts.numerator() == 4 && ts.denominator() == 4)
        || (ts.numerator() == 2 && ts.denominator() == 2)
        || (ts.numerator() == 2 && ts.denominator() == 4)
        || (ts.numerator() == 6 && ts.denominator() == 8)
        || (ts.numerator() == 12 && ts.denominator() == 8)) {
        numWindows = 2;
    } else if (ts.numerator() == 9 && ts.denominator() == 8) {
        numWindows = 3;
    } else if (ts.numerator() >= 4 && ts.numerator() % 2 == 0) {
        numWindows = 2;
    }

    const Fraction winLen = mLen / numWindows;
    for (int i = 0; i < numWindows; ++i) {
        AnalysisWindow w;
        w.measure = m;
        w.startTick = mStart + winLen * i;
        w.endTick = (i == numWindows - 1) ? (mStart + mLen) : (mStart + winLen * (i + 1));
        w.isMeasureStart = (i == 0);
        out.push_back(w);
    }
    return out;
}

struct WindowStats {
    DetectedChord chord;
    int distinctPcs = 0;
    double totalWeight = 0.0;
    double matchedWeight = 0.0;
    double nonChordRatio = 1.0;
    int strongBassPitch = std::numeric_limits<int>::max();
    int strongBassTpc = Tpc::TPC_INVALID;
    int anyBassPitch = std::numeric_limits<int>::max();
    int anyBassTpc = Tpc::TPC_INVALID;
    bool bassIsInherited = false;
    double carriedBassOutWeight = 0.0;
    std::array<std::array<double, 35>, 12> tpcWeights {};
};

static WindowStats analyzeSpanWindow(const std::vector<NoteSpan>& spans,
                                     int wStart, int wEnd, bool isMeasureStart,
                                     const Staff* topStaff,
                                     int carriedBassPitch, int carriedBassTpc, double carriedBassWeight,
                                     int prevRootPc, int prevTemplateIdx,
                                     bool requireThreeDistinct)
{
    WindowStats ws;
    const int wLen = std::max(1, wEnd - wStart);
    const int strongCutoff = wStart + std::max(1, wLen / 4);

    std::array<double, 12> pcWeight {};
    std::array<double, 12> bassPcWeight {};

    for (const NoteSpan& sp : spans) {
        if (sp.startTick >= wEnd) {
            break;
        }
        if (sp.endTick <= wStart) {
            continue;
        }
        const int overlapTicks = std::min(sp.endTick, wEnd) - std::max(sp.startTick, wStart);
        if (overlapTicks <= 0) {
            continue;
        }

        double weight = double(overlapTicks) / double(Constants::DIVISION);
        const int fullDur = sp.endTick - sp.startTick;
        const bool isShortPassing = (fullDur <= Constants::DIVISION / 4) && (sp.startTick != wStart);
        if (isShortPassing) {
            weight *= 0.35;
        }
        if (sp.startTick >= wStart && sp.startTick < strongCutoff) {
            weight *= 1.35;
        }
        if (sp.isBassStaff) {
            weight *= 1.45;
        }

        const int pc = mod12(sp.pitch);
        pcWeight[pc] += weight;
        ws.totalWeight += weight;
        if (sp.isBassStaff) {
            bassPcWeight[pc] += weight;
        }

        if (tpcIsValid(sp.tpc)) {
            const int ti = sp.tpc - Tpc::TPC_MIN;
            if (ti >= 0 && ti < 35) {
                ws.tpcWeights[pc][ti] += weight;
            }
        }

        if (sp.isBassStaff) {
            if (sp.pitch < ws.anyBassPitch) {
                ws.anyBassPitch = sp.pitch;
                ws.anyBassTpc = sp.tpc;
            }
            if (sp.startTick >= wStart && sp.startTick < strongCutoff && sp.pitch < ws.strongBassPitch) {
                ws.strongBassPitch = sp.pitch;
                ws.strongBassTpc = sp.tpc;
            }
        }
    }

    if (ws.totalWeight <= 0.05) {
        return ws;
    }

    for (int p = 0; p < 12; ++p) {
        if (pcWeight[p] > 0.01) {
            ++ws.distinctPcs;
        }
    }

    // Oom-pah bass carry-over: on non-initial beats where bass clef only plays mid-register chords,
    // softly inherit beat 1's bass pitch so the chord keeps its root anchored.
    int effectiveBassPitch = (ws.strongBassPitch != std::numeric_limits<int>::max()) ? ws.strongBassPitch : ws.anyBassPitch;
    int effectiveBassTpc = (ws.strongBassPitch != std::numeric_limits<int>::max()) ? ws.strongBassTpc : ws.anyBassTpc;
    const bool hasFreshLowBass = (ws.strongBassPitch != std::numeric_limits<int>::max() && ws.strongBassPitch <= 55);

    if (!isMeasureStart && carriedBassPitch >= 0
        && (effectiveBassPitch == std::numeric_limits<int>::max() || effectiveBassPitch >= carriedBassPitch + 5)
        && !hasFreshLowBass) {
        const int carryPc = mod12(carriedBassPitch);
        const double carryW = std::max(0.25, carriedBassWeight * 0.55);
        pcWeight[carryPc] += carryW;
        bassPcWeight[carryPc] += carryW;
        ws.totalWeight += carryW;
        effectiveBassPitch = carriedBassPitch;
        effectiveBassTpc = carriedBassTpc;
        ws.bassIsInherited = true;
    } else if (effectiveBassPitch != std::numeric_limits<int>::max() && effectiveBassPitch <= 60) {
        ws.carriedBassOutWeight = bassPcWeight[mod12(effectiveBassPitch)];
    }

    // Recompute distinct pitch classes before filtering.
    int totalDistinct = 0;
    for (int p = 0; p < 12; ++p) {
        if (pcWeight[p] > 0.01) {
            ++totalDistinct;
        }
    }
    if (requireThreeDistinct && totalDistinct < 3) {
        return ws;
    }

    const int effectiveBassPc = (effectiveBassPitch != std::numeric_limits<int>::max()) ? mod12(effectiveBassPitch) : -1;
    const double avgWeight = ws.totalWeight / 3.0;

    DetectedChord best;
    double bestMatched = 0.0;
    for (int rootPc = 0; rootPc < 12; ++rootPc) {
        if (pcWeight[rootPc] <= 0.01) {
            continue;
        }
        for (size_t ti = 0; ti < NUM_TEMPLATES; ++ti) {
            const ChordTemplate& tmpl = CHORD_TEMPLATES[ti];

            double matched = 0.0;
            int distinctPresent = 0;
            for (int k = 0; k < tmpl.count; ++k) {
                const int tonePc = mod12(rootPc + tmpl.intervals[k]);
                if (pcWeight[tonePc] > 0.01) {
                    matched += pcWeight[tonePc];
                    ++distinctPresent;
                }
            }

            // Require at least 3 distinct chord tones so bare octaves / single notes / fifths
            // never invent fake chords (like Resus2 / Dosus2).
            if (distinctPresent < 3) {
                continue;
            }
            if (tmpl.count == 4) {
                const int extPc = mod12(rootPc + tmpl.intervals[3]);
                if (pcWeight[extPc] <= 0.08 * ws.totalWeight) {
                    continue;
                }
            }

            const double nonChord = ws.totalWeight - matched;
            double sc = matched - 0.85 * nonChord - tmpl.parsimonyPenalty * avgWeight;

            if (effectiveBassPc == rootPc) {
                sc += 0.45 * avgWeight;
            } else if (effectiveBassPc >= 0 && containsPitchClass(tmpl, rootPc, effectiveBassPc)) {
                sc += 0.14 * avgWeight;
            }

            if (rootPc == prevRootPc && int(ti) == prevTemplateIdx) {
                sc += 0.22 * avgWeight;
            }

            if (sc > best.score) {
                best.score = sc;
                best.rootPc = rootPc;
                best.templateIdx = int(ti);
                best.valid = true;
                bestMatched = matched;
            }
        }
    }

    if (!best.valid) {
        return ws;
    }

    ws.matchedWeight = bestMatched;
    ws.nonChordRatio = (ws.totalWeight > 0.0) ? ((ws.totalWeight - bestMatched) / ws.totalWeight) : 1.0;

    const Key key = topStaff ? topStaff->key(Fraction::fromTicks(wStart)) : Key::C;
    best.rootTpc = preferredTpcForPitchClass(best.rootPc, key, ws.tpcWeights);

    // Anchor to earliest tick in this window where a note of the detected chord starts.
    int earliestBassOnset = std::numeric_limits<int>::max();
    int earliestAnyOnset = std::numeric_limits<int>::max();
    const ChordTemplate& bestTmpl = CHORD_TEMPLATES[best.templateIdx];
    for (const NoteSpan& sp : spans) {
        if (sp.startTick >= wEnd) {
            break;
        }
        if (sp.startTick < wStart) {
            continue;
        }
        if (!containsPitchClass(bestTmpl, best.rootPc, mod12(sp.pitch))) {
            continue;
        }
        if (sp.isBassStaff && sp.startTick < earliestBassOnset) {
            earliestBassOnset = sp.startTick;
        }
        if (sp.startTick < earliestAnyOnset) {
            earliestAnyOnset = sp.startTick;
        }
    }
    if (earliestBassOnset != std::numeric_limits<int>::max()) {
        best.anchorTick = earliestBassOnset;
    } else if (earliestAnyOnset != std::numeric_limits<int>::max()) {
        best.anchorTick = earliestAnyOnset;
    } else {
        best.anchorTick = wStart;
    }

    // Decide slash bass (/Bass) on fresh strong-beat bass notes.
    best.bassTpc = Tpc::TPC_INVALID;
    const bool haveStrongFreshBass = (!ws.bassIsInherited
                                      && ws.strongBassPitch != std::numeric_limits<int>::max()
                                      && ws.strongBassTpc != Tpc::TPC_INVALID);
    if (haveStrongFreshBass) {
        const int bPc = mod12(ws.strongBassPitch);
        if (bPc != best.rootPc && containsPitchClass(bestTmpl, best.rootPc, bPc)) {
            best.bassTpc = preferredTpcForPitchClass(bPc, key, ws.tpcWeights);
        }
    }

    ws.chord = best;
    return ws;
}

static std::vector<NoteSpan> collectNoteSpans(const Score* score, int rangeStartTick, int rangeEndTick)
{
    std::vector<NoteSpan> spans;
    if (!score) {
        return spans;
    }

    const staff_idx_t nStaves = score->nstaves();
    const bool hasMultipleStaves = nStaves > 1;
    const int lookbackTick = std::max(0, rangeStartTick - Constants::DIVISION * 8);

    std::map<std::pair<track_idx_t, int>, size_t> activeTies;

    for (Segment* seg = score->firstSegment(SegmentType::ChordRest); seg; seg = seg->next1(SegmentType::ChordRest)) {
        const int segTick = seg->tick().ticks();
        if (segTick >= rangeEndTick) {
            break;
        }
        if (segTick < lookbackTick) {
            continue;
        }

        const size_t nTracks = nStaves * VOICES;
        for (track_idx_t tr = 0; tr < nTracks; ++tr) {
            EngravingItem* el = seg->element(tr);
            if (!el || !el->isChord()) {
                continue;
            }
            const Chord* chord = toChord(el);
            const staff_idx_t sIdx = tr / VOICES;
            const bool isBassStaff = hasMultipleStaves ? (sIdx > 0) : true;
            const int durTicks = std::max(1, chord->actualTicks().ticks());
            const int endTick = segTick + durTicks;

            for (const Note* note : chord->notes()) {
                if (!note) {
                    continue;
                }
                const int pitch = note->pitch();
                const int tpc = note->tpc();
                if (!tpcIsValid(tpc) || pitch < 0) {
                    continue;
                }

                const auto key = std::make_pair(tr, pitch);
                if (note->tieBack()) {
                    auto it = activeTies.find(key);
                    if (it != activeTies.end() && spans[it->second].endTick >= segTick - 2) {
                        spans[it->second].endTick = std::max(spans[it->second].endTick, endTick);
                        continue;
                    }
                }

                NoteSpan span;
                span.startTick = segTick;
                span.endTick = endTick;
                span.pitch = pitch;
                span.tpc = tpc;
                span.staffIdx = sIdx;
                span.isBassStaff = isBassStaff;
                activeTies[key] = spans.size();
                spans.push_back(span);
            }
        }
    }

    return spans;
}

static void resolveRange(const Score* score, const Fraction& startTick, const Fraction& endTick,
                         int& outStart, int& outEnd)
{
    const Measure* firstM = score->firstMeasure();
    const Measure* lastM = score->lastMeasure();
    if (!firstM || !lastM) {
        outStart = 0;
        outEnd = 0;
        return;
    }

    const int scoreStart = firstM->tick().ticks();
    const int scoreEnd = lastM->endTick().ticks();
    outStart = (startTick >= Fraction(0, 1)) ? std::max(scoreStart, startTick.ticks()) : scoreStart;
    outEnd = (endTick >= Fraction(0, 1) && endTick > startTick) ? std::min(scoreEnd, endTick.ticks()) : scoreEnd;
}
} // namespace

size_t ChordPredictor::clearChords(Score* score, const Fraction& startTick, const Fraction& endTick)
{
    if (!score) {
        return 0;
    }

    int rangeStart = 0;
    int rangeEnd = 0;
    resolveRange(score, startTick, endTick, rangeStart, rangeEnd);
    if (rangeEnd <= rangeStart) {
        return 0;
    }

    std::vector<EngravingItem*> toRemove;
    for (Segment* seg = score->firstSegment(SegmentType::ChordRest); seg; seg = seg->next1(SegmentType::ChordRest)) {
        const int segTick = seg->tick().ticks();
        if (segTick < rangeStart) {
            continue;
        }
        if (segTick >= rangeEnd) {
            break;
        }
        for (EngravingItem* ann : seg->annotations()) {
            if (ann && ann->isHarmony() && ann->staffIdx() == 0) {
                toRemove.push_back(ann);
            }
        }
    }

    for (EngravingItem* item : toRemove) {
        score->undoRemoveElement(item);
    }
    return toRemove.size();
}

size_t ChordPredictor::predictChords(Score* score, const Fraction& startTick, const Fraction& endTick)
{
    if (!score || score->nstaves() == 0) {
        return 0;
    }

    int rangeStart = 0;
    int rangeEnd = 0;
    resolveRange(score, startTick, endTick, rangeStart, rangeEnd);
    if (rangeEnd <= rangeStart) {
        return 0;
    }

    // 1. Remove any previous Harmony elements on staff 0 in the target range inside the same undo macro.
    clearChords(score, Fraction::fromTicks(rangeStart), Fraction::fromTicks(rangeEnd));

    // 2. Match chord spelling and typography to the active notehead label scheme.
    const NoteSpellingType spelling = detectTargetSpelling(score);
    score->undoChangeStyleVal(Sid::chordSymbolSpelling, PropertyValue::fromValue(spelling));
    score->undoChangeStyleVal(Sid::chordSymbolAFontFace, PropertyValue(String(u"Poppins")));
    score->undoChangeStyleVal(Sid::chordSymbolAFontStyle, PropertyValue(int(FontStyle::Bold)));
    score->undoChangeStyleVal(Sid::chordSymbolAFontSize, PropertyValue(9.0));
    score->undoChangeStyleVal(Sid::chordSymbolAAlign, PropertyValue::fromValue(Align(AlignH::LEFT, AlignV::BASELINE)));

    // 3. Build windows for every measure in range.
    std::vector<AnalysisWindow> windows;
    for (Measure* m = score->firstMeasure(); m; m = m->nextMeasure()) {
        const int mStart = m->tick().ticks();
        const int mEnd = m->endTick().ticks();
        if (mEnd <= rangeStart) {
            continue;
        }
        if (mStart >= rangeEnd) {
            break;
        }
        std::vector<AnalysisWindow> mw = buildWindows(m);
        for (const AnalysisWindow& w : mw) {
            if (w.endTick.ticks() > rangeStart && w.startTick.ticks() < rangeEnd) {
                windows.push_back(w);
            }
        }
    }
    if (windows.empty()) {
        return 0;
    }

    // 4. Collect sounded note spans (with tie merging) across all staves.
    const std::vector<NoteSpan> spans = collectNoteSpans(score, rangeStart, rangeEnd);
    if (spans.empty()) {
        return 0;
    }

    const Staff* topStaff = score->staff(0);
    std::vector<DetectedChord> detected(windows.size());

    int carriedBassPitch = -1;
    int carriedBassTpc = Tpc::TPC_INVALID;
    double carriedBassWeight = 0.0;
    int prevRootPc = -1;
    int prevTemplateIdx = -1;

    // Group windows by measure so we can compare ONE whole-measure chord (ideal for arpeggios!)
    // against splitting into two half-measure chords (for real harmonic changes like Peacherine Rag).
    size_t wi = 0;
    while (wi < windows.size()) {
        Measure* m = windows[wi].measure;
        size_t wEndIdx = wi;
        while (wEndIdx < windows.size() && windows[wEndIdx].measure == m) {
            ++wEndIdx;
        }
        const size_t subCount = wEndIdx - wi;

        if (subCount == 1) {
            const AnalysisWindow& w = windows[wi];
            WindowStats ws = analyzeSpanWindow(spans, w.startTick.ticks(), w.endTick.ticks(), w.isMeasureStart,
                                               topStaff, carriedBassPitch, carriedBassTpc, carriedBassWeight,
                                               prevRootPc, prevTemplateIdx, true);
            if (ws.chord.valid) {
                detected[wi] = ws.chord;
                prevRootPc = ws.chord.rootPc;
                prevTemplateIdx = ws.chord.templateIdx;
                if (ws.strongBassPitch != std::numeric_limits<int>::max() && ws.strongBassPitch <= 60) {
                    carriedBassPitch = ws.strongBassPitch;
                    carriedBassTpc = ws.strongBassTpc;
                    carriedBassWeight = ws.carriedBassOutWeight;
                }
            }
            wi = wEndIdx;
            continue;
        }

        // Analyze whole measure first.
        const int mStart = windows[wi].startTick.ticks();
        const int mEnd = windows[wEndIdx - 1].endTick.ticks();
        WindowStats wholeWs = analyzeSpanWindow(spans, mStart, mEnd, true,
                                                topStaff, -1, Tpc::TPC_INVALID, 0.0,
                                                prevRootPc, prevTemplateIdx, true);

        // Analyze each sub-window in the measure.
        std::vector<WindowStats> subWs(subCount);
        int tmpBassPitch = carriedBassPitch;
        int tmpBassTpc = carriedBassTpc;
        double tmpBassWeight = carriedBassWeight;
        int tmpPrevRoot = prevRootPc;
        int tmpPrevTmpl = prevTemplateIdx;
        bool anySubIncomplete = false;
        double sumSubMatched = 0.0;
        double sumSubTotal = 0.0;

        for (size_t k = 0; k < subCount; ++k) {
            const AnalysisWindow& w = windows[wi + k];
            subWs[k] = analyzeSpanWindow(spans, w.startTick.ticks(), w.endTick.ticks(), w.isMeasureStart,
                                         topStaff, tmpBassPitch, tmpBassTpc, tmpBassWeight,
                                         tmpPrevRoot, tmpPrevTmpl, true);
            if (subWs[k].distinctPcs < 3 || !subWs[k].chord.valid) {
                anySubIncomplete = true;
            }
            if (subWs[k].chord.valid) {
                sumSubMatched += subWs[k].matchedWeight;
                tmpPrevRoot = subWs[k].chord.rootPc;
                tmpPrevTmpl = subWs[k].chord.templateIdx;
            }
            sumSubTotal += subWs[k].totalWeight;
            if (!subWs[k].bassIsInherited && subWs[k].strongBassPitch != std::numeric_limits<int>::max()
                && subWs[k].strongBassPitch <= 60) {
                tmpBassPitch = subWs[k].strongBassPitch;
                tmpBassTpc = subWs[k].strongBassTpc;
                tmpBassWeight = subWs[k].carriedBassOutWeight;
            }
        }

        // Prefer ONE whole-measure chord when the whole bar is well-explained as a single harmony
        // (arpeggiated bars like Fa, Do/Mi, Do/Sol, Rem) and splitting doesn't reveal a clearly better change.
        const bool sameSubChords = (subCount == 2 && subWs[0].chord.valid && subWs[1].chord.valid
                                    && subWs[0].chord.rootPc == subWs[1].chord.rootPc
                                    && subWs[0].chord.templateIdx == subWs[1].chord.templateIdx);
        const bool wholeFitsWell = wholeWs.chord.valid && wholeWs.nonChordRatio <= 0.30;
        const double wholeCoverage = (wholeWs.totalWeight > 0.0) ? (wholeWs.matchedWeight / wholeWs.totalWeight) : 0.0;
        const double splitCoverage = (sumSubTotal > 0.0) ? (sumSubMatched / sumSubTotal) : 0.0;
        const bool useWholeBar = wholeFitsWell
                                 && (anySubIncomplete || sameSubChords || (wholeCoverage + 0.07 >= splitCoverage));

        if (useWholeBar) {
            detected[wi] = wholeWs.chord;
            prevRootPc = wholeWs.chord.rootPc;
            prevTemplateIdx = wholeWs.chord.templateIdx;
            if (wholeWs.strongBassPitch != std::numeric_limits<int>::max() && wholeWs.strongBassPitch <= 60) {
                carriedBassPitch = wholeWs.strongBassPitch;
                carriedBassTpc = wholeWs.strongBassTpc;
                carriedBassWeight = wholeWs.carriedBassOutWeight;
            }
        } else {
            for (size_t k = 0; k < subCount; ++k) {
                if (!subWs[k].chord.valid) {
                    continue;
                }
                DetectedChord dc = subWs[k].chord;
                // Suppress alternating 5th bass on a weak beat after root-position chord with same root.
                if (k > 0 && detected[wi + k - 1].valid
                    && detected[wi + k - 1].rootPc == dc.rootPc
                    && !tpcIsValid(detected[wi + k - 1].bassTpc)
                    && tpcIsValid(dc.bassTpc)
                    && mod12(tpc2pitch(dc.bassTpc) - tpc2pitch(dc.rootTpc)) == 7) {
                    dc.bassTpc = Tpc::TPC_INVALID;
                }
                detected[wi + k] = dc;
                prevRootPc = dc.rootPc;
                prevTemplateIdx = dc.templateIdx;
            }
            carriedBassPitch = tmpBassPitch;
            carriedBassTpc = tmpBassTpc;
            carriedBassWeight = tmpBassWeight;
        }

        wi = wEndIdx;
    }

    // Second pass: suppress duplicate weak-beat root repeats after an oom-pah /5th on beat 1
    // ONLY when keeping the first beat's chord label (like Sib7/Fa on beat 1 of m.6) reads cleaner.
    for (size_t wi = 1; wi < windows.size(); ++wi) {
        if (!detected[wi].valid || !detected[wi - 1].valid) {
            continue;
        }
        if (windows[wi].measure != windows[wi - 1].measure) {
            continue;
        }
        const DetectedChord& cur = detected[wi];
        const DetectedChord& prev = detected[wi - 1];
        if (cur.rootPc == prev.rootPc && cur.templateIdx == prev.templateIdx
            && !tpcIsValid(cur.bassTpc) && tpcIsValid(prev.bassTpc)) {
            const int prevBassRel = mod12(tpc2pitch(prev.bassTpc) - tpc2pitch(prev.rootTpc));
            if (prevBassRel == 7) {
                // Keep beat 1's chord with its /5th bass (e.g. Sib7/Fa) without printing redundant Sib7 on beat 2.
                detected[wi].bassTpc = prev.bassTpc;
            }
        }
    }

    // 5. Insert native Harmony elements on staff 0 (only when chord changes from the previous window,
    // or as a courtesy reminder on beat 1 after two measures without a new symbol).
    size_t added = 0;
    int lastOutRootTpc = Tpc::TPC_INVALID;
    int lastOutTemplateIdx = -1;
    int lastOutBassTpc = Tpc::TPC_INVALID;
    int lastOutMeasureIdx = -999;
    Measure* lastSeenMeasure = nullptr;
    int currentMeasureIdx = -1;

    for (size_t wi = 0; wi < windows.size(); ++wi) {
        const AnalysisWindow& w = windows[wi];
        Measure* m = w.measure;
        if (!m) {
            continue;
        }
        if (m != lastSeenMeasure) {
            lastSeenMeasure = m;
            ++currentMeasureIdx;
        }

        const DetectedChord& dc = detected[wi];
        if (!dc.valid) {
            continue;
        }
        const bool sameChord = (dc.rootTpc == lastOutRootTpc
                                && dc.templateIdx == lastOutTemplateIdx
                                && dc.bassTpc == lastOutBassTpc);
        const bool courtesyReminder = (w.isMeasureStart && (currentMeasureIdx - lastOutMeasureIdx) >= 2);
        if (sameChord && !courtesyReminder) {
            continue;
        }

        // Attach to the exact tick where the chord actually begins (creating the ChordRest segment
        // if staff 0 has a rest or tied note there).
        const Fraction attachTick = (dc.anchorTick >= 0) ? Fraction::fromTicks(dc.anchorTick) : w.startTick;
        Segment* seg = m->getSegment(SegmentType::ChordRest, attachTick);
        if (!seg) {
            continue;
        }

        String rootStr = tpc2name(dc.rootTpc, spelling, NoteCaseType::AUTO);
        String chordText = rootStr + String(CHORD_TEMPLATES[dc.templateIdx].suffix);
        if (tpcIsValid(dc.bassTpc) && dc.bassTpc != dc.rootTpc) {
            chordText += u"/" + tpc2name(dc.bassTpc, spelling, NoteCaseType::AUTO);
        }

        Harmony* h = Factory::createHarmony(seg);
        h->setTrack(0);
        h->setHarmonyType(HarmonyType::STANDARD);
        h->setPlacement(PlacementV::ABOVE);
        h->setProperty(Pid::PLAY, false);
        h->setHarmony(chordText);
        h->setParent(seg);
        score->doUndoAddElement(h);

        lastOutRootTpc = dc.rootTpc;
        lastOutTemplateIdx = dc.templateIdx;
        lastOutBassTpc = dc.bassTpc;
        lastOutMeasureIdx = currentMeasureIdx;
        ++added;
    }

    return added;
}
} // namespace mu::engraving
