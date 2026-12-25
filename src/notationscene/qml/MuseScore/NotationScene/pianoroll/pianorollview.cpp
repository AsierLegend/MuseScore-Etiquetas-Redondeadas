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
#include "pianorollview.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include <QFont>
#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include "engraving/dom/chord.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/utils.h"
#include "engraving/types/types.h"

using namespace mu::notation;
using namespace mu::engraving;

namespace {
static constexpr int PIANO_MIN_MIDI = 21;  // A0
static constexpr int PIANO_MAX_MIDI = 108; // C8
static constexpr double GRACE_VISUAL_MS = 70.0;

// Active key bitmask for coloring keyboard highlights
static constexpr int KEY_ACTIVE_RIGHT = 1;
static constexpr int KEY_ACTIVE_LEFT  = 2;
static constexpr int KEY_ACTIVE_SEL   = 4;

static constexpr bool isBlackMidi(int midi)
{
    constexpr bool map[12] = { false, true, false, true, false, false, true, false, true, false, true, false };
    const int pc = ((midi % 12) + 12) % 12;
    return map[pc];
}

static bool isWhiteMidi(int midi)
{
    return !isBlackMidi(midi);
}

static int snapDownToWhite(int midi)
{
    while (midi > PIANO_MIN_MIDI && isBlackMidi(midi)) {
        --midi;
    }
    return std::max(PIANO_MIN_MIDI, midi);
}

static int snapUpToWhite(int midi)
{
    while (midi < PIANO_MAX_MIDI && isBlackMidi(midi)) {
        ++midi;
    }
    return std::min(PIANO_MAX_MIDI, midi);
}

static QColor mixColors(const QColor& bg, const QColor& fg, qreal opacity)
{
    const qreal t = std::clamp(opacity, 0.0, 1.0);
    return QColor(
        qRound(t * fg.red() + (1.0 - t) * bg.red()),
        qRound(t * fg.green() + (1.0 - t) * bg.green()),
        qRound(t * fg.blue() + (1.0 - t) * bg.blue())
    );
}

static QColor contrastingTextColor(const QColor& fill)
{
    const qreal lum = 0.299 * fill.red() + 0.587 * fill.green() + 0.114 * fill.blue();
    return lum > 150.0 ? QColor(18, 22, 28) : QColor(250, 251, 253);
}
} // namespace

PianoRollView::PianoRollView(QQuickItem* parent)
    : muse::uicomponents::QuickPaintedView(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
    setAcceptedMouseButtons(Qt::LeftButton);
    setFlag(ItemHasContents, true);
    setAntialiasing(true);

    m_repaintTimer.setInterval(16); // ~60 FPS
    m_repaintTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_repaintTimer, &QTimer::timeout, this, [this]() {
        if (isVisible()) {
            update();
        }
    });
}

void PianoRollView::init()
{
    if (m_initialized) {
        return;
    }
    m_initialized = true;

    context()->currentNotationChanged().onNotify(this, [this]() {
        onNotationChanged();
    });

    if (uiConfiguration()) {
        uiConfiguration()->currentThemeChanged().onNotify(this, [this]() {
            updateThemeColors();
            update();
        });
    }

    updateThemeColors();

    if (playbackController()) {
        playbackController()->isPlayingChanged().onNotify(this, [this]() {
            onPlaybackStateChanged();
        });

        playbackController()->currentPlaybackPositionChanged().onReceive(this, [this](muse::audio::secs_t posSec, muse::midi::tick_t) {
            m_anchorMs = std::max(0.0, double(posSec) * 1000.0);
            m_frameClock.restart();
            if (isVisible()) {
                update();
            }
        });
    }

    onNotationChanged();
    onPlaybackStateChanged();
}

INotationPtr PianoRollView::currentNotation() const
{
    return context() ? context()->currentNotation() : nullptr;
}

void PianoRollView::setLabelMode(int mode)
{
    const auto m = static_cast<PianoRollLabelMode>(std::clamp(mode, 0, 3));
    if (m_labelMode == m) {
        return;
    }
    m_labelMode = m;
    emit settingsChanged();
    update();
}

void PianoRollView::setShowRightHand(bool show)
{
    if (m_showRightHand == show) {
        return;
    }
    m_showRightHand = show;
    if (m_isPlaying && !m_repaintTimer.isActive()) {
        m_repaintTimer.start();
    }
    emit settingsChanged();
    update();
}

void PianoRollView::setShowLeftHand(bool show)
{
    if (m_showLeftHand == show) {
        return;
    }
    m_showLeftHand = show;
    if (m_isPlaying && !m_repaintTimer.isActive()) {
        m_repaintTimer.start();
    }
    emit settingsChanged();
    update();
}

void PianoRollView::setFull88Keys(bool full)
{
    if (m_full88Keys == full) {
        return;
    }
    m_full88Keys = full;
    computeKeyRange();
    m_lastKeyboardRect = QRectF(); // force key geometry rebuild
    emit settingsChanged();
    update();
}

void PianoRollView::setLookaheadSeconds(qreal secs)
{
    const qreal clamped = std::clamp(secs, 1.0, 5.0);
    if (qFuzzyCompare(m_lookaheadSeconds, clamped)) {
        return;
    }
    m_lookaheadSeconds = clamped;
    emit settingsChanged();
    update();
}

