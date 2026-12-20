// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import Perspicio.UI

// Indicador de rolagem fino e discreto: aparece ao rolar ou com o mouse por perto, e pode ser
// arrastado. Mesmo desenho do indicador do Vox (4 px, 8 px com o mouse, cor secundária),
// generalizado para vertical e horizontal.
Item {
    id: bar

    property bool horizontal: false
    property real position: 0           // 0 a 1
    property real size: 1               // fração visível (0 a 1)
    signal moved(real position)

    readonly property bool needed: size < 0.999
    property bool recentlyScrolled: false

    visible: needed
    onPositionChanged: { recentlyScrolled = true; hideTimer.restart() }
    Timer { id: hideTimer; interval: 1200; onTriggered: bar.recentlyScrolled = false }

    HoverHandler { id: hover }

    readonly property real length: horizontal ? width : height
    readonly property real thumbLength: Math.max(28, length * size)

    Rectangle {
        id: thumb
        readonly property real thickness: hover.hovered || drag.active ? 8 : 4
        x: bar.horizontal ? (bar.length - bar.thumbLength) * bar.position : bar.width - thickness - 3
        y: bar.horizontal ? bar.height - thickness - 3 : (bar.length - bar.thumbLength) * bar.position
        width: bar.horizontal ? bar.thumbLength : thickness
        height: bar.horizontal ? thickness : bar.thumbLength
        radius: thickness / 2
        color: Theme.subtext
        opacity: (hover.hovered || drag.active) ? 0.8 : (bar.recentlyScrolled ? 0.5 : 0)
        Behavior on opacity { NumberAnimation { duration: Theme.durationFade } }
        Behavior on width { enabled: !bar.horizontal; NumberAnimation { duration: Theme.durationPress } }
        Behavior on height { enabled: bar.horizontal; NumberAnimation { duration: Theme.durationPress } }
    }

    DragHandler {
        id: drag
        target: null
        property real start: 0
        onActiveChanged: if (active) start = bar.position
        onTranslationChanged: {
            const range = bar.length - bar.thumbLength
            if (range <= 0) return
            const d = bar.horizontal ? translation.x : translation.y
            bar.moved(Math.max(0, Math.min(1, start + d / range)))
        }
    }
    // Clique fora da alça: pula para lá
    TapHandler {
        onTapped: point => {
            const range = bar.length - bar.thumbLength
            if (range <= 0) return
            const p = bar.horizontal ? point.position.x : point.position.y
            bar.moved(Math.max(0, Math.min(1, (p - bar.thumbLength / 2) / range)))
        }
    }
}
