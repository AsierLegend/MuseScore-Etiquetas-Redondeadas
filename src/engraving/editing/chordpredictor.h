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
#pragma once

#include <cstddef>

#include "../types/fraction.h"

namespace mu::engraving {
class Score;

class ChordPredictor
{
public:
    /// Predicts native Harmony chord symbols on staff 0 for the whole score (or given tick range).
    /// Must be called inside an active UndoStack prepareChanges()/commitChanges() block.
    /// Automatically chooses Solfeggio or English spelling based on the active notehead scheme.
    static size_t predictChords(Score* score,
                                const Fraction& startTick = Fraction(-1, 1),
                                const Fraction& endTick = Fraction(-1, 1));

    /// Removes all Harmony chord symbols on staff 0 in the whole score (or given tick range)
    /// using Score::undoRemoveElement().
    static size_t clearChords(Score* score,
                              const Fraction& startTick = Fraction(-1, 1),
                              const Fraction& endTick = Fraction(-1, 1));
};
}