void PianoRollView::setHorizontalZoom(qreal zoom)
{
    const qreal clamped = std::clamp(zoom, 0.6, 2.5);
    if (qFuzzyCompare(m_horizontalZoom, clamped)) {
        return;
    }
    m_horizontalZoom = clamped;
    m_lastKeyboardRect = QRectF();
    emit settingsChanged();
    update();
}

void PianoRollView::setScrollX(qreal scrollX)
{
    const qreal maxScroll = std::max(0.0, m_totalKeyboardWidth - width());
    const qreal clamped = std::clamp(scrollX, 0.0, maxScroll);
    if (qFuzzyCompare(m_scrollX, clamped)) {
        return;
    }
    m_scrollX = clamped;
    m_lastKeyboardRect = QRectF();
    emit settingsChanged();
    update();
}

void PianoRollView::resetZoom()
{
    if (qFuzzyCompare(m_horizontalZoom, 1.0) && qFuzzyIsNull(m_scrollX)) {
        return;
    }
    m_horizontalZoom = 1.0;
    m_scrollX = 0.0;
    m_lastKeyboardRect = QRectF();
    emit settingsChanged();
    update();
}

void PianoRollView::updateThemeColors()
{
    if (!uiConfiguration()) {
        return;
    }
    const auto& themeValues = uiConfiguration()->currentTheme().values;
    auto readColor = [&themeValues](muse::ui::ThemeStyleKey key, const QColor& fallback) -> QColor {
        auto it = themeValues.find(key);
        if (it == themeValues.end()) {
            return fallback;
        }
        const QColor c(it.value().toString());
        return c.isValid() ? c : fallback;
    };

    m_bgPrimary = readColor(muse::ui::BACKGROUND_PRIMARY_COLOR, QColor(242, 243, 245));
    m_bgSecondary = readColor(muse::ui::BACKGROUND_SECONDARY_COLOR, QColor(230, 232, 236));
    m_strokeColor = readColor(muse::ui::STROKE_COLOR, QColor(180, 184, 192));
    m_fontPrimary = readColor(muse::ui::FONT_PRIMARY_COLOR, QColor(36, 38, 42));
    m_accentColor = readColor(muse::ui::ACCENT_COLOR, QColor(56, 132, 244));

    const qreal bgLum = 0.299 * m_bgPrimary.red() + 0.587 * m_bgPrimary.green() + 0.114 * m_bgPrimary.blue();
    m_isDarkTheme = (bgLum < 128.0);
    // Sober complementary teal/muted emerald tuned for both light and dark themes
    m_leftHandColor = m_isDarkTheme ? QColor(56, 178, 149) : QColor(34, 139, 126);
}

void PianoRollView::onNotationChanged()
{
    auto notation = currentNotation();
    if (!notation) {
        m_notes.clear();
        m_measureLines.clear();
        m_selectedPitches.clear();
        m_anchorMs = 0.0;
        update();
        return;
    }

    notation->notationChanged().onNotify(this, [this]() {
        rebuildScoreCache();
        update();
    }, Asyncable::Mode::SetReplace);

    notation->interaction()->selectionChanged().onNotify(this, [this]() {
        onSelectionChanged();
    }, Asyncable::Mode::SetReplace);

    rebuildScoreCache();
    onSelectionChanged();
    update();
}

void PianoRollView::onPlaybackStateChanged()
{
    const bool playing = playbackController() ? playbackController()->isPlaying() : false;
    if (m_isPlaying == playing) {
        return;
    }

    if (!playing) {
        m_anchorMs = currentDisplayMs();
        m_repaintTimer.stop();
    } else {
        m_frameClock.restart();
        m_repaintTimer.start();
    }
    m_isPlaying = playing;
    update();
}

void PianoRollView::onSelectionChanged()
{
    auto notation = currentNotation();
    if (!notation) {
        return;
    }

    m_selectedPitches.clear();
    auto selection = notation->interaction()->selection();
    if (selection && !selection->isNone()) {
        const auto notes = selection->notes();
        for (const Note* n : notes) {
            if (n) {
                m_selectedPitches.insert(n->pitch());
            }
        }

        // Static jump when playback is paused: jump the falling-notes cascade immediately
        // to the selected element's exact repeat-list time without pressing Play.
        if (!m_isPlaying) {
            int selTick = -1;
            if (!notes.empty() && notes.front()) {
                selTick = notes.front()->tick().ticks();
            } else if (selection->isRange() && selection->startMeasureBase()) {
                selTick = selection->startMeasureBase()->tick().ticks();
            } else if (!selection->elements().empty() && selection->elements().front()) {
                selTick = selection->elements().front()->tick().ticks();
            }

            if (selTick >= 0 && notation->elements()) {
                Score* score = notation->elements()->msScore();
                if (score) {
                    const RepeatList& rl = score->repeatList();
                    const int utick = rl.tick2utick(selTick);
                    m_anchorMs = std::max(0.0, rl.utick2utime(utick) * 1000.0);
                    m_frameClock.restart();
                }
            }
        }
    }

    update();
}

