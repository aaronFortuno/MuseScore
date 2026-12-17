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

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC

import MuseScore.Playback

import "internal"

Item {
    id: root
    width: notationViewRect.width
    height: notationViewRect.height
    clip: true

    property rect notationViewRect: Qt.rect(0, 0, 0, 0)
    property alias notationViewMatrix: regionsModel.notationViewMatrix

    NotationRegionsBeingProcessedModel {
        id: regionsModel
        watchWindow: root.visible && (root.audioOpen || root.showStorage || notice.expanded) ? root.Window.window : null
        onWindowPressed: function(scenePos) {
            const hit = item => item && item.visible && item.contains(item.mapFromItem(null, scenePos.x, scenePos.y))
            if (notice.expanded && !hit(notice))
                notice.expanded = false
            if (root.showStorage && !hit(storage) && !hit(storageButton))
                root.showStorage = false
            const band = markers.itemAt(root.activeIndex)
            if (!hit(clipPanel) && !hit(band && band.markerItem))
                root.dismiss()
        }
    }

    property bool review: false
    property bool showList: false
    property bool showStorage: false
    property bool labels: false
    property string selectedCode: ""
    property bool audioOpen: false
    property bool pinned: false
    property bool selecting: false
    property int activeIndex: -1
    property int hoverIndex: -1
    readonly property var entries: regionsModel.fragments
    readonly property var pieces: review ? regionsModel.fragmentRects : []
    readonly property int chosen: entries.findIndex(entry => entry.code === selectedCode)
    readonly property var piece: {
        if (!audioOpen || chosen < 0)
            return null
        const anchored = pieces[activeIndex]
        if (anchored && anchored.row === chosen && onScreen(anchored.box))
            return anchored
        return pieces.find(p => p.row === chosen && onScreen(p.box)) || null
    }
    signal moveRequested(real dx, real dy)

    function onScreen(box) {
        return box.x < width && box.x + box.width > 0 && box.y + box.height > 0 && box.y < height
    }

    function markerX(box) {
        return Math.max(12, Math.min(width - 12, box.x + Math.min(box.width * 0.4, 6)))
    }

    function pointX(part) {
        return Math.min(width - 12, markerX(part.box) + 21 * (part.slot || 0))
    }

    function markerY(box, voice) {
        const gap = voice > 2 ? 31 : 12
        return Math.max(10, Math.min(height - 10, voice % 2 === 0 ? box.y + box.height + gap : box.y - gap))
    }

    function dismiss() {
        enterDelay.stop()
        leaveDelay.stop()
        hoverIndex = -1
        pinned = false
        audioOpen = false
        selecting = false
        selectedCode = ""
        activeIndex = -1
        clipPanel.reset()
        regionsModel.stopClip()
    }

    function openAt(index, pin) {
        const part = pieces[index]
        if (!part || !entries[part.row])
            return
        const code = entries[part.row].code
        if (!pin && (pinned || showList || showStorage || selecting))
            return
        if (pin && pinned && selectedCode === code && activeIndex === index) {
            dismiss()
            return
        }
        enterDelay.stop()
        leaveDelay.stop()
        const change = !audioOpen || selectedCode !== code
        selectedCode = code
        activeIndex = index
        pinned = pin
        selecting = false
        showStorage = false
        showList = false
        audioOpen = true
        if (change) {
            clipPanel.reset()
            regionsModel.inspectClips(code)
        }
    }

    function enterMarker(index) {
        if (pinned || showList || showStorage || selecting)
            return
        leaveDelay.stop()
        hoverIndex = index
        enterDelay.restart()
    }

    function exitMarker(index) {
        if (hoverIndex !== index)
            return
        hoverIndex = -1
        enterDelay.stop()
        if (!pinned && audioOpen)
            leaveDelay.restart()
    }

    function pinMenu() {
        leaveDelay.stop()
        enterDelay.stop()
        pinned = true
    }

    function choose(row, navigate) {
        if (row < 0 || row >= entries.length)
            return
        selectedCode = entries[row].code
        if (navigate) {
            const delta = regionsModel.canvasShift(row, Math.max(26, (width - panel.width) * 0.22), height * 0.45)
            moveRequested(delta.x, delta.y)
        }
    }

    function openFromList(row) {
        choose(row, true)
        const code = selectedCode
        Qt.callLater(function() {
            if (code !== root.selectedCode)
                return
            const index = root.pieces.findIndex(p => p.row === root.chosen && root.onScreen(p.box))
            if (index >= 0)
                root.openAt(index, true)
        })
    }

    Timer {
        id: enterDelay
        interval: 130
        onTriggered: root.openAt(root.hoverIndex, false)
    }
    Timer {
        id: leaveDelay
        interval: 330
        onTriggered: {
            if (!root.pinned && !cardHover.hovered && root.hoverIndex < 0)
                root.dismiss()
        }
    }
    Shortcut {
        sequence: "Escape"
        enabled: root.visible && root.review && (root.audioOpen || root.showList || root.showStorage || root.selecting)
        onActivated: {
            root.dismiss()
            root.showList = false
            root.showStorage = false
        }
    }

    onReviewChanged: {
        dismiss()
        showList = false
        showStorage = false
    }
    onEntriesChanged: {
        if (!selectedCode)
            return
        if (!entries.some(entry => entry.code === selectedCode))
            dismiss()
        else if (audioOpen)
            regionsModel.inspectClips(selectedCode)
    }

    component LabelText: Text {
        color: "#F6F4FC"
        font.pixelSize: 12
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }

    component ControlChip: Rectangle {
        id: chip
        property alias title: titleText.text
        property bool active: false
        signal pressStarted()
        signal pressed()
        implicitWidth: titleText.implicitWidth + 22
        implicitHeight: 28
        radius: 6
        color: chip.active ? "#7753C3" : (touch.containsMouse ? "#534975" : "#332E49")
        border.color: chip.active ? "#BEA4FF" : "#665C85"
        LabelText {
            id: titleText
            anchors.centerIn: parent
            font.weight: Font.DemiBold
        }
        MouseArea {
            id: touch
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            hoverEnabled: true
            onPressed: chip.pressStarted()
            onClicked: chip.pressed()
        }
    }

    Item {
        anchors.fill: parent
        clip: true
        visible: root.review && regionsModel.hasCantai
        Repeater {
            id: markers
            model: root.pieces
            delegate: Item {
                id: band
                readonly property alias markerItem: marker
                required property int index
                required property var modelData
                readonly property int row: modelData.row
                readonly property var entry: root.entries[row] || null
                readonly property bool chosen: row === root.chosen
                readonly property var link: entry ? regionsModel.assignments[entry.code] : null
                readonly property bool resolved: !!link
                readonly property bool outdated: !!entry && !resolved && !!regionsModel.outdated[entry.code]
                readonly property bool pill: resolved && !root.labels && width >= 64 && !(modelData.slot > 0)
                readonly property int voice: entry ? entry.voice : 1
                readonly property color ink: outdated ? "#B94E00" : entry ? entry.ink : "#7855CC"
                x: modelData.box.x
                y: modelData.box.y
                width: modelData.box.width
                height: modelData.box.height
                z: chosen ? 2 : 1
                visible: entry !== null && root.onScreen(modelData.box)
                Rectangle {
                    anchors.fill: parent
                    visible: band.chosen
                    color: Qt.rgba(band.ink.r, band.ink.g, band.ink.b, 0.13)
                    border.width: 1
                    border.color: band.ink
                    radius: 2
                }
                Rectangle {
                    height: band.chosen ? 3 : 1.5
                    width: parent.width
                    y: band.voice % 2 === 0 ? parent.height + 2 : -4
                    color: band.ink
                    opacity: band.chosen ? 1 : (band.resolved ? 0.66 : 0.25)
                }
                Item {
                    id: marker
                    objectName: "cantaiMarker" + band.index
                    x: root.pointX(band.modelData) - band.x - (band.pill ? 8 : width / 2)
                    y: root.markerY(band.modelData.box, band.voice) - band.y - height / 2
                    width: band.pill ? 50 : 20
                    height: 20
                    Accessible.role: Accessible.Button
                    Accessible.name: band.entry ? band.entry.name + ", veu " + band.voice + ", " + band.entry.span : ""
                    Accessible.onPressAction: root.openAt(band.index, true)
                    Rectangle {
                        anchors.centerIn: parent
                        width: band.pill ? 50 : band.chosen || markerHit.containsMouse ? 20 : 17
                        height: band.pill ? 19 : width
                        radius: height / 2
                        color: band.outdated ? "#FFB739" : band.resolved ? (band.chosen ? Qt.darker(band.ink, 1.24) : band.ink) : "#FAFFFFFF"
                        border.color: band.ink
                        border.width: band.resolved ? 0 : 1.7
                        LabelText {
                            anchors.centerIn: parent
                            visible: band.outdated
                            text: "!"
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            color: "#542600"
                        }
                        LabelText {
                            anchors.centerIn: parent
                            visible: band.pill
                            text: band.entry ? band.entry.code.slice(0,4).toLowerCase() + "…" : ""
                            color: "white"
                            font.pixelSize: 11
                            font.weight: Font.Bold
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            visible: !band.outdated && !band.pill && band.chosen && root.pinned
                            width: 6
                            height: 6
                            radius: 3
                            color: band.resolved ? "white" : band.ink
                        }
                    }
                    Rectangle {
                        anchors.left: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.labels && band.width > 95
                        color: "#EA29253A"
                        width: Math.min(band.width - 22, idText.implicitWidth + 14)
                        height: 18
                        radius: 4
                        LabelText {
                            id: idText
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            font.pixelSize: 11
                            text: band.entry ? "V" + band.voice + "  " + band.entry.span + "  #" + band.entry.code : ""
                        }
                    }
                    MouseArea {
                        id: markerHit
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onEntered: root.enterMarker(band.index)
                        onExited: root.exitMarker(band.index)
                        onClicked: root.openAt(band.index, true)
                    }
                }
            }
        }
    }

    Row {
        id: buttons
        anchors.right: parent.right
        anchors.rightMargin: 16
        y: 12
        spacing: 5
        visible: regionsModel.hasCantai
        ControlChip {
            title: regionsModel.manual ? "Manual" : "Auto"
            active: regionsModel.manual
            visible: root.review
            enabled: !regionsModel.rendering
            onPressed: regionsModel.manual = !regionsModel.manual
            HoverHandler { id: modeHover }
            QQC.ToolTip.visible: modeHover.hovered
            QQC.ToolTip.text: "Manual · Només sonen els WAV vinculats de Cantai, també en exportar. Auto · MuseSampler pot sintetitzar."
        }
        ControlChip {
            title: "Selecció"
            visible: root.review
            active: root.selecting
            onPressed: {
                const was = root.selecting
                root.dismiss()
                root.showList = false
                regionsModel.clearMessage()
                root.selecting = !was
            }
        }
        ControlChip {
            title: "ID"
            active: root.labels
            visible: root.review
            onPressed: root.labels = !root.labels
        }
        ControlChip {
            title: root.showList ? "Amaga la llista" : "Llista"
            visible: root.review
            onPressed: {
                root.dismiss()
                root.showList = !root.showList
            }
        }
        ControlChip {
            id: storageButton
            objectName: "cantaiStorageButton"
            title: "Àudios"
            active: root.showStorage
            visible: root.review
            onPressed: {
                root.dismiss()
                root.showList = false
                regionsModel.clearMessage()
                root.showStorage = !root.showStorage
            }
        }
        ControlChip {
            active: root.review
            title: "Cantai   " + (regionsModel.scanning || regionsModel.preparing ? "…" :
                                         Object.keys(regionsModel.assignments).length + "/" + root.entries.length)
            onPressed: {
                root.review = !root.review
                if (root.review) {
                    root.showList = root.entries.length === 0
                    regionsModel.refreshFragments()
                }
            }
        }
    }

    Rectangle {
        id: notice
        z: 15
        visible: root.review && (root.selecting || regionsModel.rendering || !!regionsModel.message || (root.audioOpen && regionsModel.clipStatus.startsWith("No s’ha")))
        anchors.right: buttons.right
        y: buttons.y + buttons.height + 5
        readonly property int waiting: regionsModel.pending.length
        property bool expanded: false
        onWaitingChanged: if (!waiting) expanded = false
        width: Math.min(root.width - 22, 385)
        readonly property real barHeight: Math.max(40, noticeText.implicitHeight + 20)
        height: barHeight + activeRow.height + (queueView.visible ? queueView.height + 5 : 0)
        radius: 8
        color: "#F229253D"
        MouseArea { anchors.fill: parent }
        LabelText {
            id: noticeText
            x: 10
            y: (notice.barHeight - height) / 2
            width: parent.width - actions.width - 22
            text: root.selecting ? "Tria la veu de l’interval en un sol pentagrama."
                                 : regionsModel.message || (regionsModel.rendering ? "Preparant la cua…" : regionsModel.clipStatus)
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        Row {
            id: actions
            y: (notice.barHeight - height) / 2
            anchors.right: parent.right
            anchors.rightMargin: 5
            spacing: 3
            Repeater {
                model: root.selecting ? 4 : 0
                delegate: ControlChip {
                    required property int index
                    title: "V" + (index + 1)
                    width: 31
                    onPressed: {
                        const code = regionsModel.selectionFragment(index + 1)
                        if (code) {
                            root.selecting = false
                            root.openFromList(root.entries.findIndex(e => e.code === code))
                        }
                    }
                }
            }
            ControlChip {
                visible: !root.selecting && regionsModel.offerNoOoh
                title: "Sense Ooh"
                active: true
                onPressed: regionsModel.retryNoOoh()
            }
            ControlChip {
                visible: !root.selecting && notice.waiting > 0
                title: "Cua · " + notice.waiting
                active: notice.expanded
                onPressed: notice.expanded = !notice.expanded
            }
            ControlChip {
                title: root.selecting ? "×" : regionsModel.rendering ? (notice.waiting ? "Atura tot" : "Atura") : "×"
                onPressed: {
                    if (root.selecting) {
                        root.selecting = false
                        return
                    }
                    if (regionsModel.rendering)
                        regionsModel.cancelRender()
                    else {
                        regionsModel.clearMessage()
                        if (regionsModel.clipStatus.startsWith("No s’ha"))
                            root.dismiss()
                    }
                }
            }
        }
        Item {
            id: activeRow
            visible: queueView.visible && regionsModel.activeJob >= 0
            x: 8
            y: notice.barHeight
            width: parent.width - 16
            height: visible ? 35 : 0
            LabelText {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - skipButton.width - 18
                text: "Ara   " + regionsModel.activeLabel
                color: "#D5C4FF"
                font.weight: Font.DemiBold
            }
            ControlChip {
                id: skipButton
                objectName: "cantaiSkipActive"
                property int pressedJob: -1
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                title: "Salta aquesta"
                onPressStarted: pressedJob = regionsModel.activeJob
                onPressed: regionsModel.skipActive(pressedJob)
            }
        }
        ListView {
            id: queueView
            objectName: "cantaiQueue"
            visible: notice.expanded && !root.selecting && notice.waiting > 0
            x: 8
            y: notice.barHeight + activeRow.height
            width: parent.width - 16
            height: Math.min(5, count) * 32
            clip: true
            model: regionsModel.pending
            QQC.ScrollBar.vertical: QQC.ScrollBar {}
            delegate: Item {
                required property string modelData
                required property int index
                width: queueView.width
                height: 32
                LabelText {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - pendingActions.width - 18
                    text: (parent.index + 1) + "   " + parent.modelData
                }
                Row {
                    id: pendingActions
                    readonly property int position: parent.index
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4
                    ControlChip {
                        visible: pendingActions.position > 0
                        title: "Fes-la primera"
                        onPressed: regionsModel.promotePending(pendingActions.position)
                    }
                    ControlChip {
                        title: "×"
                        onPressed: regionsModel.removePending(pendingActions.position)
                    }
                }
            }
        }
    }

    Rectangle {
        id: storage
        objectName: "cantaiStorage"
        visible: root.review && root.showStorage && regionsModel.hasCantai
        z: 16
        anchors.right: buttons.right
        y: buttons.y + buttons.height + 6
        width: Math.min(405, Math.max(0, root.width - 32))
        height: Math.max(0, Math.min(root.height - y - 16, 580, 204 + Math.max(94, takesView.contentHeight)))
        radius: 10
        color: "#FC231F33"
        border.color: "#766896"
        clip: true
        property var selected: []
        property bool confirming: false
        property bool candidatesOnly: false
        readonly property var rows: regionsModel.storageRows
        readonly property var eligible: rows.filter(r => !r.reason)
        readonly property var chosen: eligible.filter(r => selected.includes(r.take))
        readonly property bool busy: regionsModel.storageBusy
        function size(bytes) {
            return bytes < 1000000000 ? (bytes / 1000000).toFixed(2) + " MB" : (bytes / 1000000000).toFixed(2) + " GB"
        }
        function summary(items) {
            const files = items.reduce((n, r) => n + r.files.length, 0)
            return items.length + (items.length === 1 ? " presa" : " preses") + " · " + files + " WAV · "
                   + size(items.reduce((n, r) => n + r.bytes, 0))
        }
        function reset() {
            selected = []
            confirming = false
            candidatesOnly = false
        }
        onVisibleChanged: {
            reset()
            if (visible)
                regionsModel.inspectStorage()
        }
        Connections {
            target: regionsModel
            function onStorageChanged() {
                if (!regionsModel.storageRows.length || regionsModel.storageBusy)
                    storage.reset()
            }
        }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: function(e) { e.accepted = true }
        }
        LabelText {
            x: 14
            y: 10
            height: 28
            width: parent.width - 155
            font.pixelSize: 15
            font.weight: Font.DemiBold
            text: storage.confirming ? "Revisa la selecció" : "Preses de la partitura"
        }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: 10
            y: 10
            spacing: 6
            ControlChip {
                visible: !storage.confirming
                title: "Actualitza"
                enabled: !storage.busy
                opacity: enabled ? 1 : 0.5
                onPressed: regionsModel.inspectStorage()
            }
            ControlChip {
                title: "×"
                onPressed: root.showStorage = false
            }
        }
        LabelText {
            x: 14
            y: 44
            width: parent.width - 28
            color: "#DCD2F8"
            visible: storage.rows.length > 0 || !regionsModel.storageStatus
            text: storage.summary(storage.confirming ? storage.chosen : storage.rows)
        }
        Row {
            x: 12
            y: 69
            visible: !storage.confirming && !storage.busy && storage.rows.length > 0
            spacing: 6
            ControlChip {
                title: "Totes"
                active: !storage.candidatesOnly
                onPressed: storage.candidatesOnly = false
            }
            ControlChip {
                title: "Eliminables · " + storage.eligible.length
                active: storage.candidatesOnly
                onPressed: storage.candidatesOnly = true
            }
            ControlChip {
                visible: storage.eligible.length > 0
                title: storage.chosen.length === storage.eligible.length ? "Desmarca-ho tot" : "Tria-les totes"
                onPressed: storage.selected = storage.chosen.length === storage.eligible.length ? [] : storage.eligible.map(r => r.take)
            }
        }
        LabelText {
            x: 14
            y: 67
            visible: storage.confirming
            width: parent.width - 28
            color: "#FFDA92"
            text: "S’enviaran a la paperera totes les capes d’aquestes preses."
            wrapMode: Text.WordWrap
        }
        ListView {
            id: takesView
            x: 9
            y: 106
            width: parent.width - 18
            height: Math.max(0, parent.height - y - 87)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            spacing: 4
            model: storage.confirming ? storage.chosen : storage.candidatesOnly ? storage.eligible : storage.rows
            QQC.ScrollBar.vertical: QQC.ScrollBar { policy: QQC.ScrollBar.AsNeeded }
            delegate: Rectangle {
                id: takeRow
                required property var modelData
                readonly property bool picked: storage.selected.includes(modelData.take)
                readonly property bool allowed: !modelData.reason && !storage.confirming && !storage.busy
                readonly property int fragment: root.entries.findIndex(e => e.code === modelData.code)
                width: takesView.width - 8
                height: 67 + (storage.confirming ? names.implicitHeight + 4 : 0)
                color: picked ? "#493B70" : chooseTake.containsMouse && allowed ? "#403955" : "#302B43"
                radius: 6
                Rectangle {
                    x: 9
                    y: 12
                    radius: 4
                    width: 17
                    height: 17
                    visible: !takeRow.modelData.reason
                    border.color: "#BCA2F4"
                    color: takeRow.picked ? "#7753C3" : "transparent"
                    LabelText { anchors.centerIn: parent; text: takeRow.picked ? "✓" : "" }
                }
                LabelText {
                    x: 35
                    y: 6
                    width: parent.width - 145
                    font.weight: Font.DemiBold
                    text: takeRow.modelData.title
                }
                LabelText {
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    y: 6
                    text: takeRow.modelData.files.length + " WAV · " + storage.size(takeRow.modelData.bytes)
                }
                LabelText {
                    x: 35
                    y: 25
                    width: parent.width - 74
                    font.pixelSize: 11
                    color: "#CEC2E8"
                    text: "#" + takeRow.modelData.code.slice(0, 4) + " · " + takeRow.modelData.take.slice(2, 8)
                          + " · " + takeRow.modelData.date + (takeRow.modelData.noOoh ? " · Sense Ooh" : "")
                }
                LabelText {
                    x: 35
                    y: 43
                    width: parent.width - 74
                    color: takeRow.modelData.reason ? "#89E4CD" : "#FFD490"
                    text: takeRow.modelData.reason || (takeRow.modelData.stale ? "Versió anterior · Ha canviat la partitura" : "Alternativa sense vincular")
                }
                LabelText {
                    id: names
                    x: 35
                    y: 63
                    visible: storage.confirming
                    width: parent.width - 42
                    color: "#D9CFFF"
                    font.family: "Consolas"
                    font.pixelSize: 11
                    text: takeRow.modelData.files.map(w => w.file + ".wav").join("\n")
                }
                MouseArea {
                    id: chooseTake
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: takeRow.allowed ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: {
                        if (takeRow.allowed)
                            storage.selected = takeRow.picked ? storage.selected.filter(t => t !== takeRow.modelData.take)
                                                             : storage.selected.concat([takeRow.modelData.take])
                    }
                    QQC.ToolTip.visible: containsMouse && !storage.confirming
                    QQC.ToolTip.delay: 650
                    QQC.ToolTip.text: takeRow.modelData.title + " · " + takeRow.modelData.take + "\n" + names.text
                }
                ControlChip {
                    visible: !storage.confirming && takeRow.fragment >= 0
                    anchors.right: parent.right
                    anchors.rightMargin: 7
                    y: 30
                    title: "›"
                    onPressed: {
                        root.showStorage = false
                        root.openFromList(takeRow.fragment)
                    }
                }
            }
        }
        LabelText {
            visible: !takesView.count && !regionsModel.storageStatus
            x: 17
            y: 119
            width: parent.width - 34
            wrapMode: Text.WordWrap
            text: storage.candidatesOnly ? "Cap presa es pot eliminar en lot." : "Encara no hi ha preses aïllades amb WAV en aquesta partitura."
        }
        LabelText {
            x: 14
            y: parent.height - 80
            width: parent.width - 28
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            color: "#DCD2F8"
            text: storage.confirming ? "Per recuperar espai al disc caldrà buidar la paperera de Windows."
                  : regionsModel.storageStatus && (storage.busy || !storage.chosen.length) ? regionsModel.storageStatus
                  : storage.chosen.length ? storage.summary(storage.chosen)
                  : storage.eligible.length ? "Tria les alternatives que vulguis descartar. Prem › per obrir el fragment."
                  : storage.rows.length ? "Es conserven totes les preses. Cap alternativa eliminable." : "Només s’hi mostren preses generades a demanda."
        }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: 12
            y: parent.height - 40
            spacing: 6
            ControlChip {
                visible: storage.confirming
                title: "Enrere"
                onPressed: storage.confirming = false
            }
            ControlChip {
                objectName: "cantaiReviewBatch"
                visible: storage.chosen.length > 0 && !storage.confirming
                title: "Revisa la selecció"
                active: true
                onPressed: storage.confirming = true
            }
            ControlChip {
                objectName: "cantaiConfirmBatch"
                visible: storage.confirming
                title: "Envia a la paperera"
                color: "#A81236"
                onPressed: {
                    const ids = storage.chosen.map(r => r.take)
                    storage.confirming = false
                    storage.selected = []
                    regionsModel.trashTakes(ids)
                }
            }
        }
    }

    Rectangle {
        id: panel
        visible: root.review && root.showList && !root.audioOpen && regionsModel.hasCantai
        width: Math.min(328, Math.max(0, root.width - 32))
        height: Math.max(0, Math.min(root.height - y - 18, 535, 112 + Math.max(98, list.contentHeight)))
        y: buttons.y + buttons.height + 6
        anchors.right: buttons.right
        color: "#FA231F33"
        radius: 9
        border.color: "#675A85"
        clip: true
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: function(wheel) { wheel.accepted = true }
        }
        LabelText {
            x: 14
            y: 11
            height: 26
            text: "Fragments de Cantai"
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
        ControlChip {
            anchors.right: parent.right
            anchors.rightMargin: 10
            y: 10
            title: regionsModel.scanning ? "Llegint…" : "Actualitza"
            enabled: !regionsModel.scanning
            onPressed: regionsModel.refreshFragments()
        }
        LabelText {
            x: 14
            y: 42
            width: parent.width - 28
            color: "#CDC3E7"
            text: root.entries.length + " passatges   ·   " + regionsModel.inventoryInfo
        }
        LabelText {
            visible: !root.entries.length
            x: 16
            y: 74
            width: parent.width - 32
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            text: regionsModel.scanning ? "Cercant coincidències…" :
                  "Cap coincidència inequívoca amb les notes actuals. Quan acabi la síntesi, prem Actualitza."
        }
        ListView {
            id: list
            x: 8
            y: 67
            width: parent.width - 16
            height: Math.max(0, parent.height - 110)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.entries
            spacing: 3
            QQC.ScrollBar.vertical: QQC.ScrollBar { policy: QQC.ScrollBar.AsNeeded }
            delegate: Rectangle {
                id: line
                required property int index
                required property var modelData
                readonly property bool chosen: index === root.chosen
                width: list.width - 7
                height: chosen ? 122 + details.implicitHeight : 52
                radius: 5
                color: chosen ? "#48386B" : lineClick.containsMouse ? "#403955" : "#302B43"
                Rectangle {
                    x: 5
                    y: 8
                    height: 36
                    width: 3
                    radius: 1
                    color: line.modelData.ink
                }
                LabelText {
                    x: 15
                    y: 7
                    width: parent.width - 105
                    text: line.modelData.span + "   ·   V" + line.modelData.voice
                    font.weight: Font.DemiBold
                    font.pixelSize: 13
                }
                LabelText {
                    anchors.right: parent.right
                    anchors.rightMargin: 11
                    y: 8
                    color: "#DCCFFF"
                    text: "#" + line.modelData.code
                    font.family: "Consolas"
                }
                LabelText {
                    x: 15
                    y: 28
                    width: parent.width - 23
                    color: "#D7D1E8"
                    text: line.modelData.name.replace(/\s+/g, " ") + "   ·   " + line.modelData.requests.length
                          + (line.modelData.requests.length === 1 ? " petició" : " peticions")
                }
                MouseArea {
                    id: lineClick
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    hoverEnabled: true
                    onClicked: {
                        if (line.chosen) {
                            root.selectedCode = ""
                        } else {
                            root.choose(line.index, true)
                            Qt.callLater(function() { list.positionViewAtIndex(root.chosen, ListView.Contain) })
                        }
                    }
                }
                LabelText {
                    x: 15
                    y: 53
                    visible: line.chosen
                    width: parent.width - 24
                    color: "#C9B6F3"
                    font.pixelSize: 11
                    text: line.modelData.unlinked ? "Sense petició identificada de manera única" : "ID de petició   ·   inici   ·   idioma   ·   capes"
                }
                TextEdit {
                    id: details
                    x: 15
                    y: 71
                    width: parent.width - 22
                    visible: line.chosen
                    text: line.chosen ? line.modelData.requests.join("\n").replace(/   ·   /g, " · ") : ""
                    color: "white"
                    readOnly: true
                    selectByMouse: true
                    font.family: "Consolas"
                    font.pixelSize: 11
                    wrapMode: TextEdit.WrapAnywhere
                    textFormat: TextEdit.PlainText
                }
                ControlChip {
                    visible: line.chosen
                    x: 14
                    y: 82 + details.implicitHeight
                    title: "Obre el fragment  ›"
                    active: true
                    onPressed: root.openFromList(line.index)
                }
            }
        }
        LabelText {
            x: 14
            y: parent.height - 38
            width: parent.width - 28
            font.pixelSize: 11
            color: "#C9C0DB"
            text: "Vincle per notes i temps. El codi identifica el\npassatge, no confirma quin WAV està actiu."
        }
    }

    component Bubble: Rectangle {
        id: bubble
        property string title
        property string hint
        property color fill: "#3D49BF"
        property color foreground: "white"
        signal pressed()
        signal secondary()
        width: 25
        height: 25
        radius: height / 2
        color: area.containsMouse ? Qt.lighter(fill, 1.18) : fill
        Accessible.role: Accessible.Button
        Accessible.name: hint
        Accessible.onPressAction: pressed()
        QQC.ToolTip.visible: area.containsMouse && hint.length > 0
        QQC.ToolTip.text: hint
        QQC.ToolTip.delay: 550
        LabelText {
            anchors.centerIn: parent
            text: bubble.title
            font.pixelSize: bubble.width > 40 ? 12 : 14
            font.weight: Font.Bold
            color: bubble.foreground
        }
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: Qt.PointingHandCursor
            onClicked: function(e) {
                if (e.button === Qt.RightButton)
                    bubble.secondary()
                else
                    bubble.pressed()
            }
        }
    }

    Rectangle {
        id: clipPanel
        objectName: "cantaiCard"
        z: 12
        readonly property var entry: root.entries[root.chosen] || null
        readonly property real dotX: root.piece ? root.pointX(root.piece) : 0
        readonly property real dotY: root.piece && entry ? root.markerY(root.piece.box, entry.voice) : 0
        readonly property bool below: entry && (entry.voice % 2 === 0 ? dotY + height + 12 < root.height : dotY < height + 12)
        property string action: ""
        property string chosenId: ""
        property string chosenStamp: ""
        property string referenceStamp: ""
        property string alternativeStamp: ""
        property int page: 0
        readonly property var link: regionsModel.assignments[root.selectedCode] || null
        readonly property string warning: regionsModel.outdated[root.selectedCode] || ""
        readonly property var versions: {
            const groups = []
            const byId = {}
            for (const w of regionsModel.clips) {
                if (!byId[w.groupId]) {
                    byId[w.groupId] = []
                    groups.push(byId[w.groupId])
                }
                byId[w.groupId].push(w)
            }
            return groups
        }
        readonly property int total: versions.length
        readonly property var layers: selected ? versions.find(g => g[0].groupId === selected.groupId) || [] : []
        readonly property bool inspecting: action === "layers" && !!selected
        function layerName(i) {
            return i < 26 ? String.fromCharCode(65 + i) : String(i + 1)
        }
        readonly property int perPage: Math.max(1, Math.min(5, Math.floor((root.width - 210) / 29)))
        readonly property bool paged: total > perPage
        readonly property var selected: regionsModel.clips.find(w => w.id === chosenId && w.stamp === chosenStamp) || null
        readonly property var reference: referenceStamp ? regionsModel.clips.find(w => w.stamp === referenceStamp) : null
        readonly property var alternative: alternativeStamp ? regionsModel.clips.find(w => w.stamp === alternativeStamp) : null
        readonly property bool comparing: !!reference && !!alternative
        readonly property bool current: !!selected && !!link && selected.id === link.id
        readonly property bool fixed: current && !!link.fixed
        readonly property bool stale: !!selected && !!regionsModel.outdated[selected.take || root.selectedCode]
        readonly property bool canAssign: !!selected && !stale && !regionsModel.preparing
        function sampleName(w) {
            if (!w)
                return ""
            const i = versions.findIndex(group => group[0].groupId === w.groupId)
            if (i < 0)
                return ""
            const group = versions[i]
            return String(i + 1) + (group.length > 1 ? layerName(group.findIndex(row => row.id === w.id)) : "")
        }
        function toggleComparison() {
            if (comparing) {
                referenceStamp = alternativeStamp = ""
                return
            }
            if (!selected)
                return
            const clips = regionsModel.clips
            const linked = link && clips.find(w => w.id === link.id)
            const other = linked && linked.id !== selected.id ? linked
                          : clips.find(w => w.groupId !== selected.groupId && !regionsModel.outdated[w.take])
                            || clips.find(w => w.id !== selected.id)
            if (other) {
                referenceStamp = selected.stamp
                alternativeStamp = other.stamp
            }
        }
        function audition(w) {
            if (w) {
                const id = w.id
                select(w)
                regionsModel.previewClip(id)
            }
        }
        readonly property string info: !entry ? "" : entry.name.replace(/\s+/g," ") + " · V" + entry.voice + " · " + entry.span
        function reset() {
            action = ""
            chosenId = ""
            chosenStamp = ""
            referenceStamp = alternativeStamp = ""
            page = 0
        }
        function show(which) {
            root.pinMenu()
            action = action === which ? "" : which
        }
        function render(separate, skipOoh) {
            action = ""
            regionsModel.renderFragment(root.selectedCode, separate, !!skipOoh)
        }
        function select(w) {
            root.pinMenu()
            action = "layers"
            if (comparing && w.stamp !== referenceStamp)
                alternativeStamp = w.stamp
            chosenId = w.id
            chosenStamp = w.stamp
        }
        Connections {
            target: regionsModel
            function onClipsChanged() {
                if (!clipPanel.total)
                    clipPanel.reset()
            }
        }
        visible: root.audioOpen && root.review && root.piece !== null && entry !== null && regionsModel.hasCantai
        x: Math.max(4, Math.min(root.width - width - 4, dotX - 7))
        y: Math.min(root.height - height - 4, Math.max(4, below ? dotY + 10 : dotY - height - 10))
        width: Math.min(root.width - 8, Math.max(strip.width + 12,
                       inspecting ? Math.max(300, 210 + Math.min(7, layers.length) * 30) : action ? 322 : 0))
        height: 35 + (action ? extra.height + 5 : 0)
        radius: 17
        color: action ? "#F4252541" : "#B9939CE8"
        border.color: action ? "#949CE8" : "#E8EAFE"
        HoverHandler {
            id: cardHover
            onHoveredChanged: {
                if (hovered) {
                    leaveDelay.stop()
                    enterDelay.stop()
                } else if (!root.pinned) {
                    leaveDelay.restart()
                }
            }
        }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onClicked: root.pinMenu()
            onWheel: function(e) { e.accepted = true }
        }
        Row {
            id: strip
            y: clipPanel.below ? 5 : parent.height - 30
            x: 6
            spacing: 4
            Bubble {
                width: 54
                title: root.selectedCode.slice(0, 4).toLowerCase() + "…"
                fill: clipPanel.warning ? "#A54900" : "#3D49BF"
                hint: clipPanel.info + " · #" + root.selectedCode + "\nClic per veure els detalls"
                onPressed: clipPanel.show("info")
            }
            Bubble {
                visible: clipPanel.paged
                title: "‹"
                hint: "Anteriors"
                onPressed: {
                    root.pinMenu()
                    clipPanel.page = clipPanel.page > 0 ? clipPanel.page - 1 : Math.ceil(clipPanel.total / clipPanel.perPage) - 1
                }
            }
            Repeater {
                model: clipPanel.versions.slice(clipPanel.page * clipPanel.perPage, (clipPanel.page + 1) * clipPanel.perPage)
                delegate: Bubble {
                    id: take
                    required property var modelData
                    required property int index
                    readonly property int num: clipPanel.page * clipPanel.perPage + index + 1
                    readonly property var linked: clipPanel.link && modelData.find(w => w.id === clipPanel.link.id)
                    readonly property var chosen: modelData.find(w => w.id === clipPanel.chosenId)
                    readonly property var sample: chosen || linked || modelData[0]
                    readonly property bool playing: modelData.some(w => w.id === regionsModel.playingClip)
                    title: playing ? "■" : String(num)
                    readonly property bool inScore: !!linked
                    readonly property string warning: regionsModel.outdated[sample.take] || ""
                    fill: playing ? "#17215F" : warning ? "#A54900" : (inScore ? "#08705D" : "#3D49BF")
                    Rectangle {
                        visible: !!take.chosen
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: parent.height + 1
                        width: 12
                        height: 2
                        color: "#182167"
                        radius: 1
                    }
                    border.width: sample.locked || modelData.some(w => w.starred) ? 2 : 0
                    border.color: sample.locked ? "#73F1FF" : "#FFDD52"
                    hint: (warning ? warning + " " : "") + (inScore ? (clipPanel.link.replace ? "A la partitura · " : "Mode manual · ") : "")
                          + (inScore && clipPanel.link.partial ? "Només als trams lliures · " : "")
                          + (sample.noOoh ? "Presa sense Ooh" : sample.take ? "Presa aïllada" : "WAV candidat")
                          + (modelData.length > 1 ? " · " + modelData.length + " capes" : "")
                          + (sample.locked ? " · Protegida" : "") + "\n"
                          + (sample.ms / 1000).toFixed(1) + " s · " + sample.date
                          + "\nClic per escoltar o aturar · Botó dret per marcar ★"
                    onPressed: clipPanel.audition(sample)
                    onSecondary: {
                        const id = sample.id
                        clipPanel.select(sample)
                        regionsModel.toggleFavourite(id)
                    }
                }
            }
            Bubble {
                visible: clipPanel.paged
                title: "›"
                hint: "Següents"
                onPressed: {
                    root.pinMenu()
                    clipPanel.page = (clipPanel.page + 1) % Math.ceil(clipPanel.total / clipPanel.perPage)
                }
            }
            Bubble {
                visible: !clipPanel.total
                title: regionsModel.scanning || regionsModel.clipStatus.startsWith("Comparant") ? "…" : "–"
                hint: "Sense WAV identificat. Això no confirma que falti àudio."
                onPressed: clipPanel.show("info")
            }
            Bubble {
                visible: clipPanel.canAssign
                title: "✓"
                fill: "#08705D"
                hint: "Fes servir la mostra seleccionada a la partitura"
                onPressed: {
                    root.pinMenu()
                        regionsModel.assignClip(root.selectedCode, clipPanel.chosenId, clipPanel.chosenStamp, false)
                }
            }
            Bubble {
                objectName: "cantaiRender"
                title: "↻"
                fill: "#FFD125"
                foreground: "#533E00"
                hint: "Processa només aquesta veu i aquest interval"
                onPressed: clipPanel.show("render")
            }
            Bubble {
                objectName: "cantaiTrash"
                title: "×"
                fill: "#AE102B"
                hint: "Envia el WAV seleccionat a la paperera"
                onPressed: clipPanel.show("trash")
            }
        }
        Column {
            id: extra
            visible: clipPanel.action !== ""
            width: parent.width - 24
            x: 12
            y: clipPanel.below ? 38 : 8
            spacing: 6
            Flow {
                width: parent.width
                visible: clipPanel.inspecting
                spacing: 5
                LabelText {
                    height: 25
                    verticalAlignment: Text.AlignVCenter
                    text: clipPanel.layers.length > 1 ? "Capes" : clipPanel.selected && clipPanel.selected.take ? "Presa" : "WAV"
                }
                Repeater {
                    model: clipPanel.inspecting && clipPanel.layers.length > 1 ? clipPanel.layers : []
                    delegate: Bubble {
                        required property int index
                        required property var modelData
                        objectName: "cantaiLayer" + index
                        readonly property bool linked: !!clipPanel.link && clipPanel.link.id === modelData.id
                        title: regionsModel.playingClip === modelData.id ? "■" : clipPanel.layerName(index)
                        fill: linked ? "#08705D" : "#3D49BF"
                        border.width: clipPanel.chosenId === modelData.id ? 2 : 0
                        border.color: "white"
                        Rectangle {
                            visible: modelData.starred
                            anchors.right: parent.right
                            anchors.top: parent.top
                            width: 7
                            height: 7
                            radius: 4
                            color: "#FFDD52"
                        }
                        hint: (linked ? "Vinculada · " : "") + (modelData.starred ? "★ " : "") + modelData.file + ".wav"
                              + "\nClic per escoltar · ✓ per vincular · Botó dret per marcar ★"
                        onPressed: clipPanel.audition(modelData)
                        onSecondary: regionsModel.toggleFavourite(modelData.id)
                    }
                }
                ControlChip {
                    objectName: "cantaiProtect"
                    active: !!clipPanel.selected && clipPanel.selected.locked
                    title: (active ? "Desprotegeix" : "Protegeix") + (clipPanel.selected && clipPanel.selected.take ? " presa" : " WAV")
                    onPressed: regionsModel.setProtected(clipPanel.chosenId, clipPanel.chosenStamp, !active)
                }
            }
            Flow {
                visible: clipPanel.inspecting
                width: parent.width
                spacing: 5
                ControlChip {
                    objectName: "cantaiCompare"
                    visible: regionsModel.clips.length > 1
                    active: clipPanel.comparing
                    title: active ? "Fi comparació" : "Compara"
                    onPressed: clipPanel.toggleComparison()
                }
                ControlChip {
                    objectName: "cantaiKeep"
                    visible: clipPanel.canAssign && !(clipPanel.fixed && clipPanel.selected.locked)
                    title: "Fixa i protegeix"
                    onPressed: regionsModel.assignClip(root.selectedCode, clipPanel.chosenId, clipPanel.chosenStamp, true)
                }
            }
            Row {
                visible: clipPanel.inspecting && clipPanel.comparing
                spacing: 6
                Repeater {
                    model: clipPanel.comparing ? [clipPanel.reference, clipPanel.alternative] : []
                    delegate: ControlChip {
                        required property int index
                        required property var modelData
                        objectName: "cantaiCompare" + index
                        width: (extra.width - 6) / 2
                        active: !!modelData && clipPanel.chosenStamp === modelData.stamp
                        title: (modelData && regionsModel.playingClip === modelData.id ? "■  " : "▶  ")
                               + (index ? "Prova " : "Referència ") + clipPanel.sampleName(modelData)
                        onPressed: clipPanel.audition(modelData)
                    }
                }
            }
            LabelText {
                visible: clipPanel.inspecting
                width: parent.width
                color: clipPanel.stale ? "#FFC58F" : "#DDD8F8"
                text: "Selecció " + clipPanel.sampleName(clipPanel.selected)
                      + (clipPanel.stale ? " · Desactualitzada" : clipPanel.fixed ? " · Fixada"
                         : clipPanel.current ? " · Vinculada" : " · Preescolta")
                      + (clipPanel.selected && clipPanel.selected.locked ? " · Protegida" : "")
                      + (clipPanel.comparing ? "\nTria un altre número o capa per canviar la prova." : "")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            LabelText {
                visible: clipPanel.inspecting && !!regionsModel.clipStatus
                width: parent.width
                text: regionsModel.clipStatus
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            LabelText {
                visible: !clipPanel.inspecting
                width: parent.width
                text: clipPanel.info + " · #" + root.selectedCode
                font.weight: Font.DemiBold
            }
            LabelText {
                visible: !clipPanel.inspecting
                width: parent.width
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                color: "#EBEAFF"
                text: {
                    const w = clipPanel.selected
                    if (clipPanel.action === "trash") {
                        if (!w)
                            return "Primer tria la mostra amb un dels números."
                        if (w.locked)
                            return w.take ? "Presa protegida. Per poder eliminar una capa, desprotegeix la presa des del seu número."
                                          : "WAV protegit. Desprotegeix-lo des del seu número abans d’eliminar-lo."
                        if (w.chosen)
                            return "Aquest WAV té una tria desada. Tria una altra mostra o prem el codi del fragment i desfés la tria abans d’eliminar-lo."
                        if (w.starred)
                            return "És una preferida. Treu-li l’estrella amb el botó dret abans d’eliminar-la."
                        return w.file + ".wav · " + (w.bytes / 1000000).toFixed(2) + " MB\n"
                             + (clipPanel.layers.length > 1 ? "Només s’eliminarà la capa " + clipPanel.layerName(clipPanel.layers.findIndex(l => l.id === w.id)) + "."
                                : w.take ? "Presa aïllada." : "És una coincidència estimada. Altres fragments poden usar aquest WAV.")
                             + " Vols enviar-lo a la paperera?"
                    }
                    if (clipPanel.warning)
                        return clipPanel.warning + " Les mostres taronges només es poden preescoltar. Prem ↻ i tria Presa nova per actualitzar el fragment."
                    if (clipPanel.action === "render")
                        return clipPanel.entry && clipPanel.entry.ooh
                               ? "El fragment inclou o hereta Ooh. Si Cantai no avança, pots provar una presa sense aquesta indicació. La partitura es conserva."
                               : "Reintenta amb la memòria cau o genera una presa nova. Les tries compatibles tenen prioritat."
                    return regionsModel.clipStatus || (clipPanel.link
                            ? (clipPanel.link.partial ? "Verd · Sona només on no hi ha una altra presa prioritària."
                               : clipPanel.link.replace ? "Verd · Presa vinculada a la partitura." : "Verd · Coincidència estimada per al mode manual.")
                            : "Sense WAV vinculat amb prou confiança.") + " Tria un número i prem ✓ per fixar la mostra. Botó dret per marcar ★."
                }
            }
            ControlChip {
                visible: clipPanel.action === "render" && !!clipPanel.entry && clipPanel.entry.ooh
                title: "Presa nova sense la indicació Ooh"
                onPressed: clipPanel.render(true, true)
            }
            Row {
                visible: !clipPanel.inspecting
                spacing: 5
                ControlChip {
                    visible: clipPanel.action === "render"
                    title: "Reintenta"
                    onPressed: clipPanel.render(false)
                }
                ControlChip {
                    visible: clipPanel.action === "render"
                    title: regionsModel.rendering ? "+ A la cua" : "Presa nova"
                    active: true
                    onPressed: clipPanel.render(true)
                }
                ControlChip {
                    visible: clipPanel.action === "info" && !!clipPanel.entry && clipPanel.entry.hasChoice
                    title: "Desfés la tria"
                    onPressed: {
                        clipPanel.action = ""
                        regionsModel.assignClip(root.selectedCode, "", "", false)
                    }
                }
                ControlChip {
                    visible: clipPanel.action === "trash" && !!clipPanel.selected && !clipPanel.selected.starred
                             && !clipPanel.selected.locked && !clipPanel.selected.chosen
                    title: "Envia a la paperera"
                    color: "#A81236"
                    onPressed: {
                        clipPanel.action = ""
                        regionsModel.trashClip(clipPanel.chosenId, clipPanel.chosenStamp)
                    }
                }
                ControlChip {
                    title: "Tanca"
                    onPressed: clipPanel.action = ""
                }
            }
        }
    }

    Component.onCompleted: {
        regionsModel.load()
    }

    Loader {
        active: !regionsModel.isEmpty
        enabled: false
        sourceComponent: processing
    }

    Component {
        id: processing
        Item {
            x: root.notationViewRect.x
            y: root.notationViewRect.y
            width: root.notationViewRect.width
            height: root.notationViewRect.height

            clip: true

            Repeater {
                id: repeater

                anchors.fill: parent

                model: regionsModel

                property real progressBackgroundOpacity

                delegate: AudioProcessingProgressBar {
                    id: progressBar

                    required property rect rect
                    required progress

                    x: rect.x
                    y: rect.y - rect.height
                    width: Math.max(rect.width, progressBar.minWidth)
                    height: rect.height * 0.7

                    textColor: repeater.model.progressTextColor
                    backgroundColor: repeater.model.progressBackgroundColor
                    backgroundOpacity: repeater.progressBackgroundOpacity
                }

                SequentialAnimation on progressBackgroundOpacity {
                    loops: Animation.Infinite

                    NumberAnimation {
                        from: 0.3
                        to: 0.6
                        duration: 1000
                        easing.type: Easing.InOutQuad
                    }

                    NumberAnimation {
                        from: 0.6
                        to: 0.3
                        duration: 1000
                        easing.type: Easing.InOutQuad
                    }
                }
            }
        }
    }
}
