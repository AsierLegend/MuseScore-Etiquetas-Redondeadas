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
import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents
import MuseScore.NotationScene

ColumnLayout {
    id: root

    property var navigationSection: null
    property int contentNavigationPanelOrderStart: 0

    spacing: 0

    Component.onCompleted: {
        pianoRollView.init()
    }

    // Native MuseScore toolbar reacting dynamically to ui.theme (light & dark).
    // Uses Flow + clip: true + compact buttons (minWidth: 0) so controls never overflow
    // when docked side-by-side with the score.
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(38, toolbarFlow.height + 12)
        Layout.minimumHeight: 38
        color: ui.theme.backgroundSecondaryColor
        clip: true

        SeparatorLine {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
        }

        Flow {
            id: toolbarFlow
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.topMargin: 6
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 6

            // Label mode selector using native compact FlatButtons
            Row {
                spacing: 3

                Repeater {
                    model: [
                        { label: "Auto", mode: 0 },
                        { label: "Solfeo", mode: 1 },
                        { label: "Inglés", mode: 2 },
                        { label: "Ocultar", mode: 3 }
                    ]

                    delegate: FlatButton {
                        text: modelData.label
                        height: 26
                        isNarrow: true
                        minWidth: 0
                        margins: 8
                        accentButton: pianoRollView.labelMode === modelData.mode
                        transparent: pianoRollView.labelMode !== modelData.mode
                        onClicked: pianoRollView.labelMode = modelData.mode
                    }
                }
            }

            Rectangle {
                width: 1
                height: 20
                color: ui.theme.strokeColor
            }

            // Left / Right hand toggles (matching keyboard left-to-right order)
            Row {
                spacing: 3

                FlatButton {
                    text: "Izq."
                    height: 26
                    isNarrow: true
                    minWidth: 0
                    margins: 8
                    normalColor: pianoRollView.showLeftHand ? "#2a9d8f" : ui.theme.buttonColor
                    onClicked: pianoRollView.showLeftHand = !pianoRollView.showLeftHand
                }

                FlatButton {
                    text: "Der."
                    height: 26
                    isNarrow: true
                    minWidth: 0
                    margins: 8
                    accentButton: pianoRollView.showRightHand
                    onClicked: pianoRollView.showRightHand = !pianoRollView.showRightHand
                }
            }

            Rectangle {
                width: 1
                height: 20
                color: ui.theme.strokeColor
            }

            // Range toggle (Auto / 88 keys) + Zoom reset
            Row {
                spacing: 3

                FlatButton {
                    text: pianoRollView.full88Keys ? "88 teclas" : "Auto rango"
                    height: 26
                    isNarrow: true
                    minWidth: 0
                    margins: 8
                    accentButton: pianoRollView.full88Keys
                    onClicked: pianoRollView.full88Keys = !pianoRollView.full88Keys
                }

                FlatButton {
                    visible: Math.abs(pianoRollView.horizontalZoom - 1.0) > 0.02
                    text: Math.round(pianoRollView.horizontalZoom * 100) + "%"
                    height: 26
                    isNarrow: true
                    minWidth: 0
                    margins: 8
                    transparent: true
                    onClicked: pianoRollView.resetZoom()
                }
            }

            // Lookahead / speed control kept together as one wrapping unit
            Row {
                spacing: 6
                height: 26

                StyledTextLabel {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Anticipación: " + pianoRollView.lookaheadSeconds.toFixed(1) + " s"
                    font: ui.theme.bodyFont
                    opacity: 0.78
                }

                StyledSlider {
                    id: lookaheadSlider
                    anchors.verticalCenter: parent.verticalCenter
                    width: 100
                    from: 1.0
                    to: 5.0
                    stepSize: 0.2
                    value: pianoRollView.lookaheadSeconds
                    onMoved: pianoRollView.lookaheadSeconds = value
                }
            }
        }
    }

    PianoRollView {
        id: pianoRollView
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
    }
}