void PianoRollView::rebuildScoreCache()
{
    m_notes.clear();
    m_measureLines.clear();
    m_maxNoteEndMs = 0.0;
    m_totalDurationMs = 0.0;
    m_scoreUsesEnglish = 0;

    auto notation = currentNotation();
    if (!notation || !notation->elements()) {
        return;
    }
    Score* score = notation->elements()->msScore();
    if (!score || score->nstaves() == 0) {
        return;
    }

    // Detect active fork label scheme (for Auto label mode).
    for (const Staff* staff : score->staves()) {
        const StaffType* st = staff ? staff->staffType(Fraction(0, 1)) : nullptr;
        if (st && st->noteHeadScheme() == NoteHeadScheme::HEAD_PITCHNAME_ROUNDED_SQUARE) {
            m_scoreUsesEnglish = 1;
            break;
        }
    }

    const RepeatList& rl = score->repeatList();
    const staff_idx_t nStaves = score->nstaves();
    const size_t nTracks = nStaves * VOICES;

    int minPitch = PIANO_MAX_MIDI;
    int maxPitch = PIANO_MIN_MIDI;

    for (const RepeatSegment* rs : rl) {
        if (!rs) {
            continue;
        }
        const int tickOffset = rs->utick - rs->tick;
        for (const Measure* m : rs->measureList()) {
            if (!m) {
                continue;
            }
            const int mUtick = m->tick().ticks() + tickOffset;
            const double mMs = rl.utick2utime(mUtick) * 1000.0;

            PianoRollMeasureLine ml;
            ml.ms = mMs;
            ml.utick = mUtick;
            ml.measureNumber = m->no() + 1;
            m_measureLines.push_back(ml);

            for (Segment* seg = m->first(SegmentType::ChordRest); seg; seg = seg->next(SegmentType::ChordRest)) {
                const int rawTick = seg->tick().ticks();
                const int startUtick = rawTick + tickOffset;
                const double startMs = rl.utick2utime(startUtick) * 1000.0;

                for (track_idx_t tr = 0; tr < nTracks; ++tr) {
                    EngravingItem* el = seg->element(tr);
                    if (!el || !el->isChord()) {
                        continue;
                    }
                    const Chord* chord = toChord(el);
                    const staff_idx_t sIdx = tr / VOICES;
                    const bool isGrace = chord->isGrace();

                    for (const Note* note : chord->notes()) {
                        if (!note) {
                            continue;
                        }
                        // Merge tied notes into one continuous falling bar.
                        if (note->tieBack()) {
                            continue;
                        }

                        const int pitch = std::clamp(note->pitch(), PIANO_MIN_MIDI, PIANO_MAX_MIDI);
                        minPitch = std::min(minPitch, pitch);
                        maxPitch = std::max(maxPitch, pitch);

                        double noteStartMs = startMs;
                        double noteEndMs = startMs;

                        if (isGrace) {
                            noteStartMs = std::max(0.0, startMs - GRACE_VISUAL_MS);
                            noteEndMs = startMs;
                        } else {
                            int totalTicks = std::max(1, chord->actualTicks().ticks());
                            const Note* cur = note;
                            int safety = 0;
                            while (cur && cur->tieFor() && cur->tieFor()->endNote() && safety < 64) {
                                const Note* nextN = cur->tieFor()->endNote();
                                if (nextN->chord()) {
                                    totalTicks += std::max(0, nextN->chord()->actualTicks().ticks());
                                }
                                cur = nextN;
                                ++safety;
                            }
                            noteEndMs = rl.utick2utime(startUtick + totalTicks) * 1000.0;
                            if (noteEndMs <= noteStartMs + 10.0) {
                                noteEndMs = noteStartMs + 40.0;
                            }
                        }

                        PianoRollNote prn;
                        prn.startMs = noteStartMs;
                        prn.endMs = noteEndMs;
                        prn.utick = startUtick;
                        prn.rawTick = rawTick;
                        prn.pitch = pitch;
                        prn.tpc = note->tpc();
                        prn.staffIdx = sIdx;
                        prn.isBlackKey = isBlackMidi(pitch);
                        prn.isRightHand = (sIdx == 0);
                        prn.isGrace = isGrace;
                        m_notes.push_back(prn);

                        m_maxNoteEndMs = std::max(m_maxNoteEndMs, noteEndMs);
                    }
                }
            }
        }
    }

    std::sort(m_notes.begin(), m_notes.end(), [](const PianoRollNote& a, const PianoRollNote& b) {
        if (a.startMs != b.startMs) {
            return a.startMs < b.startMs;
        }
        return a.pitch < b.pitch;
    });

    std::sort(m_measureLines.begin(), m_measureLines.end(), [](const PianoRollMeasureLine& a, const PianoRollMeasureLine& b) {
        return a.ms < b.ms;
    });

    m_totalDurationMs = m_maxNoteEndMs;

    if (minPitch <= maxPitch) {
        // Add a comfortable margin of ~3 semitones and at least ~2.5 octaves for readable keys.
        int lo = std::max(PIANO_MIN_MIDI, minPitch - 3);
        int hi = std::min(PIANO_MAX_MIDI, maxPitch + 3);
        if (hi - lo < 28) {
            const int mid = (lo + hi) / 2;
            lo = std::max(PIANO_MIN_MIDI, mid - 14);
            hi = std::min(PIANO_MAX_MIDI, lo + 28);
        }
        m_autoMinMidi = snapDownToWhite(lo);
        m_autoMaxMidi = snapUpToWhite(hi);
    } else {
        m_autoMinMidi = 36; // C2
        m_autoMaxMidi = 84; // C6
    }

    computeKeyRange();
    m_lastKeyboardRect = QRectF();
}

