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

namespace mu::notation {
struct PianoRollNote {
    double startMs = 0.0;
    double endMs = 0.0;
    int utick = 0;
    int rawTick = 0;
    int pitch = 60;
    int tpc = 14;
    std::size_t staffIdx = 0;
    bool isBlackKey = false;
    bool isRightHand = true;
    bool isGrace = false;
};

struct PianoRollMeasureLine {
    double ms = 0.0;
    int utick = 0;
    int measureNumber = 1;
};

enum class PianoRollLabelMode : int {
    Auto = 0,
    Solfege = 1,
    English = 2,
    Hidden = 3
};
}