void PianoRollView::computeKeyRange()
{
    if (m_full88Keys) {
        m_visibleMinMidi = PIANO_MIN_MIDI;
        m_visibleMaxMidi = PIANO_MAX_MIDI;
    } else {
        m_visibleMinMidi = m_autoMinMidi;
        m_visibleMaxMidi = m_autoMaxMidi;
    }
}

void PianoRollView::buildKeyGeometries(const QRectF& keyboardRect)
{
    m_keys.clear();
    m_keyRectByMidi.clear();
    m_lastKeyboardRect = keyboardRect;

    int whiteCount = 0;
    for (int m = m_visibleMinMidi; m <= m_visibleMaxMidi; ++m) {
        if (isWhiteMidi(m)) {
            ++whiteCount;
        }
    }
    if (whiteCount <= 0) {
        return;
    }

    const qreal baseWhiteW = keyboardRect.width() / qreal(whiteCount);
    const qreal whiteW = baseWhiteW * m_horizontalZoom;
    m_totalKeyboardWidth = whiteW * qreal(whiteCount);

    const qreal maxScroll = std::max(0.0, m_totalKeyboardWidth - keyboardRect.width());
    m_scrollX = std::clamp(m_scrollX, 0.0, maxScroll);

    const qreal startX = (m_totalKeyboardWidth < keyboardRect.width())
        ? (keyboardRect.width() - m_totalKeyboardWidth) * 0.5
        : -m_scrollX;

    const qreal whiteH = keyboardRect.height();
    const qreal blackW = whiteW * 0.62;
    const qreal blackH = whiteH * 0.62;

    qreal curX = keyboardRect.left() + startX;
    for (int m = m_visibleMinMidi; m <= m_visibleMaxMidi; ++m) {
        if (isWhiteMidi(m)) {
            KeyGeometry kg;
            kg.midi = m;
            kg.isBlack = false;
            kg.rect = QRectF(curX, keyboardRect.top(), whiteW, whiteH);
            m_keys.push_back(kg);
            m_keyRectByMidi[m] = kg.rect;
            curX += whiteW;
        }
    }

    // Place black keys centered on the boundary between their adjacent white keys.
    for (int m = m_visibleMinMidi; m <= m_visibleMaxMidi; ++m) {
        if (isBlackMidi(m)) {
            auto prevIt = m_keyRectByMidi.find(m - 1);
            if (prevIt == m_keyRectByMidi.end()) {
                continue;
            }
            const qreal bx = prevIt->second.right() - blackW * 0.5;
            KeyGeometry kg;
            kg.midi = m;
            kg.isBlack = true;
            kg.rect = QRectF(bx, keyboardRect.top(), blackW, blackH);
            m_keys.push_back(kg);
            m_keyRectByMidi[m] = kg.rect;
        }
    }
}

double PianoRollView::currentDisplayMs() const
{
    if (m_isPlaying && m_frameClock.isValid()) {
        return m_anchorMs + double(m_frameClock.elapsed());
    }
    return m_anchorMs;
}

bool PianoRollView::useEnglishLabels() const
{
    switch (m_labelMode) {
    case PianoRollLabelMode::Solfege:
        return false;
    case PianoRollLabelMode::English:
        return true;
    case PianoRollLabelMode::Auto:
    default:
        return m_scoreUsesEnglish == 1;
    }
}

void PianoRollView::noteLabelParts(int tpc, int pitch, QString& baseOut, QString& accOut) const
{
    const bool eng = useEnglishLabels();
    if (tpcIsValid(tpc)) {
        String baseStr;
        AccidentalVal accVal = AccidentalVal::NATURAL;
        const NoteSpellingType spelling = eng ? NoteSpellingType::STANDARD : NoteSpellingType::SOLFEGGIO;
        tpc2name(tpc, spelling, NoteCaseType::AUTO, baseStr, accVal);
        if (!baseStr.empty()) {
            baseOut = baseStr.toQString();
            if (!baseOut.isEmpty()) {
                baseOut = baseOut.left(1).toUpper() + baseOut.mid(1).toLower();
            }
            switch (accVal) {
            case AccidentalVal::FLAT2:
                accOut = QStringLiteral(u"\U0001D12B"); // 𝄫
                break;
            case AccidentalVal::FLAT:
                accOut = QStringLiteral(u"\u266D"); // ♭
                break;
            case AccidentalVal::SHARP:
                accOut = QStringLiteral(u"\u266F"); // ♯
                break;
            case AccidentalVal::SHARP2:
                accOut = QStringLiteral(u"\U0001D12A"); // 𝄪
                break;
            default:
                accOut.clear();
                break;
            }
            return;
        }
    }

    static const char* const SOLF_BASE[12] = {
        "Do", "Do", "Re", "Mi", "Mi", "Fa", "Fa", "Sol", "La", "La", "Si", "Si"
    };
    static const char* const ENG_BASE[12] = {
        "C", "C", "D", "E", "E", "F", "F", "G", "A", "A", "B", "B"
    };
    static const bool IS_SHARP[12] = {
        false, true, false, false, false, false, true, false, false, false, false, false
    };
    static const bool IS_FLAT[12] = {
        false, false, false, true, false, false, false, false, true, false, true, false
    };
    const int pc = ((pitch % 12) + 12) % 12;
    baseOut = QString::fromLatin1(eng ? ENG_BASE[pc] : SOLF_BASE[pc]);
    if (IS_SHARP[pc]) {
        accOut = QStringLiteral(u"\u266F");
    } else if (IS_FLAT[pc]) {
        accOut = QStringLiteral(u"\u266D");
    } else {
        accOut.clear();
    }
}

void PianoRollView::paint(QPainter* painter)
{
    const qreal w = width();
    const qreal h = height();
    if (w <= 4.0 || h <= 20.0) {
        return;
    }

    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::TextAntialiasing, true);

    const qreal keyboardH = std::clamp(h * 0.24, 52.0, 92.0);
    const QRectF rollRect(0.0, 0.0, w, std::max(0.0, h - keyboardH));
    const QRectF keyboardRect(0.0, rollRect.bottom(), w, keyboardH);

    if (keyboardRect != m_lastKeyboardRect || m_keys.empty()) {
        buildKeyGeometries(keyboardRect);
    }

    // Native MuseScore theme background
    painter->fillRect(rollRect, m_bgPrimary);

    const double nowMs = currentDisplayMs();
    const double lookaheadMs = m_lookaheadSeconds * 1000.0;

    std::unordered_map<int, int> activeKeys;
    paintGuides(painter, rollRect, nowMs, lookaheadMs);
    paintFallingNotes(painter, rollRect, nowMs, lookaheadMs, activeKeys);

    // Clean separator line between cascade and keyboard using theme strokeColor + subtle accent glow
    QColor hitLine = m_strokeColor;
    hitLine.setAlpha(m_isDarkTheme ? 210 : 230);
    painter->setPen(QPen(hitLine, 1.0));
    painter->drawLine(QPointF(rollRect.left(), rollRect.bottom() - 0.5),
                      QPointF(rollRect.right(), rollRect.bottom() - 0.5));

    // Include statically selected pitches when playback is paused
    if (!m_isPlaying) {
        for (int p : m_selectedPitches) {
            activeKeys[p] |= KEY_ACTIVE_SEL;
        }
    }

    paintKeyboard(painter, keyboardRect, activeKeys);
}

void PianoRollView::paintGuides(QPainter* painter, const QRectF& rollRect, double nowMs, double lookaheadMs)
{
    if (rollRect.height() <= 0.0) {
        return;
    }

    painter->save();
    painter->setClipRect(rollRect);

    // Only subtle vertical guide lines on every C (Do) for a clean view
    QColor cLine = m_strokeColor;
    cLine.setAlpha(m_isDarkTheme ? 90 : 120);

    for (int m = m_visibleMinMidi; m <= m_visibleMaxMidi; ++m) {
        if (m % 12 != 0 || isBlackMidi(m)) {
            continue;
        }
        auto it = m_keyRectByMidi.find(m);
        if (it == m_keyRectByMidi.end()) {
            continue;
        }
        const QRectF& kr = it->second;
        painter->setPen(QPen(cLine, 1.0));
        painter->drawLine(QPointF(kr.left(), rollRect.top()),
                          QPointF(kr.left(), rollRect.bottom()));
    }

    // Horizontal measure lines with discrete bar numbers using MuseScore's standard UI font & secondary color
    const double maxMs = nowMs + lookaheadMs;
    auto it = std::lower_bound(m_measureLines.begin(), m_measureLines.end(), nowMs - 200.0,
                               [](const PianoRollMeasureLine& ml, double t) { return ml.ms < t; });

    QFont barFont;
    if (uiConfiguration()) {
        barFont.setFamily(QString::fromStdString(uiConfiguration()->fontFamily()));
        barFont.setPixelSize(std::max(10, uiConfiguration()->fontSize() - 2));
    } else {
        barFont.setPixelSize(10);
    }
    painter->setFont(barFont);

    QColor barLineColor = m_strokeColor;
    barLineColor.setAlpha(m_isDarkTheme ? 95 : 135);
    QColor barTextColor = m_fontPrimary;
    barTextColor.setAlpha(155);

    for (; it != m_measureLines.end() && it->ms <= maxMs; ++it) {
        const double frac = (it->ms - nowMs) / lookaheadMs;
        if (frac < 0.0 || frac > 1.0) {
            continue;
        }
        const qreal y = rollRect.bottom() - frac * rollRect.height();
        painter->setPen(QPen(barLineColor, 1.0));
        painter->drawLine(QPointF(rollRect.left(), y), QPointF(rollRect.right(), y));

        painter->setPen(barTextColor);
        painter->drawText(QPointF(rollRect.left() + 6.0, y - 3.0), QString::number(it->measureNumber));
    }

    painter->restore();
}

void PianoRollView::paintFallingNotes(QPainter* painter, const QRectF& rollRect, double nowMs, double lookaheadMs,
                                      std::unordered_map<int, int>& activeKeysOut)
{
    if (m_notes.empty() || rollRect.height() <= 0.0) {
        return;
    }

    const double maxMs = nowMs + lookaheadMs;
    const qreal pixelsPerMs = rollRect.height() / lookaheadMs;
    const bool drawLabels = (m_labelMode != PianoRollLabelMode::Hidden);

    QFont labelFont(QStringLiteral("Poppins"));
    labelFont.setBold(true);
    QFont accFont(QStringLiteral("Leland Text"));

    // Binary search for notes that could overlap [nowMs, maxMs] (allowing long held/tied notes).
    auto it = std::lower_bound(m_notes.begin(), m_notes.end(), nowMs - 12000.0,
                               [](const PianoRollNote& n, double t) { return n.startMs < t; });

    painter->save();
    painter->setClipRect(rollRect);

    for (; it != m_notes.end() && it->startMs <= maxMs; ++it) {
        const PianoRollNote& n = *it;
        if (n.endMs < nowMs) {
            continue;
        }
        if (n.isRightHand && !m_showRightHand) {
            continue;
        }
        if (!n.isRightHand && !m_showLeftHand) {
            continue;
        }

        const bool isActive = (n.startMs <= nowMs && n.endMs >= nowMs);
        if (isActive) {
            activeKeysOut[n.pitch] |= (n.isRightHand ? KEY_ACTIVE_RIGHT : KEY_ACTIVE_LEFT);
        }

        auto krIt = m_keyRectByMidi.find(n.pitch);
        if (krIt == m_keyRectByMidi.end()) {
            continue;
        }

        const QRectF& kr = krIt->second;
        const qreal xPad = n.isBlackKey ? 0.5 : 1.0;
        const qreal barW = std::max(3.0, kr.width() - 2.0 * xPad);
        const qreal barX = kr.left() + xPad;

        const qreal yBottom = rollRect.bottom() - (n.startMs - nowMs) * pixelsPerMs;
        const qreal yTop = rollRect.bottom() - (n.endMs - nowMs) * pixelsPerMs;
        // Keep a clean 2.5 px vertical gap between repeated consecutive notes.
        const qreal barH = std::max(4.0, (yBottom - yTop) - 2.5);
        const QRectF barRect(barX, yBottom - barH, barW, barH);

        const QColor baseColor = n.isRightHand ? m_accentColor : m_leftHandColor;
        QColor fill = n.isBlackKey ? baseColor.darker(m_isDarkTheme ? 128 : 118) : baseColor;
        if (isActive) {
            fill = m_isDarkTheme ? fill.lighter(118) : mixColors(fill, Qt::white, 0.16);
        }
        if (n.isGrace) {
            fill.setAlpha(210);
        }

        QColor border = isActive ? fill.lighter(135) : fill.darker(m_isDarkTheme ? 130 : 122);
        border.setAlpha(isActive ? 235 : 165);

        const qreal radius = std::min({ 3.5, barW * 0.28, barH * 0.35 });
        painter->setPen(QPen(border, isActive ? 1.4 : 0.8));
        painter->setBrush(fill);
        painter->drawRoundedRect(barRect, radius, radius);

        if (drawLabels && barW >= 14.0 && barH >= 14.0) {
            QString baseTxt;
            QString accTxt;
            noteLabelParts(n.tpc, n.pitch, baseTxt, accTxt);

            int pxSize = std::clamp(int(std::min(barW * 0.46, 12.5)), 8, 13);
            labelFont.setPixelSize(pxSize);
            accFont.setPixelSize(std::max(pxSize + 1, 10));

            QFontMetricsF fmBase(labelFont);
            QFontMetricsF fmAcc(accFont);
            qreal baseW = fmBase.horizontalAdvance(baseTxt);
            qreal accW = accTxt.isEmpty() ? 0.0 : fmAcc.horizontalAdvance(accTxt);
            qreal gap = accTxt.isEmpty() ? 0.0 : 0.6;
            qreal totalW = baseW + gap + accW;

            if (totalW > barW - 2.0 && pxSize > 8) {
                pxSize = std::max(8, pxSize - 2);
                labelFont.setPixelSize(pxSize);
                accFont.setPixelSize(std::max(pxSize + 1, 9));
                fmBase = QFontMetricsF(labelFont);
                fmAcc = QFontMetricsF(accFont);
                baseW = fmBase.horizontalAdvance(baseTxt);
                accW = accTxt.isEmpty() ? 0.0 : fmAcc.horizontalAdvance(accTxt);
                gap = accTxt.isEmpty() ? 0.0 : 0.3;
                totalW = baseW + gap + accW;
            }

            if (totalW <= barW - 1.5) {
                painter->setPen(contrastingTextColor(fill));
                const qreal textAreaH = std::min(barRect.height(), 24.0);
                const qreal textAreaTop = std::max(barRect.top(), barRect.bottom() - textAreaH);
                const qreal startX = barRect.center().x() - totalW * 0.5;
                const qreal baseY = textAreaTop + (textAreaH + fmBase.ascent() - fmBase.descent()) * 0.5;

                painter->setFont(labelFont);
                painter->drawText(QPointF(startX, baseY), baseTxt);

                if (!accTxt.isEmpty()) {
                    painter->setFont(accFont);
                    painter->drawText(QPointF(startX + baseW + gap, baseY - 0.5), accTxt);
                }
            }
        }
    }

    painter->restore();
}

void PianoRollView::paintKeyboard(QPainter* painter, const QRectF& keyboardRect, const std::unordered_map<int, int>& activeKeys)
{
    painter->save();
    painter->setClipRect(keyboardRect);

    // Matches native PianoKeyboardView background & key bevel aesthetic
    painter->fillRect(keyboardRect, QColor(36, 36, 39));

    QFont cFont;
    if (uiConfiguration()) {
        cFont.setFamily(QString::fromStdString(uiConfiguration()->fontFamily()));
        cFont.setPixelSize(std::max(8, uiConfiguration()->fontSize() - 2));
    } else {
        cFont.setPixelSize(9);
    }

    // White keys (native Qt::white mixed with theme accentColor / left-hand teal)
    for (const KeyGeometry& kg : m_keys) {
        if (kg.isBlack) {
            continue;
        }
        const auto it = activeKeys.find(kg.midi);
        const int flags = (it != activeKeys.end()) ? it->second : 0;

        QColor fill = Qt::white;
        if (flags & KEY_ACTIVE_RIGHT) {
            fill = mixColors(Qt::white, m_accentColor, 0.78);
        } else if (flags & KEY_ACTIVE_LEFT) {
            fill = mixColors(Qt::white, m_leftHandColor, 0.76);
        } else if (flags & KEY_ACTIVE_SEL) {
            fill = mixColors(Qt::white, m_accentColor, 0.50);
        }

        painter->setPen(QPen(QColor(60, 60, 64), 0.75));
        painter->setBrush(fill);
        painter->drawRoundedRect(kg.rect.adjusted(0.0, 0.0, -0.5, -1.0), 1.5, 1.5);

        if (kg.midi % 12 == 0 && kg.rect.width() >= 15.0) {
            const int octave = (kg.midi / 12) - 1;
            painter->setFont(cFont);
            painter->setPen(flags ? contrastingTextColor(fill) : QColor(110, 114, 120));
            const QString lbl = useEnglishLabels() ? QStringLiteral("C%1").arg(octave) : QStringLiteral("Do%1").arg(octave);
            painter->drawText(kg.rect.adjusted(0.0, 0.0, 0.0, -4.0), Qt::AlignHCenter | Qt::AlignBottom, lbl);
        }
    }

    // Black keys with native two-piece subtle bevel shading (78,78,78 top / 56,56,58 bottom lip)
    const QColor blackTopBase(78, 78, 78);
    const QColor blackBottomBase(56, 56, 58);

    for (const KeyGeometry& kg : m_keys) {
        if (!kg.isBlack) {
            continue;
        }
        const auto it = activeKeys.find(kg.midi);
        const int flags = (it != activeKeys.end()) ? it->second : 0;

        QColor topFill = blackTopBase;
        QColor botFill = blackBottomBase;
        if (flags & KEY_ACTIVE_RIGHT) {
            topFill = mixColors(blackTopBase, m_accentColor, 0.88);
            botFill = mixColors(blackBottomBase, m_accentColor, 0.88);
        } else if (flags & KEY_ACTIVE_LEFT) {
            topFill = mixColors(blackTopBase, m_leftHandColor, 0.88);
            botFill = mixColors(blackBottomBase, m_leftHandColor, 0.88);
        } else if (flags & KEY_ACTIVE_SEL) {
            topFill = mixColors(blackTopBase, m_accentColor, 0.72);
            botFill = mixColors(blackBottomBase, m_accentColor, 0.72);
        }

        const qreal lipH = std::max(4.0, kg.rect.height() * 0.14);
        const QRectF topRect(kg.rect.left(), kg.rect.top(), kg.rect.width(), kg.rect.height() - lipH);
        const QRectF botRect(kg.rect.left(), topRect.bottom(), kg.rect.width(), lipH);

        painter->setPen(QPen(QColor(22, 22, 25), 0.8));
        painter->setBrush(botFill);
        painter->drawRoundedRect(kg.rect, 1.5, 1.5);

        painter->setPen(Qt::NoPen);
        painter->setBrush(topFill);
        painter->drawRoundedRect(topRect.adjusted(0.8, 0.6, -0.8, 0.0), 1.0, 1.0);
    }

    // Thin horizontal scrollbar strip when zoomed in wider than the panel
    if (m_totalKeyboardWidth > keyboardRect.width() + 1.0) {
        const qreal barH = 4.0;
        const qreal trackY = keyboardRect.bottom() - barH;
        painter->fillRect(QRectF(keyboardRect.left(), trackY, keyboardRect.width(), barH), QColor(0, 0, 0, 110));

        const qreal visibleRatio = std::clamp(keyboardRect.width() / m_totalKeyboardWidth, 0.08, 1.0);
        const qreal thumbW = keyboardRect.width() * visibleRatio;
        const qreal maxScroll = m_totalKeyboardWidth - keyboardRect.width();
        const qreal thumbX = keyboardRect.left() + (maxScroll > 0.0 ? (m_scrollX / maxScroll) * (keyboardRect.width() - thumbW) : 0.0);

        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(255, 255, 255, 165));
        painter->drawRoundedRect(QRectF(thumbX, trackY + 0.5, thumbW, barH - 1.0), 1.5, 1.5);
    }

    painter->restore();
}

void PianoRollView::seekAtPosition(const QPointF& pos)
{
    auto notation = currentNotation();
    if (!notation || !notation->elements() || !playbackController()) {
        return;
    }
    const qreal keyboardH = std::clamp(height() * 0.24, 52.0, 92.0);
    const qreal rollH = height() - keyboardH;
    if (rollH <= 1.0 || pos.y() > rollH) {
        return;
    }

    const double frac = std::clamp((rollH - pos.y()) / rollH, 0.0, 1.0);
    const double targetMs = std::max(0.0, currentDisplayMs() + (frac - 0.15) * m_lookaheadSeconds * 1000.0);

    Score* score = notation->elements()->msScore();
    if (!score) {
        return;
    }
    const RepeatList& rl = score->repeatList();
    const int utick = rl.utime2utick(targetMs / 1000.0);
    const int rawTick = rl.utick2tick(utick);

    const MeasureBeat mb = mu::engraving::findBeat(score, rawTick);
    playbackController()->seekBeat(mb.measureIndex, int(mb.beat), true);

    m_anchorMs = std::max(0.0, rl.utick2utime(utick) * 1000.0);
    m_frameClock.restart();
    update();
}

void PianoRollView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        const qreal keyboardH = std::clamp(height() * 0.24, 52.0, 92.0);
        const qreal rollH = height() - keyboardH;
        if (event->position().y() >= rollH && m_totalKeyboardWidth > width() + 1.0) {
            m_draggingScroll = true;
            m_dragStartX = event->position().x();
            m_dragStartScrollX = m_scrollX;
            event->accept();
            return;
        }
        m_draggingSeek = true;
        seekAtPosition(event->position());
        event->accept();
        return;
    }
    QuickPaintedView::mousePressEvent(event);
}

void PianoRollView::mouseMoveEvent(QMouseEvent* event)
{
    if (m_draggingScroll) {
        const qreal maxScroll = std::max(0.0, m_totalKeyboardWidth - width());
        const qreal dx = event->position().x() - m_dragStartX;
        const qreal newScroll = std::clamp(m_dragStartScrollX - dx, 0.0, maxScroll);
        if (!qFuzzyCompare(newScroll, m_scrollX)) {
            m_scrollX = newScroll;
            m_lastKeyboardRect = QRectF();
            emit settingsChanged();
            update();
        }
        event->accept();
        return;
    }
    if (m_draggingSeek) {
        seekAtPosition(event->position());
        event->accept();
        return;
    }
    QuickPaintedView::mouseMoveEvent(event);
}

void PianoRollView::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_draggingScroll) {
        m_draggingScroll = false;
        event->accept();
        return;
    }
    if (m_draggingSeek) {
        m_draggingSeek = false;
        event->accept();
        return;
    }
    QuickPaintedView::mouseReleaseEvent(event);
}

void PianoRollView::wheelEvent(QWheelEvent* event)
{
    const Qt::KeyboardModifiers mods = event->modifiers();
    const bool hasHorizDelta = (event->angleDelta().x() != 0)
        && std::abs(event->angleDelta().x()) > std::abs(event->angleDelta().y());
    const bool doScroll = mods.testFlag(Qt::ShiftModifier) || hasHorizDelta;

    if (doScroll) {
        const qreal maxScroll = std::max(0.0, m_totalKeyboardWidth - width());
        if (maxScroll > 0.0) {
            const qreal delta = (event->angleDelta().x() != 0)
                ? qreal(event->angleDelta().x())
                : qreal(event->angleDelta().y());
            const qreal newScroll = std::clamp(m_scrollX - delta * 0.6, 0.0, maxScroll);
            if (!qFuzzyCompare(newScroll, m_scrollX)) {
                m_scrollX = newScroll;
                m_lastKeyboardRect = QRectF();
                emit settingsChanged();
                update();
            }
        }
        event->accept();
        return;
    }

    // Ctrl + wheel or plain vertical wheel -> horizontal zoom anchored at cursor X
    const qreal deltaY = event->angleDelta().y();
    if (qFuzzyIsNull(deltaY)) {
        event->ignore();
        return;
    }

    const qreal oldZoom = m_horizontalZoom;
    const qreal factor = std::pow(1.12, deltaY / 120.0);
    const qreal newZoom = std::clamp(oldZoom * factor, 0.6, 2.5);
    if (!qFuzzyCompare(newZoom, oldZoom)) {
        const qreal viewW = width();
        const qreal anchorX = std::clamp(event->position().x(), 0.0, viewW);
        const qreal oldStartX = (m_totalKeyboardWidth < viewW)
            ? (viewW - m_totalKeyboardWidth) * 0.5
            : -m_scrollX;
        const qreal contentX = (anchorX - oldStartX) / oldZoom;

        m_horizontalZoom = newZoom;
        const qreal newTotalW = viewW * newZoom;
        const qreal maxScroll = std::max(0.0, newTotalW - viewW);
        m_scrollX = std::clamp(contentX * newZoom - anchorX, 0.0, maxScroll);
        m_lastKeyboardRect = QRectF();
        emit settingsChanged();
        update();
    }
    event->accept();
}
