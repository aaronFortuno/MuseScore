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

import Muse.Ui
import Muse.UiComponents

import MuseScore.Playback

import "internal"

Item {
    id: root
    width: notationViewRect.width
    height: notationViewRect.height
    clip: true

    property rect notationViewRect: Qt.rect(0, 0, 0, 0)
    property alias notationViewMatrix: regionsModel.notationViewMatrix
    property alias navigationSection: cantaiPanel.section
    property alias navigationOrder: cantaiPanel.order

    NavigationPanel {
        id: cantaiPanel
        name: "Cantai"
        accessible.name: "Cantai"
        direction: NavigationPanel.Horizontal
        enabled: root.visible && regionsModel.hasCantai

        onNavigationEvent: function(event) {
            if (event.type === NavigationEvent.Escape && root.hasOpenPanel) {
                event.accepted = true
                root.escapePanel()
            }
        }

        // Two controls per pending job precede the currently open panel.
        readonly property int contentOrder: 20 + 2 * notice.waiting
    }

    // Use the theme for controls. Keep the four recording states distinct
    // from both the user's accent colour and the voice colours on the page.
    readonly property color linkedColor: ui.theme.isDark ? "#73DCC0" : "#07634E"
    readonly property color warningColor: ui.theme.isDark ? "#FFCA80" : "#944800"
    readonly property color destructiveColor: ui.theme.isDark ? "#FF9A99" : "#B02030"
    readonly property color protectedColor: ui.theme.isDark ? "#7CDDF4" : "#006C87"
    readonly property int smallSize: Math.max(10, ui.theme.bodyFont.pixelSize - 1)

    function tinted(ink, alpha) {
        return Qt.tint(ui.theme.popupBackgroundColor, Qt.rgba(ink.r, ink.g, ink.b, alpha))
    }

    NotationRegionsBeingProcessedModel {
        id: regionsModel
        watchWindow: root.visible && (root.audioOpen || root.showStorage || root.showGains || root.showList || notice.expanded)
                     ? root.Window.window : null
        onWindowPressed: function(scenePos) {
            const hit = item => item && item.visible && item.contains(item.mapFromItem(null, scenePos.x, scenePos.y))
            if (root.showGains) {
                if (hit(gains) || hit(gainButton))
                    return
                root.showGains = false
            }
            if (notice.expanded && !hit(notice))
                notice.expanded = false
            if (root.showStorage && !hit(storage) && !hit(storageButton))
                root.showStorage = false
            if (root.showList) {
                if (hit(panel) || hit(listButton) || hit(selectionButton))
                    return
                root.showList = false
            }
            const band = markers.itemAt(root.activeIndex)
            if (!hit(clipPanel) && !hit(band && band.markerItem))
                root.dismiss()
        }
    }

    property bool review: false
    property bool scoreBatch: false
    property bool noteInputActive: false
    onNoteInputActiveChanged: {
        if (!noteInputActive)
            return
        showGains = false
        scoreBatch = false
        notice.expanded = false
        showList = false
        showStorage = false
        if (audioOpen)
            dismiss()
    }

    // Give overlapping voices (and alternate ranges on the same staff)
    // separate click targets. Keep the lanes stable as jobs enter the queue.
    readonly property var lanes: scoreBatch ? batchLanes(pieces, entries) : []
    function batchLanes(parts, rows) {
        const groups = {}
        const result = []
        for (let i = 0; i < parts.length; ++i) {
            const box = parts[i].box
            const entry = rows[parts[i].row]
            if (!entry || entry.previewOnly || entry.rangeIssue || !onScreen(box))
                continue
            const key = entry.staff + "/" + box.y
            if (!groups[key])
                groups[key] = []
            groups[key].push({ index: i, left: box.x, right: box.x + box.width, voice: entry.voice })
        }
        for (const group of Object.values(groups)) {
            group.sort((a, b) => a.left - b.left || a.voice - b.voice || a.right - b.right)
            let ends = []
            let cluster = null
            for (const part of group) {
                if (ends.every(end => end <= part.left + 0.5)) {
                    ends = []
                    cluster = { count: 0 }
                }
                let lane = ends.findIndex(end => end <= part.left + 0.5)
                if (lane < 0)
                    lane = ends.length
                ends[lane] = part.right
                cluster.count = ends.length
                result[part.index] = { lane: lane, cluster: cluster }
            }
        }
        return result
    }
    property bool showList: false
    property bool showStorage: false
    property bool showGains: false
    onShowStorageChanged: if (showStorage) showGains = false
    onScoreBatchChanged: if (scoreBatch) showGains = false
    property bool labels: false
    property string selectedCode: ""
    property bool audioOpen: false
    property bool pinned: false
    property bool rangeMode: false
    property bool allStaves: false
    property var marked: []
    readonly property var positions: regionsModel.queuePositions
    function phrasePosition(entry) {
        if (!entry || !entry.phrase)
            return entry ? positions[entry.code] : undefined
        let first
        for (const code of entry.phrase) {
            const pos = positions[code]
            if (pos !== undefined && (first === undefined || pos < first))
                first = pos
        }
        return first
    }
    readonly property color waitingInk: "#7441bf"
    readonly property color activeInk: "#00776e"
    property string listFilter: "missing"
    readonly property bool reviewingLinks: listFilter === "issues"
    readonly property var links: regionsModel.assignments
    readonly property var warnings: regionsModel.outdated
    function linkIssue(code) {
        return links[code] ? "" : warnings[code] || ""
    }
    readonly property var existing: regionsModel.withAudio
    readonly property bool checking: regionsModel.scanning || regionsModel.preparing
    readonly property var scoped: entries.filter(e => rangeMode ? e.inSelection : !e.previewOnly)
    // Candidates can overlap or fail to load. Only a diagnostic from the
    // playback plan warrants an alert, not the absence of a direct link.
    readonly property var missingRows: scoped.filter(e => !existing[e.code])
    readonly property var issueRows: scoped.filter(e => !!linkIssue(e.code))
    readonly property var listed: reviewingLinks ? issueRows : listFilter === "all" ? scoped : missingRows

    function filterRows(filter) {
        selectedCode = ""
        listFilter = filter
        list.positionViewAtBeginning()
    }
    readonly property var available: scoped.filter(e => !e.rangeIssue && !existing[e.code] && positions[e.code] === undefined)
                                          .map(e => e.code)
    readonly property var batch: reviewingLinks ? [] : available.filter(code => marked.includes(code))

    function queueLabel(position) {
        if (position === undefined)
            return ""
        if (position > 0)
            return qsTranslate("cantai", "Queued · %1").arg(position)
        return regionsModel.jobStatus || qsTranslate("cantai", "Rendering · %1%").arg(regionsModel.jobProgress)
    }

    function queueBadge(position) {
        if (position === undefined)
            return ""
        if (position > 0)
            return "#" + position
        return regionsModel.jobStatus ? "…" : regionsModel.jobProgress + "%"
    }

    function showRange(all) {
        if (!regionsModel.selectRange(all)) {
            showList = false
            return
        }
        rangeMode = true
        allStaves = all
        marked = entries.filter(e => e.inSelection && !e.rangeIssue && positions[e.code] === undefined).map(e => e.code)
        showList = true
        list.positionViewAtBeginning()
    }

    onShowListChanged: {
        if (showList)
            showGains = false
        if (!showList) {
            marked = []
            rangeMode = false
            listFilter = "missing"
        } else {
            notice.expanded = false
        }
    }
    property int activeIndex: -1
    property int hoverIndex: -1
    readonly property var entries: regionsModel.fragments
    readonly property var pieces: review ? regionsModel.fragmentRects : []
    readonly property int chosen: entries.findIndex(entry => entry.code === selectedCode)
    readonly property int pieceIndex: {
        if (!audioOpen || chosen < 0)
            return -1
        const anchored = pieces[activeIndex]
        if (anchored && anchored.row === chosen && onScreen(anchored.box))
            return activeIndex
        return pieces.findIndex(p => p.row === chosen && onScreen(p.box))
    }
    readonly property var piece: pieces[pieceIndex] || null
    signal scoreFocusRequested()
    signal moveRequested(real dx, real dy)

    function onScreen(box) {
        return box.x < width && box.x + box.width > 0 && box.y + box.height > 0 && box.y < height
    }

    function markerX(box) {
        return Math.max(12, Math.min(width - 12, box.x + Math.min(box.width * 0.4, 6)))
    }

    // Reserve compact targets first. A long label must never push a later target away.
    readonly property var placements: placeMarkers(pieces, entries, regionsModel.assignments, labels,
                                                   review ? regionsModel.markerObstacles(width, height) : [])
    readonly property real pillWidth: Math.max(50, smallSize * 4.5)

    function placeMarkers(parts, rows, links, showIds, obstacles) {
        const result = []
        const occupied = []
        const left = 2
        const right = width - 2
        if (right - left < 20 || height < 22)
            return result

        for (let i = 0; i < parts.length; ++i) {
            const box = parts[i].box
            const entry = rows[parts[i].row]
            if (!entry || !onScreen(box) || (!scoreBatch && entry.phrase && entry.phrase[0] !== entry.code))
                continue

            const direction = entry.voice % 2 === 0 ? 1 : -1
            const x = Math.min(right - 20, Math.max(left, markerX(box) - 10))
            const y = markerY(box, entry.voice)
            let place = null
            const other = direction > 0 ? box.y - 12 : box.y + box.height + 12
            for (const cy of [y, y + 22 * direction, other, other - 22 * direction]) {
                if (cy < 10 || cy > height - 10 || (cy > box.y - 10 && cy < box.y + box.height + 10))
                    continue
                for (const dx of [0, 22, -22, 44, -44]) {
                    const start = x + dx
                    if (start < left || start + 20 > right)
                        continue
                    if (occupied.some(p => Math.abs(p.y - cy) < 22 && Math.abs(p.x - start) < 22))
                        continue
                    if (obstacles.some(r => r.y < cy + 12 && r.y + r.height > cy - 12
                                            && r.x < start + 22 && r.x + r.width > start - 2))
                        continue
                    place = { x: start, y: cy, room: 20, pill: false }
                    break
                }
                if (place)
                    break
            }
            if (!place)
                continue // Entirely crowded targets remain available from the fragment list.
            result[i] = place
            occupied.push(place)
        }

        for (let i = 0; i < result.length; ++i) {
            const p = result[i]
            if (!p)
                continue
            let end = Math.min(right, parts[i].box.x + parts[i].box.width)
            for (const next of occupied) {
                if (next.x > p.x && Math.abs(next.y - p.y) < 22)
                    end = Math.min(end, next.x - 2)
            }
            for (const r of obstacles) {
                if (r.x > p.x && r.y < p.y + 12 && r.y + r.height > p.y - 12)
                    end = Math.min(end, r.x - 2)
            }
            p.room = Math.max(20, end - p.x)
            const code = rows[parts[i].row].code
            p.pill = !showIds && !!links[code] && p.room >= pillWidth
        }
        return result
    }

    function markerY(box, voice) {
        const gap = voice > 2 ? 31 : 12
        return Math.max(10, Math.min(height - 10, voice % 2 === 0 ? box.y + box.height + gap : box.y - gap))
    }

    property var returnButton: null
    property int returnRow: -1
    property string returnFilter: "missing"
    property var returnMarked: []

    function focusControl(item) {
        if (item && !item.visible && buttons.narrow && [selectionButton, listButton, storageButton, gainButton].includes(item))
            item = moreButton
        if (item && item.visible && item.enabled)
            item.navigation.requestActive(true)
    }

    // Keep notation shortcuts available while picking passages. The panel's
    // Escape shortcut remains active until the user enters note input.
    function focusBatch() {
        if (scoreBatch)
            scoreFocusRequested()
    }

    function focusRow(row) {
        if (!showList)
            return
        if (!list.count) {
            focusControl(reviewingLinks ? issuesFilter : listFilter === "all" ? allFilter : missingFilter)
            return
        }
        const index = Math.min(Math.max(0, row), list.count - 1)
        list.positionViewAtIndex(index, ListView.Contain)
        Qt.callLater(function() {
            if (root.showList)
                root.focusControl(list.itemAtIndex(index))
        })
    }

    function escapePanel() {
        if (showGains) {
            showGains = false
            focusControl(gainButton)
            return
        }
        if (scoreBatch) {
            if (notice.expanded)
                notice.expanded = false
            else
                scoreBatch = false
            return
        }
        if (audioOpen && clipPanel.action) {
            clipPanel.closeAction()
            return
        }
        const from = returnButton
        const row = returnRow
        const returnCode = selectedCode
        const wasList = showList
        const wasRange = rangeMode
        const wasCleanup = storage.quick
        const wasStorage = showStorage
        notice.expanded = false
        dismiss()
        showStorage = false
        showList = from === listButton || from === selectionButton
        if (showList) {
            rangeMode = from === selectionButton
            listFilter = returnFilter
            marked = returnMarked.filter(code => available.includes(code))
            const newRow = listed.findIndex(e => e.code === returnCode)
            Qt.callLater(root.focusRow, newRow >= 0 ? newRow : row)
        } else
            focusControl(from || (wasList ? (wasRange ? selectionButton : listButton)
                                 : wasStorage ? (wasCleanup ? moreButton : storageButton) : null))
    }

    function dismiss() {
        returnButton = null
        returnRow = -1
        enterDelay.stop()
        leaveDelay.stop()
        hoverIndex = -1
        pinned = false
        audioOpen = false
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
        if (scoreBatch || moreButton.isMenuOpened || (!pin && (pinned || showList || showStorage || showGains)))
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
        showStorage = false
        showList = false
        showGains = false
        audioOpen = true
        if (change) {
            clipPanel.reset()
            regionsModel.inspectClips(code)
        }
    }

    function enterMarker(index) {
        if (scoreBatch || moreButton.isMenuOpened || pinned || showList || showStorage || showGains)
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

    function openFromList(row, origin, keyboard) {
        choose(row, true)
        const code = selectedCode
        Qt.callLater(function() {
            if (code !== root.selectedCode)
                return
            const index = root.pieces.findIndex(p => p.row === root.chosen && root.onScreen(p.box))
            if (index >= 0) {
                const filter = root.listFilter
                const markedCodes = root.marked
                const listRow = root.listed.findIndex(e => e.code === code)
                root.openAt(index, true)
                if (origin) {
                    root.returnFilter = filter
                    root.returnMarked = markedCodes
                    root.returnButton = origin
                    root.returnRow = listRow
                    if (keyboard !== false)
                        Qt.callLater(root.focusControl, fragmentButton)
                }
            }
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
    readonly property bool hasOpenPanel: review && !moreButton.isMenuOpened && !noteInputActive && (scoreBatch || audioOpen || showList || showStorage || showGains || notice.expanded)
    readonly property bool batchEscape: visible && hasOpenPanel && scoreBatch
    Shortcut {
        sequence: "Escape"
        enabled: root.visible && root.hasOpenPanel && !root.batchEscape && !cantaiPanel.active
        onActivated: root.escapePanel()
    }

    onReviewChanged: {
        showGains = false
        scoreBatch = false
        dismiss()
        notice.expanded = false
        showList = false
        showStorage = false
    }
    onEntriesChanged: {
        if (!regionsModel.hasCantai) {
            scoreBatch = false
            showGains = false
        }
        if (!selectedCode)
            return
        if (!entries.some(entry => entry.code === selectedCode))
            dismiss()
        else if (audioOpen)
            regionsModel.inspectClips(selectedCode)
    }

    component LabelText: StyledTextLabel {
        horizontalAlignment: Text.AlignLeft
        textFormat: Text.PlainText
    }

    component CantaiButton: FlatButton {
        isNarrow: true
        margins: 9
        orientation: Qt.Horizontal
        navigation.panel: cantaiPanel
        drawFocusBorderInsideRect: true
    }

    component Surface: Rectangle {
        color: ui.theme.popupBackgroundColor
        border.color: ui.theme.strokeColor
        border.width: Math.max(1, ui.theme.borderWidth)
        radius: 5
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
                readonly property bool chosen: row === root.chosen || (!!entry && !!entry.phrase && entry.phrase.includes(root.selectedCode))
                readonly property var lane: root.lanes[index] || null
                readonly property bool missing: !!entry && !!lane && !root.existing[entry.code] && !queued
                function activate() {
                    if (!root.scoreBatch) {
                        root.openAt(index, true)
                    } else {
                        if (missing && !root.checking)
                            regionsModel.enqueueFragments(entry.phrase ? entry.phrase.filter(c => root.positions[c] === undefined) : [entry.code])
                        Qt.callLater(root.focusBatch)
                    }
                }
                readonly property var link: entry ? regionsModel.assignments[entry.code] : null
                readonly property bool resolved: !!link
                readonly property var position: root.scoreBatch && entry ? root.positions[entry.code] : root.phrasePosition(entry)
                readonly property bool queued: position !== undefined
                readonly property bool running: position === 0
                readonly property bool outdated: !root.checking && !!entry && (entry.phrase || [entry.code]).some(c => !!root.linkIssue(c))
                readonly property var place: root.placements[index] || null
                readonly property bool pill: !!place && (place.pill || (queued && place.room >= root.pillWidth))
                readonly property int voice: entry ? entry.voice : 1
                readonly property color ink: queued ? (running ? root.activeInk : root.waitingInk)
                                                    : outdated ? root.warningColor : entry ? entry.ink : ui.theme.accentColor
                x: modelData.box.x
                y: modelData.box.y
                width: modelData.box.width
                height: modelData.box.height
                z: chosen ? 2 : 1
                visible: !root.noteInputActive && !!entry && (root.scoreBatch || !entry.phrase || entry.phrase[0] === entry.code) && root.onScreen(modelData.box)
                Rectangle {
                    id: batchTarget
                    objectName: "cantaiBatchTarget" + band.index
                    visible: root.scoreBatch && !!band.lane && (band.missing || band.queued)
                    x: 1
                    width: Math.max(1, band.width - 2)
                    readonly property real step: band.height / (band.lane ? band.lane.cluster.count : 1)
                    y: (band.lane ? band.lane.lane : 0) * step
                    height: Math.max(1, step)
                    radius: 3
                    readonly property bool hot: band.missing && !root.checking && (batchHit.containsMouse || markerHit.containsMouse)
                    color: Qt.rgba(band.ink.r, band.ink.g, band.ink.b, hot ? 0.29 : 0.13)
                    border.width: hot ? 2 : 1
                    border.color: band.ink
                    MouseArea {
                        id: batchHit
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: band.queued ? Qt.ArrowCursor : root.checking ? Qt.BusyCursor : Qt.PointingHandCursor
                        onClicked: band.activate()
                    }
                }
                Rectangle {
                    anchors.fill: parent
                    visible: band.chosen
                    color: Qt.rgba(band.ink.r, band.ink.g, band.ink.b, 0.13)
                    border.width: 1
                    border.color: band.ink
                    radius: 2
                }
                Rectangle {
                    visible: !root.scoreBatch
                    height: band.chosen ? 3 : 1.5
                    width: parent.width
                    y: band.voice % 2 === 0 ? parent.height + 2 : -4
                    color: band.ink
                    opacity: band.queued || band.chosen ? 1 : (band.resolved ? 0.66 : 0.25)
                }
                Item {
                    id: marker
                    objectName: "cantaiMarker" + band.index
                    visible: !!band.place && (!root.scoreBatch || band.missing || band.queued)
                    x: band.place ? band.place.x - band.x : 0
                    y: band.place ? band.place.y - band.y - height / 2 : 0
                    width: band.pill ? root.pillWidth : 20
                    height: 20
                    Accessible.role: Accessible.Button
                    Accessible.name: band.entry ? qsTranslate("cantai", "%1, voice %2, %3").arg(band.entry.name).arg(band.voice).arg(band.entry.span)
                                     + (band.queued ? ", " + root.queueLabel(band.position)
                                        : band.missing ? ", " + qsTranslate("cantai", "New take") : "") : ""
                    Accessible.onPressAction: band.activate()
                    Rectangle {
                        anchors.centerIn: parent
                        width: band.pill ? parent.width : band.chosen || markerHit.containsMouse ? 20 : 17
                        height: band.pill ? 19 : width
                        radius: height / 2
                        color: band.queued || band.missing ? band.ink : band.outdated ? root.warningColor : !band.resolved ? "transparent"
                               : band.chosen ? Qt.darker(band.ink, 1.24) : band.ink
                        border.color: band.ink
                        border.width: band.queued || band.missing || band.resolved ? 0 : 1.7
                        LabelText {
                            anchors.centerIn: parent
                            visible: band.missing || (band.outdated && !band.queued)
                            text: band.missing ? "+" : "!"
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            color: band.missing ? "white" : ui.theme.popupBackgroundColor
                        }
                        LabelText {
                            anchors.centerIn: parent
                            visible: !band.missing && (band.queued || (band.pill && !band.outdated))
                            width: parent.width - 3
                            horizontalAlignment: Text.AlignHCenter
                            minimumPixelSize: 8
                            fontSizeMode: Text.HorizontalFit
                            text: band.queued ? (band.pill ? root.queueBadge(band.position) : band.running ? "▶" : String(band.position))
                                  : band.entry ? band.entry.code.slice(0,4).toLowerCase() + "…" : ""
                            color: "white"
                            font.pixelSize: root.smallSize
                            font.weight: Font.Bold
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            visible: !band.queued && !band.outdated && !band.pill && band.chosen && root.pinned
                            width: 6
                            height: 6
                            radius: 3
                            color: band.resolved ? "white" : band.ink
                        }
                    }
                    Rectangle {
                        anchors.left: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.labels && width >= 70
                        color: ui.theme.popupBackgroundColor
                        border.color: ui.theme.strokeColor
                        width: band.place ? Math.min(band.place.room - marker.width, Math.ceil(idMetrics.advanceWidth) + 14) : 0
                        height: 18
                        radius: 4
                        TextMetrics {
                            id: idMetrics
                            font: idText.font
                            text: idText.text
                        }
                        LabelText {
                            id: idText
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            font.pixelSize: root.smallSize
                            text: band.entry ? "V" + band.voice + "  " + band.entry.span + "  #" + band.entry.code : ""
                        }
                    }
                    MouseArea {
                        id: markerHit
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: root.scoreBatch && band.queued ? Qt.ArrowCursor : band.missing && root.checking ? Qt.BusyCursor : Qt.PointingHandCursor
                        onEntered: root.enterMarker(band.index)
                        onExited: root.exitMarker(band.index)
                        onClicked: band.activate()
                    }
                }
            }
        }
    }

    Surface {
        visible: buttons.visible
        anchors.fill: buttons
        anchors.margins: -4
    }

    Row {
        id: buttons
        objectName: "cantaiToolbar"
        // Keep the title, mode and batch action within reach before moving
        // secondary buttons to the menu. Measure the actual translated labels.
        readonly property real room: root.width - 2 * anchors.rightMargin
        readonly property bool tiny: room < modeButton.width + reviewButton.width + moreButton.width + 12 * ui.theme.bodyFont.pixelSize
        readonly property bool narrow: tiny || room < modeButton.width + batchButton.width + reviewButton.width
                                                   + moreButton.width + 4 * ui.theme.defaultButtonSize + 7 * spacing
        anchors.right: parent.right
        anchors.rightMargin: 16
        y: 12
        spacing: 3
        visible: regionsModel.hasCantai
        CantaiButton {
            id: modeButton
            navigation.order: 1
            text: regionsModel.manual ? qsTranslate("cantai", "Manual") : qsTranslate("cantai", "Auto")
            transparent: true
            visible: root.review
            enabled: !regionsModel.rendering
            onClicked: regionsModel.manual = !regionsModel.manual
            toolTipTitle: regionsModel.manual ? qsTranslate("cantai", "Manual synthesis") : qsTranslate("cantai", "Automatic synthesis")
            toolTipDescription: qsTranslate("cantai", "Manual mode plays only linked WAVs, including on export. Auto lets MuseSampler synthesize audio.")
        }
        CantaiButton {
            id: batchButton
            objectName: "cantaiScoreBatch"
            enabled: !root.noteInputActive
            navigation.order: 2
            icon: IconCode.PLUS
            visible: root.review
            text: buttons.tiny ? "" : qsTranslate("cantai", "Batch render")
            accentButton: root.scoreBatch
            toolTipTitle: qsTranslate("cantai", "Batch render")
            toolTipDescription: qsTranslate("cantai", "Click to queue · Esc to exit")
            onClicked: {
                root.dismiss()
                root.showList = false
                root.showStorage = false
                notice.expanded = false
                regionsModel.clearMessage()
                root.scoreBatch = !root.scoreBatch
                Qt.callLater(root.focusBatch)
            }
        }
        CantaiButton {
            id: selectionButton
            objectName: "cantaiSelectRange"
            navigation.order: 3
            icon: IconCode.FIT_SELECTION
            toolTipTitle: qsTranslate("cantai", "Generate audio for the selection")
            visible: root.review && !buttons.narrow
            accentButton: root.showList && root.rangeMode
            onClicked: function(mouse) { togglePanel(mouse) }
            function togglePanel(mouse) {
                root.scoreBatch = false
                const close = root.showList && root.rangeMode
                root.dismiss()
                root.showStorage = false
                root.showList = false
                if (!close) {
                    root.showRange(false)
                    if (!mouse && root.showList)
                        Qt.callLater(root.focusRow, 0)
                }
            }
        }
        CantaiButton {
            id: listButton
            objectName: "cantaiListButton"
            navigation.order: 4
            icon: IconCode.LIST
            accentButton: root.showList && !root.rangeMode
            toolTipTitle: qsTranslate("cantai", "Cantai fragments")
            toolTipDescription: root.checking ? qsTranslate("cantai", "Reading…")
                                : root.issueRows.length ? qsTranslate("cantai", "Review (%1)").arg(root.issueRows.length)
                                : qsTranslate("cantai", "Select missing passages or open a fragment to request another take.")
            visible: root.review && !buttons.narrow
            onClicked: function(mouse) { togglePanel(mouse) }
            function togglePanel(mouse) {
                root.dismiss()
                root.showStorage = false
                root.scoreBatch = false
                const open = !root.showList || root.rangeMode
                root.showList = false
                root.showList = open
                if (!mouse && root.showList)
                    Qt.callLater(root.focusRow, 0)
            }
        }
        CantaiButton {
            id: storageButton
            navigation.order: 5
            objectName: "cantaiStorageButton"
            icon: IconCode.WAVEFORM
            toolTipTitle: qsTranslate("cantai", "Review takes for this score")
            accentButton: root.showStorage && !storage.quick
            visible: root.review && !buttons.narrow
            onClicked: function(mouse) { togglePanel(mouse) }
            function togglePanel(mouse) {
                root.dismiss()
                root.showList = false
                notice.expanded = false
                regionsModel.clearMessage()
                root.scoreBatch = false
                if (storage.quick) {
                    storage.quick = false
                    return
                }
                root.showStorage = !root.showStorage
                if (!mouse && root.showStorage)
                    Qt.callLater(root.focusControl, storageClose)
            }
        }
        CantaiButton {
            id: gainButton
            objectName: "cantaiDynamics"
            navigation.order: 6
            visible: root.review && !buttons.narrow
            enabled: !root.noteInputActive
            icon: IconCode.DYNAMIC_FORTE
            accentButton: root.showGains
            toolTipTitle: qsTranslate("cantai", "Local playback dynamics")
            onClicked: function(mouse) { togglePanel(mouse) }
            function togglePanel(mouse) {
                root.dismiss()
                root.showList = false
                root.showStorage = false
                root.scoreBatch = false
                notice.expanded = false
                root.showGains = !root.showGains
                if (!mouse && root.showGains)
                    Qt.callLater(root.focusControl, gainClose)
            }
        }
        MenuButton {
            id: moreButton
            objectName: "cantaiOptions"
            visible: root.review
            navigation.panel: cantaiPanel
            navigation.order: 7
            navigation.accessible.name: toolTipTitle
            toolTipTitle: qsTranslate("cantai", "Cantai options")
            menuAlign: Qt.AlignRight
            menuModel: {
                const items = []
                if (buttons.narrow) {
                    items.push({ id: "selection", title: selectionButton.toolTipTitle, icon: selectionButton.icon },
                               { id: "list", title: listButton.toolTipTitle, icon: listButton.icon },
                               { id: "audio", title: storageButton.toolTipTitle, icon: storageButton.icon },
                               { id: "gains", title: gainButton.toolTipTitle, icon: gainButton.icon, enabled: gainButton.enabled },
                               {})
                }
                items.push({ id: "labels", title: qsTranslate("cantai", "Show fragment IDs"), checkable: true, checked: root.labels },
                           { id: "cleanup", title: qsTranslate("cantai", "Clean up inactive takes") + "…",
                             icon: IconCode.DELETE_TANK, enabled: !regionsModel.storageBusy })
                return items
            }
            onHandleMenuItem: function(itemId) {
                if (!visible)
                    return
                switch (itemId) {
                case "selection": selectionButton.togglePanel(null); break
                case "list": listButton.togglePanel(null); break
                case "audio": storageButton.togglePanel(null); break
                case "gains":
                    if (gainButton.enabled)
                        gainButton.togglePanel(null)
                    break
                case "labels": root.labels = !root.labels; break
                case "cleanup":
                    if (!regionsModel.storageBusy) {
                        root.dismiss()
                        root.showList = false
                        root.showStorage = false
                        notice.expanded = false
                        root.scoreBatch = false
                        storage.quick = true
                        root.showStorage = true
                        Qt.callLater(root.focusControl, storageClose)
                    }
                    break
                }
            }
        }
        CantaiButton {
            id: reviewButton
            navigation.order: 8
            icon: IconCode.AUDIO
            toolTipTitle: "Cantai"
            toolTipDescription: qsTranslate("cantai", "Show or hide controls. The count shows how many fragments have linked audio.")
            accentButton: root.review
            objectName: "cantaiReview"
            // Selection previews are diagnostics, not playable fragments.
            readonly property var passages: root.entries.filter(e => !e.previewOnly)
            readonly property int linked: passages.filter(e => !!regionsModel.assignments[e.code]).length
            text: "Cantai  " + (root.checking ? "…" : linked + "/" + passages.length)
            onClicked: {
                root.review = !root.review
                if (root.review) {
                    root.showList = root.entries.length === 0
                    regionsModel.refreshFragments()
                }
            }
        }
    }

    Surface {
        visible: root.scoreBatch && buttons.visible && !notice.visible
        anchors.right: buttons.right
        y: buttons.y + buttons.height + 5
        width: Math.min(root.width - 22, batchHint.implicitWidth + 24)
        height: batchHint.implicitHeight + 14
        LabelText {
            id: batchHint
            anchors.centerIn: parent
            width: parent.width - 24
            font.pixelSize: root.smallSize
            wrapMode: Text.WordWrap
            text: root.checking ? qsTranslate("cantai", "Reading…")
                                : qsTranslate("cantai", "Click to queue · Esc to exit")
        }
    }

    Surface {
        id: notice
        objectName: "cantaiStatus"
        z: 15
        visible: root.review && !root.showList && !root.showStorage && !root.showGains
                 && (regionsModel.rendering || !!feedback.text)
        anchors.right: buttons.right
        y: buttons.y + buttons.height + 5
        width: Math.min(Math.max(0, root.width - 22), 358 + Math.max(0, ui.theme.bodyFont.pixelSize - 12) * 12)
        height: contents.implicitHeight + 10
        readonly property int waiting: regionsModel.pending.length
        readonly property bool active: regionsModel.activeJob >= 0
        property bool expanded: false
        onWaitingChanged: if (!waiting) expanded = false

        MouseArea { anchors.fill: parent }
        Column {
            id: contents
            x: 6
            y: 5
            width: parent.width - 12
            spacing: 4
            Item {
                visible: regionsModel.rendering
                width: parent.width
                height: Math.max(statusActions.height, title.implicitHeight + 6)
                LabelText {
                    id: title
                    objectName: "cantaiJobTitle"
                    x: 4
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(0, statusActions.x - 10)
                    font.weight: Font.DemiBold
                    text: regionsModel.activeLabel || regionsModel.jobStatus || qsTranslate("cantai", "Preparing queue…")
                    elide: notice.expanded ? Text.ElideNone : Text.ElideMiddle
                    wrapMode: notice.expanded ? Text.WordWrap : Text.NoWrap
                }
                Row {
                    id: statusActions
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 5
                    LabelText {
                        id: progressText
                        objectName: "cantaiJobPercent"
                        visible: notice.active && !regionsModel.jobStatus && regionsModel.jobProgress > 0
                        height: ui.theme.defaultButtonSize
                        verticalAlignment: Text.AlignVCenter
                        font.weight: Font.DemiBold
                        color: root.linkedColor
                        text: regionsModel.jobProgress + "%"
                    }
                    CantaiButton {
                        objectName: "cantaiQueueToggle"
                        navigation.order: 14
                        visible: notice.waiting > 0
                        icon: notice.expanded ? IconCode.SMALL_ARROW_UP : IconCode.SMALL_ARROW_DOWN
                        text: qsTranslate("cantai", "Queue · %1").arg(notice.waiting)
                        toolTipTitle: text
                        toolTipDescription: regionsModel.activeLabel
                        accentButton: notice.expanded
                        onClicked: notice.expanded = !notice.expanded
                    }
                    CantaiButton {
                        objectName: "cantaiStopSingle"
                        navigation.order: 15
                        visible: !notice.waiting && notice.active
                        icon: IconCode.STOP
                        toolTipTitle: qsTranslate("cantai", "Stop")
                        property int pressedJob: -1
                        mouseArea.onPressed: pressedJob = regionsModel.activeJob
                        onClicked: {
                            if (!notice.waiting && (pressedJob < 0 || pressedJob === regionsModel.activeJob))
                                regionsModel.cancelRender()
                            pressedJob = -1
                        }
                    }
                }
            }
            Rectangle {
                objectName: "cantaiProgressTrack"
                visible: notice.active && regionsModel.jobProgress > 0
                height: 4
                width: parent.width - 8
                x: 4
                radius: 2
                color: root.tinted(root.linkedColor, 0.18)
                Rectangle {
                    objectName: "cantaiProgressFill"
                    height: parent.height
                    width: parent.width * regionsModel.jobProgress / 100
                    radius: 2
                    color: root.linkedColor
                }
            }
            Item {
                visible: notice.active && !!regionsModel.jobStatus
                width: parent.width
                height: Math.max(phase.implicitHeight + 3, retryOoh.visible ? retryOoh.height : 0)
                LabelText {
                    id: phase
                    x: 4
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - (retryOoh.visible ? retryOoh.width + 12 : 8)
                    text: regionsModel.jobStatus
                    font.pixelSize: root.smallSize
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                CantaiButton {
                    id: retryOoh
                    anchors.right: parent.right
                    navigation.order: 16
                    visible: regionsModel.offerNoOoh
                    text: qsTranslate("cantai", "Without Ooh")
                    accentButton: true
                    onClicked: regionsModel.retryNoOoh()
                }
            }
            ListView {
                id: queueView
                objectName: "cantaiQueue"
                visible: notice.expanded && notice.waiting > 0
                width: parent.width
                height: Math.min(Math.min(5, count) * rowHeight, Math.max(rowHeight, root.height - notice.y - 180))
                readonly property int rowHeight: ui.theme.defaultButtonSize + 4
                clip: true
                model: regionsModel.pending
                QQC.ScrollBar.vertical: StyledScrollBar {}
                delegate: Item {
                    required property string modelData
                    required property int index
                    width: queueView.width
                    height: queueView.rowHeight
                    LabelText {
                        x: 4
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - pendingActions.width - 22
                        elide: Text.ElideMiddle
                        text: "#" + (parent.index + 1) + "   " + parent.modelData
                    }
                    Row {
                        id: pendingActions
                        readonly property int position: parent.index
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4
                        CantaiButton {
                            navigation.order: 20 + pendingActions.position * 2
                            visible: pendingActions.position > 0
                            icon: IconCode.ARROW_UP
                            toolTipTitle: qsTranslate("cantai", "Move to front")
                            toolTipDescription: pendingActions.parent.modelData
                            onClicked: regionsModel.promotePending(pendingActions.position)
                        }
                        CantaiButton {
                            navigation.order: 21 + pendingActions.position * 2
                            icon: IconCode.CROSS
                            toolTipTitle: qsTranslate("cantai", "Remove request from queue")
                            toolTipDescription: pendingActions.parent.modelData
                            onClicked: regionsModel.removePending(pendingActions.position)
                        }
                    }
                }
            }
            Flow {
                visible: queueView.visible
                width: parent.width
                spacing: 5
                CantaiButton {
                    id: skipButton
                    visible: notice.active
                    navigation.order: 17
                    objectName: "cantaiSkipActive"
                    property int pressedJob: -1
                    text: qsTranslate("cantai", "Skip this request")
                    mouseArea.onPressed: pressedJob = regionsModel.activeJob
                    onClicked: {
                        regionsModel.skipActive(pressedJob < 0 ? regionsModel.activeJob : pressedJob)
                        pressedJob = -1
                    }
                }
                CantaiButton {
                    objectName: "cantaiStopAll"
                    navigation.order: 18
                    text: qsTranslate("cantai", "Stop all")
                    icon: IconCode.STOP
                    iconColor: root.destructiveColor
                    onClicked: regionsModel.cancelRender()
                }
            }
            Item {
                visible: !!feedback.text
                width: parent.width
                height: Math.max(feedback.implicitHeight + 6, closeNotice.height)
                LabelText {
                    id: feedback
                    objectName: "cantaiFeedback"
                    x: 4
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(0, closeNotice.x - 10)
                    text: regionsModel.message || (root.audioOpen && regionsModel.clipError && !clipPanel.expanded ? regionsModel.clipStatus : "")
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                CantaiButton {
                    id: closeNotice
                    navigation.order: 19
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    icon: IconCode.CROSS
                    toolTipTitle: qsTranslate("cantai", "Close")
                    onClicked: {
                        if (regionsModel.message)
                            regionsModel.clearMessage()
                        else
                            root.dismiss()
                    }
                }
            }
        }
    }

    Surface {
        id: gains
        objectName: "cantaiGainPanel"
        visible: root.review && root.showGains && regionsModel.hasCantai
        z: 17
        anchors.right: buttons.right
        y: buttons.y + buttons.height + 6
        width: Math.min(380, Math.max(0, root.width - 32))
        height: Math.max(0, Math.min(root.height - y - 12, 104 + fields.implicitHeight))
        clip: true
        readonly property var profile: regionsModel.gainProfile
        property var original: []
        onVisibleChanged: {
            if (visible) {
                original = Array.from(profile.levels)
                scroller.contentItem.contentY = 0
            }
        }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: function(e) { e.accepted = true }
        }
        LabelText {
            x: 14
            y: 13
            width: parent.width - 65
            font: ui.theme.bodyBoldFont
            text: qsTranslate("cantai", "Local playback dynamics")
        }
        CantaiButton {
            id: gainClose
            objectName: "cantaiGainClose"
            navigation.order: cantaiPanel.contentOrder
            anchors.right: parent.right
            anchors.rightMargin: 8
            y: 7
            icon: IconCode.CROSS
            toolTipTitle: qsTranslate("cantai", "Close")
            onClicked: function(mouse) {
                root.showGains = false
                if (!mouse)
                    root.focusControl(gainButton)
            }
        }
        QQC.ScrollView {
            id: scroller
            x: 14
            y: 44
            width: parent.width - 22
            height: Math.max(0, parent.height - 98)
            contentWidth: availableWidth
            contentHeight: fields.implicitHeight
            clip: true
            QQC.ScrollBar.horizontal.policy: QQC.ScrollBar.AlwaysOff
            Column {
                id: fields
                width: scroller.availableWidth - 10
                spacing: 6
                Repeater {
                    model: ["pp", "p", "mp", "mf", "f", "ff"]
                    delegate: Item {
                        id: dyn
                        required property int index
                        required property string modelData
                        readonly property real db: gains.profile.levels[index]
                        width: fields.width
                        height: 32
                        LabelText {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 34
                            font: ui.theme.bodyBoldFont
                            text: dyn.modelData
                        }
                        StyledSlider {
                            objectName: "cantaiGainSlider" + dyn.index
                            anchors.verticalCenter: parent.verticalCenter
                            x: 36
                            width: Math.max(0, numberBox.x - x - 12)
                            navigation.panel: cantaiPanel
                            navigation.order: cantaiPanel.contentOrder + 1 + 2 * dyn.index
                            navigation.accessible.name: dyn.modelData + " (dB)"
                            from: -48
                            to: 0
                            stepSize: 0.5
                            snapMode: QQC.Slider.SnapAlways
                            value: dyn.db
                            onMoved: gains.profile.adjust(dyn.index, value)
                        }
                        IncrementalPropertyControl {
                            id: numberBox
                            objectName: "cantaiGainNumber" + dyn.index
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            width: 99
                            navigation.panel: cantaiPanel
                            navigation.order: cantaiPanel.contentOrder + 2 + 2 * dyn.index
                            navigation.accessible.name: dyn.modelData + " (dB)"
                            currentValue: dyn.db
                            minValue: -48
                            maxValue: 0
                            decimals: 1
                            step: 0.5
                            measureUnitsSymbol: "dB"
                            onValueEditingFinished: function(db) { gains.profile.adjust(dyn.index, db) }
                        }
                    }
                }
                LabelText {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    color: gains.profile.saveError ? root.destructiveColor : ui.theme.fontPrimaryColor
                    text: gains.profile.saveError
                          ? qsTranslate("cantai", "Could not save. Changes apply only to this session.")
                          : qsTranslate("cantai", "All scores · Saved automatically")
                }
            }
        }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 10
            spacing: 6
            CantaiButton {
                navigation.order: cantaiPanel.contentOrder + 13
                visible: gains.profile.saveError
                text: qsTranslate("cantai", "Retry")
                onClicked: gains.profile.flush()
            }
            CantaiButton {
                objectName: "cantaiGainUndo"
                navigation.order: cantaiPanel.contentOrder + 14
                text: qsTranslate("cantai", "Undo changes")
                enabled: gains.original.some((db, i) => db !== gains.profile.levels[i])
                onClicked: gains.profile.restore(gains.original)
            }
            CantaiButton {
                objectName: "cantaiGainReset"
                navigation.order: cantaiPanel.contentOrder + 15
                text: qsTranslate("cantai", "Defaults")
                onClicked: gains.profile.reset()
            }
        }
    }

    Surface {
        id: storage
        readonly property int footerOrder: cantaiPanel.contentOrder + 5 + 2 * takesView.count
        objectName: "cantaiStorage"
        visible: root.review && root.showStorage && regionsModel.hasCantai
        z: 16
        anchors.right: buttons.right
        y: buttons.y + buttons.height + 6
        width: Math.min(405, Math.max(0, root.width - 32))
        height: Math.max(0, Math.min(root.height - y - 16, 580, quick ? Math.max(175, 111 + cleanupText.implicitHeight) : historyOpen ? 480 : 204 + Math.max(94, takesView.contentHeight)))

        clip: true
        property var selected: []
        property bool quick: false
        readonly property var inactive: quick && history.cleanupReady ? rows.filter(r => r.inactive) : []
        readonly property int withoutBackup: inactive.filter(r => !r.replacement).length
        readonly property bool canPurge: quick && !busy && !regionsModel.storageStatus && inactive.length > 0
        property bool confirming: false
        property bool candidatesOnly: false
        property bool historyOpen: false
        property bool diskOpen: false
        property bool orphanView: false
        property bool locationView: false
        property string origin: ""
        property string action: ""
        property var pending: ({})
        readonly property var history: regionsModel.linkHistory
        readonly property var rows: regionsModel.storageRows
        readonly property var eligible: rows.filter(r => !r.reason)
        readonly property var chosen: eligible.filter(r => selected.includes(r.take))
        readonly property bool busy: regionsModel.storageBusy
        function size(bytes) {
            return bytes < 1000000000 ? (bytes / 1000000).toFixed(2) + " MB" : (bytes / 1000000000).toFixed(2) + " GB"
        }
        function summary(items) {
            const files = items.reduce((n, r) => n + r.files.length, 0)
            return qsTranslate("cantai", "Takes: %1").arg(items.length) + " · " + files + " WAV · "
                   + size(items.reduce((n, r) => n + r.bytes, 0))
        }
        function reset() {
            selected = []
            confirming = false
            candidatesOnly = false
            orphanView = false
            locationView = false
            origin = ""
            action = ""
        }
        onVisibleChanged: {
            historyOpen = false
            diskOpen = false
            reset()
            if (visible)
                regionsModel.inspectStorage()
            else
                quick = false
        }
        Connections {
            target: regionsModel
            function onStorageChanged() {
                if ((!regionsModel.storageRows.length && !storage.diskOpen) || regionsModel.storageBusy || !storage.history.disk)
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
            font: ui.theme.largeBodyBoldFont
            text: storage.quick ? qsTranslate("cantai", "Clean up inactive takes")
                : storage.locationView ? qsTranslate("cantai", "Locations")
                : storage.orphanView ? qsTranslate("cantai", "Orphaned takes")
                : storage.diskOpen ? qsTranslate("cantai", "Local audio")
                : storage.historyOpen ? qsTranslate("cantai", "Scores and links") : storage.confirming ? qsTranslate("cantai", "Review selection") : qsTranslate("cantai", "Takes in this score")
        }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: 10
            y: 10
            spacing: 6
            CantaiButton {
                navigation.order: cantaiPanel.contentOrder
                visible: !storage.confirming && !storage.canPurge
                text: qsTranslate("cantai", "Refresh")
                enabled: !storage.busy

                onClicked: regionsModel.inspectStorage()
            }
            CantaiButton {
                id: storageClose
                navigation.order: cantaiPanel.contentOrder + 1
                icon: IconCode.CROSS
                toolTipTitle: qsTranslate("cantai", "Close")
                onClicked: function(mouse) {
                    const opener = storage.quick ? moreButton : storageButton
                    root.showStorage = false
                    if (!mouse)
                        root.focusControl(opener)
                }
            }
        }
        QQC.ScrollView {
            id: cleanupScroll
            x: 14
            y: 49
            width: parent.width - 28
            height: Math.max(0, parent.height - y - 53)
            visible: storage.quick
            clip: true
            contentWidth: availableWidth
            contentHeight: cleanupText.implicitHeight
            QQC.ScrollBar.vertical: StyledScrollBar { policy: QQC.ScrollBar.AsNeeded }
            Column {
                id: cleanupText
                width: cleanupScroll.availableWidth - 10
                spacing: 10
                LabelText {
                    visible: !!text
                    width: parent.width
                    font: ui.theme.bodyBoldFont
                    elide: Text.ElideRight
                    text: (Array.from(storage.history.scores || []).find(s => s.current) || {}).name || ""
                }
                LabelText {
                    objectName: "cantaiCleanupSummary"
                    width: parent.width
                    font: ui.theme.bodyBoldFont
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    text: regionsModel.storageStatus || (!storage.history.cleanupReady
                          ? qsTranslate("cantai", "Open the saved full score with active links and refresh. Shared or incomplete inventories cannot be cleaned.")
                          : storage.inactive.length ? storage.summary(storage.inactive)
                          : qsTranslate("cantai", "No inactive takes can be removed."))
                }
                LabelText {
                    visible: storage.canPurge
                    width: parent.width
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    text: qsTranslate("cantai", "Active takes, favorites, protected or shared audio and saved links will be kept.")
                }
                LabelText {
                    visible: storage.canPurge && storage.withoutBackup > 0
                    width: parent.width
                    color: root.warningColor
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    text: qsTranslate("cantai", "%1 takes have no direct replacement. Undoing edits may require new audio.").arg(storage.withoutBackup)
                }
                LabelText {
                    visible: storage.canPurge
                    width: parent.width
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    text: qsTranslate("cantai", "Empty the Windows Recycle Bin to free up disk space.")
                }
            }
        }
        Row {
            visible: storage.quick
            anchors.right: parent.right
            anchors.rightMargin: 12
            y: parent.height - 41
            spacing: 8
            CantaiButton {
                navigation.order: cantaiPanel.contentOrder + 2
                text: storage.canPurge ? qsTranslate("cantai", "Cancel") : qsTranslate("cantai", "Close")
                onClicked: root.showStorage = false
            }
            CantaiButton {
                objectName: "cantaiConfirmCleanup"
                navigation.order: cantaiPanel.contentOrder + 3
                visible: storage.canPurge
                icon: IconCode.DELETE_TANK
                iconColor: root.destructiveColor
                text: qsTranslate("cantai", "Move to Recycle Bin")
                onClicked: {
                    if (!storage.canPurge)
                        return
                    const ids = storage.inactive.map(row => row.take)
                    storage.quick = false
                    regionsModel.trashInactive(ids)
                }
            }
        }
        Item {
            anchors.fill: parent
            visible: !storage.historyOpen && !storage.quick
            LabelText {
                x: 14
                y: 44
                width: parent.width - 28
                color: ui.theme.fontPrimaryColor
                visible: storage.rows.length > 0 || !regionsModel.storageStatus
                text: storage.summary(storage.confirming ? storage.chosen : storage.rows)
            }
            Row {
                x: 12
                y: 69
                visible: !storage.confirming && !storage.busy && storage.rows.length > 0
                spacing: 6
                CantaiButton {
                    navigation.order: cantaiPanel.contentOrder + 2
                    text: qsTranslate("cantai", "All")
                    accentButton: !storage.candidatesOnly
                    onClicked: storage.candidatesOnly = false
                }
                CantaiButton {
                    navigation.order: cantaiPanel.contentOrder + 3
                    text: qsTranslate("cantai", "Removable · %1").arg(storage.eligible.length)
                    accentButton: storage.candidatesOnly
                    onClicked: storage.candidatesOnly = true
                }
                CantaiButton {
                    navigation.order: cantaiPanel.contentOrder + 4
                    visible: storage.eligible.length > 0
                    text: storage.chosen.length === storage.eligible.length ? qsTranslate("cantai", "Deselect all") : qsTranslate("cantai", "Select all")
                    onClicked: storage.selected = storage.chosen.length === storage.eligible.length ? [] : storage.eligible.map(r => r.take)
                }
            }
            LabelText {
                x: 14
                y: 67
                visible: storage.confirming
                width: parent.width - 28
                color: root.warningColor
                text: qsTranslate("cantai", "All layers of these takes will go to the Recycle Bin.")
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
                QQC.ScrollBar.vertical: StyledScrollBar { policy: QQC.ScrollBar.AsNeeded }
                delegate: ListItemBlank {
                    id: takeRow
                    objectName: "cantaiTake" + index
                    navigation.panel: cantaiPanel
                    navigation.order: cantaiPanel.contentOrder + 5 + index * 2
                    navigation.accessible.name: modelData.title + " " + modelData.take.slice(2, 8) + " " + modelData.reason
                    onNavigationActivated: takesView.positionViewAtIndex(takeRow.index, ListView.Contain)
                    required property var modelData
                    required property int index
                    function toggle() {
                        if (allowed)
                            storage.selected = picked ? storage.selected.filter(t => t !== modelData.take)
                                                      : storage.selected.concat([modelData.take])
                    }
                    readonly property bool picked: storage.selected.includes(modelData.take)
                    readonly property bool allowed: !modelData.reason && !storage.confirming && !storage.busy
                    readonly property int fragment: root.entries.findIndex(e => e.code === modelData.code)
                    width: takesView.width - 8
                    height: 67 + (storage.confirming ? names.implicitHeight + 4 : 0)
                    normalColor: ui.theme.backgroundPrimaryColor
                    isSelected: picked
                    hint: storage.confirming ? "" : modelData.title + " · " + modelData.take + "\n" + names.text
                    onClicked: takeRow.toggle()
                    radius: 6
                    CheckBox {
                        x: 7
                        y: 10
                        visible: !takeRow.modelData.reason
                        checked: takeRow.picked
                        enabled: takeRow.allowed
                        navigation.enabled: false
                        onClicked: takeRow.toggle()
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
                        font.pixelSize: root.smallSize
                        color: ui.theme.fontPrimaryColor
                        text: "#" + takeRow.modelData.code.slice(0, 4) + " · " + takeRow.modelData.take.slice(2, 8)
                              + " · " + takeRow.modelData.date + (takeRow.modelData.noOoh ? " · " + qsTranslate("cantai", "Without Ooh") : "")
                    }
                    LabelText {
                        x: 35
                        y: 43
                        width: parent.width - 74
                        color: takeRow.modelData.reason ? root.linkedColor : root.warningColor
                        text: takeRow.modelData.reason || regionsModel.outdated[takeRow.modelData.take]
                              || qsTranslate("cantai", "Unlinked alternative")
                    }
                    LabelText {
                        id: names
                        x: 35
                        y: 63
                        visible: storage.confirming
                        width: parent.width - 42
                        color: ui.theme.fontPrimaryColor
                        font.pixelSize: root.smallSize
                        text: takeRow.modelData.files.map(w => w.file + ".wav").join("\n")
                    }
                    CantaiButton {
                        navigation.order: cantaiPanel.contentOrder + 6 + takeRow.index * 2
                        visible: !storage.confirming && takeRow.fragment >= 0
                        anchors.right: parent.right
                        anchors.rightMargin: 7
                        y: 30
                        icon: IconCode.CHEVRON_RIGHT
                        toolTipTitle: qsTranslate("cantai", "Open fragment")
                        onClicked: function(mouse) {
                            root.showStorage = false
                            root.openFromList(takeRow.fragment, mouse ? null : storageButton)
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
                text: storage.candidatesOnly ? qsTranslate("cantai", "No takes can be removed in bulk.") : qsTranslate("cantai", "This score has no individual takes with WAV files yet.")
            }
            LabelText {
                x: 14
                y: parent.height - 80
                width: parent.width - 28
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                color: ui.theme.fontPrimaryColor
                text: storage.confirming ? qsTranslate("cantai", "Empty the Windows Recycle Bin to free up disk space.")
                      : regionsModel.storageStatus && (storage.busy || !storage.chosen.length) ? regionsModel.storageStatus
                      : storage.chosen.length ? storage.summary(storage.chosen)
                      : storage.eligible.length ? qsTranslate("cantai", "Select takes to discard.")
                      : storage.rows.length ? qsTranslate("cantai", "No removable alternatives.") : qsTranslate("cantai", "Only on-demand takes are shown.")
            }
            Row {
                anchors.right: parent.right
                anchors.rightMargin: 12
                y: parent.height - 40
                spacing: 6
                CantaiButton {
                    navigation.order: storage.footerOrder
                    visible: storage.confirming
                    text: qsTranslate("cantai", "Back")
                    onClicked: storage.confirming = false
                }
                CantaiButton {
                    navigation.order: storage.footerOrder + 1
                    objectName: "cantaiReviewBatch"
                    visible: storage.chosen.length > 0 && !storage.confirming
                    text: qsTranslate("cantai", "Review selection")
                    accentButton: true
                    onClicked: storage.confirming = true
                }
                CantaiButton {
                    navigation.order: storage.footerOrder + 2
                    objectName: "cantaiConfirmBatch"
                    visible: storage.confirming
                    text: qsTranslate("cantai", "Move to Recycle Bin")
                    icon: IconCode.DELETE_TANK
                    iconColor: root.destructiveColor
                    onClicked: {
                        const ids = storage.chosen.map(r => r.take)
                        storage.confirming = false
                        storage.selected = []
                        regionsModel.trashTakes(ids)
                    }
                }
            }
        }
        CantaiButton {
            id: storageLinks
            objectName: "cantaiLinks"
            navigation.order: storage.footerOrder + 3
            x: 12
            y: parent.height - 40
            visible: !storage.confirming && !storage.action && !storage.quick
            text: storage.historyOpen ? qsTranslate("cantai", "Back") : qsTranslate("cantai", "Links")
            onClicked: {
                if (storage.orphanView || storage.locationView) {
                    storage.reset()
                    return
                }
                storage.reset()
                storage.diskOpen = false
                storage.historyOpen = !storage.historyOpen
            }
        }
        CantaiButton {
            objectName: "cantaiDisk"
            navigation.order: storage.footerOrder + 4
            anchors.left: storageLinks.right
            anchors.leftMargin: 6
            y: parent.height - 40
            visible: !storage.historyOpen && !storage.confirming && !storage.chosen.length && !storage.quick
            enabled: !storage.busy && !!storage.history.disk
            text: qsTranslate("cantai", "Disk")
            onClicked: {
                storage.reset()
                storage.diskOpen = true
                storage.historyOpen = true
            }
        }
        CantaiButton {
            objectName: "cantaiLocations"
            navigation.order: storage.footerOrder + 4
            visible: storage.historyOpen && !storage.locationView && !storage.orphanView && !storage.action
                     && !!locations.rows.length
            enabled: !storage.busy
            anchors.left: storageLinks.right
            anchors.leftMargin: 6
            y: parent.height - 40
            text: qsTranslate("cantai", "Locations")
            onClicked: {
                storage.reset()
                storage.locationView = true
                locations.onlyIssues = locations.pending.length > 0
            }
        }
        Item {
            id: locations
            anchors.fill: parent
            visible: storage.locationView
            property bool onlyIssues: false
            readonly property var rows: (storage.history.disk || {}).locations || []
            readonly property var pending: rows.filter(r => r.review)
            Row {
                x: 12
                y: 46
                spacing: 5
                CantaiButton {
                    objectName: "cantaiPendingLocations"
                    navigation.order: storage.footerOrder + 5
                    text: qsTranslate("cantai", "Review (%1)").arg(locations.pending.length)
                    accentButton: locations.onlyIssues
                    onClicked: locations.onlyIssues = true
                }
                CantaiButton {
                    objectName: "cantaiAllLocations"
                    navigation.order: storage.footerOrder + 6
                    text: qsTranslate("cantai", "All") + " (" + locations.rows.length + ")"
                    accentButton: !locations.onlyIssues
                    onClicked: locations.onlyIssues = false
                }
            }
            ListView {
                id: locationList
                objectName: "cantaiLocationList"
                x: 12
                y: 86
                width: parent.width - 24
                height: Math.max(0, locationHelp.y - y - 10)
                clip: true
                spacing: 5
                boundsBehavior: Flickable.StopAtBounds
                QQC.ScrollBar.vertical: StyledScrollBar { policy: QQC.ScrollBar.AsNeeded }
                model: visible ? (locations.onlyIssues ? locations.pending : locations.rows) : []
                onModelChanged: positionViewAtBeginning()
                delegate: ListItemBlank {
                    id: locationRow
                    required property var modelData
                    required property int index
                    navigation.panel: cantaiPanel
                    navigation.order: storage.footerOrder + 7 + index
                    property bool showFullId: false
                    onClicked: showFullId = !showFullId
                    navigation.accessible.name: locationName.text + ", " + locationState.text + ", " + evidence.text
                    onNavigationActivated: locationList.positionViewAtIndex(index, ListView.Contain)
                    width: locationList.width - 10
                    height: evidence.y + evidence.implicitHeight + 9
                    radius: 5
                    normalColor: ui.theme.backgroundPrimaryColor
                    LabelText {
                        id: locationName
                        x: 9
                        y: 7
                        width: parent.width - 18
                        font: ui.theme.bodyBoldFont
                        elide: Text.ElideMiddle
                        text: (locationRow.modelData.current ? "● " : "") + locationRow.modelData.name
                    }
                    LabelText {
                        id: locationState
                        x: 9
                        y: locationName.y + locationName.implicitHeight + 4
                        width: parent.width - 18
                        color: locationRow.modelData.review ? root.warningColor : ui.theme.fontPrimaryColor
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                        text: locationRow.modelData.status + (locationRow.modelData.shared ? " · " + qsTranslate("cantai", "Shared ID") : "")
                    }
                    LabelText {
                        id: evidence
                        x: 9
                        y: locationState.y + locationState.implicitHeight + 4
                        width: parent.width - 18
                        font.pixelSize: root.smallSize
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                        text: qsTranslate("cantai", "ID %1 · Path %2 · Snapshots %3")
                              .arg(locationRow.showFullId ? locationRow.modelData.score : locationRow.modelData.score.slice(0, 8))
                              .arg(locationRow.showFullId ? locationRow.modelData.path : locationRow.modelData.path.slice(0, 8))
                              .arg(locationRow.modelData.snapshots)
                    }
                }
            }
            LabelText {
                id: locationHelp
                x: 14
                y: parent.height - 52 - implicitHeight
                width: parent.width - 28
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: locations.onlyIssues && !locations.pending.length ? qsTranslate("cantai", "No locations to review.")
                      : qsTranslate("cantai", "Open the original score at its old path to identify it. Shared or uncertain origins stay protected.")
            }
        }
        Item {
            id: diskPage
            visible: storage.diskOpen && !storage.locationView
            anchors.fill: parent
            readonly property var lost: (disk.details || []).filter(r => r.kind === "lost")
            readonly property var origins: {
                const values = [{ text: qsTranslate("cantai", "All scores"), value: "" }]
                const seen = new Set()
                for (const row of lost) {
                    const key = row.origin ? "score/" + row.origin : "shared"
                    if (seen.has(key))
                        continue
                    seen.add(key)
                    const label = row.origin ? (row.title ? row.title + " · " : "") + row.origin.slice(0, 8)
                                             : qsTranslate("cantai", "Multiple scores")
                    values.push({ text: label, value: key })
                }
                return values
            }
            readonly property var filtered: lost.filter(r => !storage.origin
                || storage.origin === (r.origin ? "score/" + r.origin : "shared"))
            readonly property var removable: filtered.filter(r => r.removable)
            readonly property var picked: removable.filter(r => storage.selected.includes(r.id))
            function summary() {
                return qsTranslate("cantai", "Takes: %1").arg(picked.length) + " · "
                    + picked.reduce((sum, r) => sum + r.files, 0) + " WAV · "
                    + storage.size(picked.reduce((sum, r) => sum + r.bytes, 0))
            }
            readonly property var disk: storage.history.disk || ({})
            function entry(title, value) {
                return { title: title, summary: (value.folders !== undefined ? qsTranslate("cantai", "Takes: %1").arg(value.folders) + " · " : "")
                         + value.files + " WAV · " + storage.size(value.bytes) }
            }
            function items() {
                if (!disk.total)
                    return []
                const rows = [
                    entry(qsTranslate("cantai", "All cached WAV files"), { files: disk.total.files, bytes: disk.total.bytes }),
                    entry(qsTranslate("cantai", "Registered takes"), disk.registered),
                    entry(disk.generation ? qsTranslate("cantai", "Unknown origin")
                                          : qsTranslate("cantai", "No registered reference"), disk.unknown),
                    entry(qsTranslate("cantai", "Retained without a fragment"), disk.held),
                    entry(qsTranslate("cantai", "General cache"), { files: disk.general.files, bytes: disk.general.bytes }),
                    { title: qsTranslate("cantai", "Requests without WAV files: %1").arg(disk.missing), summary: "" },
                    { title: qsTranslate("cantai", "Removable in this score"), summary: storage.summary(storage.eligible) }
                ]
                if (disk.generation) {
                    rows.splice(2, 0, entry(qsTranslate("cantai", "Shared or previous links"), disk.shared),
                                entry(qsTranslate("cantai", "Lost references to review"), disk.lost))
                    rows.push({ title: qsTranslate("cantai", "Local inventory · Scan %1").arg(disk.generation), summary: "" })
                }
                for (const item of disk.details) {
                    if (item.kind === "lost")
                        continue
                    const status = item.kind === "lost" ? qsTranslate("cantai", "Lost link")
                                 : item.kind === "shared" ? qsTranslate("cantai", "Shared")
                                 : item.kind === "held" || item.retained ? qsTranslate("cantai", "Protected")
                                 : qsTranslate("cantai", "Unknown origin")
                    const row = entry(status + " · " + item.id, { files: item.files, bytes: item.bytes })
                    row.scores = item.scores || ""
                    rows.push(row)
                }
                return rows
            }
            ListView {
                objectName: "cantaiDiskSummary"
                x: 12
                y: 48
                width: parent.width - 24
                height: Math.max(0, parent.height - y - 110)
                clip: true
                spacing: 4
                boundsBehavior: Flickable.StopAtBounds
                QQC.ScrollBar.vertical: StyledScrollBar { policy: QQC.ScrollBar.AsNeeded }
                model: parent.visible && !storage.orphanView ? parent.items() : []
                delegate: Rectangle {
                    id: diskRow
                    required property var modelData
                    width: ListView.view.width - 10
                    height: modelData.scores ? 53 + scoreNames.implicitHeight : modelData.summary ? 48 : 27
                    radius: 5
                    color: ui.theme.backgroundPrimaryColor
                    LabelText {
                        x: 8
                        y: 4
                        width: parent.width - 16
                        font: ui.theme.bodyBoldFont
                        elide: Text.ElideRight
                        text: diskRow.modelData.title
                    }
                    LabelText {
                        x: 8
                        y: 25
                        width: parent.width - 16
                        visible: !!diskRow.modelData.summary
                        text: diskRow.modelData.summary
                    }
                    LabelText {
                        id: scoreNames
                        x: 8
                        y: 47
                        width: parent.width - 16
                        visible: !!text
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                        textFormat: Text.PlainText
                        text: diskRow.modelData.scores || ""
                    }
                }
            }
            CantaiButton {
                objectName: "cantaiOpenOrphans"
                navigation.order: storage.footerOrder + 5
                visible: !storage.orphanView && diskPage.lost.length > 0
                enabled: !storage.busy
                anchors.right: parent.right
                anchors.rightMargin: 12
                y: parent.height - 40
                text: qsTranslate("cantai", "Orphaned takes") + " · " + diskPage.lost.length
                onClicked: {
                    storage.reset()
                    storage.orphanView = true
                }
            }
            StyledDropdown {
                id: originFilter
                objectName: "cantaiOrphanScope"
                x: 12
                y: 47
                width: parent.width - 24
                visible: storage.orphanView && !storage.confirming && diskPage.origins.length > 2
                navigation.name: "CantaiOrphanScope"
                navigation.panel: cantaiPanel
                navigation.order: storage.footerOrder + 6
                model: diskPage.origins
                currentIndex: diskPage.origins.findIndex(option => option.value === storage.origin)
                onActivated: function(index, value) {
                    if (storage.confirming || storage.busy || value === storage.origin)
                        return
                    storage.selected = []
                    storage.origin = value
                    orphanList.positionViewAtBeginning()
                }
            }
            ListView {
                id: orphanList
                visible: storage.orphanView
                x: 12
                y: originFilter.visible ? originFilter.y + originFilter.height + 7 : 48
                width: parent.width - 24
                height: Math.max(0, parent.height - y - 116)
                clip: true
                spacing: 5
                boundsBehavior: Flickable.StopAtBounds
                QQC.ScrollBar.vertical: StyledScrollBar { policy: QQC.ScrollBar.AsNeeded }
                model: !visible ? [] : storage.confirming ? diskPage.picked : diskPage.filtered
                delegate: ListItemBlank {
                    id: orphanRow
                    required property var modelData
                    required property int index
                    objectName: "cantaiOrphan" + index
                    navigation.panel: cantaiPanel
                    navigation.order: storage.footerOrder + 7 + index
                    navigation.accessible.name: origins.text + " " + details.text
                    onNavigationActivated: orphanList.positionViewAtIndex(index, ListView.Contain)
                    readonly property bool picked: storage.selected.includes(modelData.id)
                    readonly property bool allowed: !!modelData.removable && !storage.busy && !storage.confirming
                    width: orphanList.width - 9
                    height: origins.implicitHeight + details.implicitHeight + 20
                    radius: 5
                    normalColor: ui.theme.backgroundPrimaryColor
                    isSelected: picked
                    function toggle() {
                        if (allowed)
                            storage.selected = picked ? storage.selected.filter(id => id !== modelData.id)
                                                      : storage.selected.concat([modelData.id])
                    }
                    onClicked: toggle()
                    CheckBox {
                        x: 6
                        y: 8
                        enabled: orphanRow.allowed
                        checked: orphanRow.picked
                        navigation.enabled: false
                        onClicked: orphanRow.toggle()
                    }
                    LabelText {
                        id: origins
                        x: 34
                        y: 7
                        width: parent.width - x - 6
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                        font: ui.theme.bodyBoldFont
                        text: orphanRow.modelData.scores
                    }
                    LabelText {
                        id: details
                        x: origins.x
                        y: origins.y + origins.implicitHeight + 4
                        width: origins.width
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                        text: orphanRow.modelData.id + " · " + orphanRow.modelData.files + " WAV · "
                            + storage.size(orphanRow.modelData.bytes)
                            + (orphanRow.modelData.removable ? "" : " · " + (orphanRow.modelData.reason || qsTranslate("cantai", "Unverified")))
                    }
                }
            }
            LabelText {
                x: 14
                y: parent.height - 109
                width: parent.width - 28
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: storage.orphanView && diskPage.picked.length ? diskPage.summary() + "\n"
                    + (storage.confirming ? qsTranslate("cantai", "Other profiles may still use these WAVs. Move them to the Recycle Bin?") : "")
                    : regionsModel.storageStatus || (parent.disk.unavailable
                      ? qsTranslate("cantai", "History unavailable. Refresh before cleanup.")
                      : storage.orphanView ? qsTranslate("cantai", "Only verified takes without links in this profile can be selected.")
                      : parent.disk.generation
                      ? qsTranslate("cantai", "Shared takes are included in registered takes.")
                      : parent.disk.partial
                      ? qsTranslate("cantai", "Incomplete scan. Refresh before reviewing takes.")
                      : qsTranslate("cantai", "Read only. Missing references do not prove a take is unused. Review alternatives in each score."))
            }
            Row {
                anchors.right: parent.right
                anchors.rightMargin: 12
                y: parent.height - 40
                spacing: 6
                visible: storage.orphanView
                CantaiButton {
                    navigation.order: storage.footerOrder + 7 + orphanList.count
                    visible: storage.confirming || diskPage.removable.length > 1
                    text: storage.confirming ? qsTranslate("cantai", "Cancel")
                          : diskPage.picked.length === diskPage.removable.length ? qsTranslate("cantai", "Deselect all")
                          : qsTranslate("cantai", "Select all")
                    onClicked: {
                        if (storage.confirming)
                            storage.confirming = false
                        else
                            storage.selected = diskPage.picked.length === diskPage.removable.length ? [] : diskPage.removable.map(r => r.id)
                    }
                }
                CantaiButton {
                    objectName: "cantaiReviewOrphans"
                    navigation.order: storage.footerOrder + 8 + orphanList.count
                    visible: !storage.confirming && diskPage.picked.length > 0
                    text: qsTranslate("cantai", "Review selection")
                    onClicked: {
                        storage.confirming = true
                        orphanList.positionViewAtBeginning()
                    }
                }
                CantaiButton {
                    objectName: "cantaiTrashOrphans"
                    navigation.order: storage.footerOrder + 9 + orphanList.count
                    visible: storage.confirming && diskPage.picked.length > 0
                    text: qsTranslate("cantai", "Move to Recycle Bin")
                    icon: IconCode.DELETE_TANK
                    iconColor: root.destructiveColor
                    onClicked: {
                        const ids = diskPage.picked.map(r => r.id)
                        storage.reset()
                        regionsModel.trashOrphans(ids)
                    }
                }
            }
        }
        Item {
            anchors.fill: parent
            visible: storage.historyOpen && !storage.diskOpen && !storage.locationView
            ListView {
                id: historyList
                x: 12
                y: 50
                width: parent.width - 24
                height: Math.max(0, parent.height - y - 122)
                clip: true
                spacing: 5
                boundsBehavior: Flickable.StopAtBounds
                QQC.ScrollBar.vertical: StyledScrollBar { policy: QQC.ScrollBar.AsNeeded }
                objectName: "cantaiLinkHistory"
                model: storage.action ? [storage.pending] : Array.from(storage.history.scores || []).concat(Array.from(storage.history.entries || []))
                delegate: Rectangle {
                    id: entry
                    required property var modelData
                    required property int index
                    readonly property bool score: !!modelData.eid
                    width: historyList.width - 9
                    height: score ? (modelData.locationStatus ? 124 : 100) : 56
                    radius: 5
                    color: ui.theme.backgroundPrimaryColor
                    LabelText {
                        x: 8
                        y: 6
                        width: parent.width - 16 - (actions.visible ? actions.width : 0)
                        font: ui.theme.bodyBoldFont
                        elide: Text.ElideRight
                        text: entry.score ? (entry.modelData.current ? "● " : "") + (entry.modelData.name || entry.modelData.eid)
                                          : entry.modelData.date
                    }
                    LabelText {
                        x: 8
                        y: 30
                        width: parent.width - 16 - (actions.visible ? actions.width : 0)
                        text: entry.score ? qsTranslate("cantai", "%1 fragments · %2 takes · %3 shared")
                                                .arg(entry.modelData.fragments).arg(entry.modelData.takes).arg(entry.modelData.shared)
                                          : qsTranslate("cantai", "Links: %1").arg(entry.modelData.count)
                    }
                    LabelText {
                        x: 8
                        y: 52
                        width: parent.width - 16
                        visible: entry.score
                        text: entry.score ? entry.modelData.files + " WAV · " + storage.size(entry.modelData.bytes)
                                            + " · " + entry.modelData.eid.slice(0, 8) : ""
                    }
                    LabelText {
                        x: 8
                        y: 74
                        width: parent.width - 16
                        visible: entry.score
                        elide: Text.ElideRight
                        text: entry.score ? qsTranslate("cantai", "%1 with audio · %2 fragments with alternatives")
                                               .arg(entry.modelData.withWav).arg(entry.modelData.multiple) : ""
                    }
                    LabelText {
                        x: 8
                        y: 98
                        width: parent.width - 16
                        visible: entry.score && !!entry.modelData.locationStatus
                        text: entry.modelData.locationStatus || ""
                        font.weight: Font.DemiBold
                    }
                    Row {
                        id: actions
                        visible: !entry.score && !storage.action && !!storage.history.unique
                        anchors.right: parent.right
                        anchors.rightMargin: 7
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 5
                        CantaiButton {
                            navigation.order: cantaiPanel.contentOrder + 2 + entry.index * 2
                            text: qsTranslate("cantai", "Restore")
                            onClicked: {
                                storage.pending = entry.modelData
                                storage.action = "restore"
                            }
                        }
                        CantaiButton {
                            navigation.order: cantaiPanel.contentOrder + 3 + entry.index * 2
                            icon: IconCode.DELETE_TANK
                            toolTipTitle: qsTranslate("cantai", "Remove snapshot")
                            onClicked: {
                                storage.pending = entry.modelData
                                storage.action = "forget"
                            }
                        }
                    }
                }
            }
            LabelText {
                x: 14
                y: parent.height - 113
                width: parent.width - 28
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: storage.action === "restore" ? qsTranslate("cantai", "Pin these links? Current links will be saved first. No audio will be generated.")
                      : storage.action === "forget" ? qsTranslate("cantai", "Remove only this snapshot? WAV files and current links will be kept.")
                      : regionsModel.storageStatus || (!storage.history.unique
                          ? qsTranslate("cantai", "Save the score and refresh. Shared score IDs or invalid records block changes.")
                          : qsTranslate("cantai", "Counts include registered requests. Snapshots keep on-demand links only. They do not copy WAV files."))
            }
            Row {
                anchors.right: parent.right
                anchors.rightMargin: 12
                y: parent.height - 40
                spacing: 5
                CantaiButton {
                    navigation.order: cantaiPanel.contentOrder + 4 + historyList.count * 2
                    visible: !!storage.action
                    text: qsTranslate("cantai", "Back")
                    onClicked: storage.action = ""
                }
                CantaiButton {
                    objectName: "cantaiSnapshot"
                    navigation.order: cantaiPanel.contentOrder + 6 + historyList.count * 2
                    enabled: !storage.busy && !!storage.history.unique && (!!storage.action || storage.history.count > 0)
                    accentButton: storage.action !== "forget"
                    text: storage.action === "restore" ? qsTranslate("cantai", "Restore")
                          : storage.action === "forget" ? qsTranslate("cantai", "Remove snapshot")
                          : qsTranslate("cantai", "Save links · %1").arg(storage.history.count || 0)
                    onClicked: {
                        const action = storage.action
                        storage.action = ""
                        regionsModel.changeSnapshot(action || "save", action ? storage.pending.key : "")
                    }
                }
            }
        }
    }

    Surface {
        id: panel
        objectName: "cantaiFragmentPanel"
        readonly property bool canBatch: !root.reviewingLinks && root.available.length > 0
        readonly property real footer: canBatch ? 58 + 2 * grow : 12
        visible: root.review && root.showList && !root.audioOpen && regionsModel.hasCantai
        readonly property real grow: Math.max(0, ui.theme.bodyFont.pixelSize - 12)
        width: Math.min(370 + 23 * grow, Math.max(0, root.width - 32))
        height: Math.max(0, Math.min(root.height - y - 18, 535, list.y + footer + Math.max(70, list.contentHeight)))
        y: buttons.y + buttons.height + 6
        anchors.right: buttons.right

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
            text: root.rangeMode ? qsTranslate("cantai", "Selection") : qsTranslate("cantai", "Cantai fragments")
            font: ui.theme.largeBodyBoldFont
        }
        CantaiButton {
            id: refreshList
            visible: !root.rangeMode
            navigation.order: cantaiPanel.contentOrder
            anchors.right: parent.right
            anchors.rightMargin: 10
            y: 10
            text: regionsModel.scanning ? qsTranslate("cantai", "Reading…") : qsTranslate("cantai", "Refresh")
            enabled: !regionsModel.scanning
            onClicked: regionsModel.refreshFragments()
        }
        CantaiButton {
            id: scope
            objectName: "cantaiAllStaves"
            visible: root.rangeMode
            anchors.right: parent.right
            anchors.rightMargin: 10
            y: 10
            navigation.order: cantaiPanel.contentOrder
            text: qsTranslate("cantai", "All staves")
            accentButton: root.allStaves
            onClicked: root.showRange(!root.allStaves)
        }
        Flow {
            id: filters
            x: 12
            y: 48 + 2 * panel.grow
            width: parent.width - 24
            spacing: 5
            CantaiButton {
                id: missingFilter
                objectName: "cantaiMissing"
                navigation.order: cantaiPanel.contentOrder + 1
                text: qsTranslate("cantai", "Missing (%1)").arg(root.checking ? "…" : root.missingRows.length)
                accentButton: root.listFilter === "missing"
                onClicked: root.filterRows("missing")
            }
            CantaiButton {
                id: issuesFilter
                objectName: "cantaiIssues"
                navigation.order: cantaiPanel.contentOrder + 2
                text: qsTranslate("cantai", "Review (%1)").arg(root.checking ? "…" : root.issueRows.length)
                accentButton: root.reviewingLinks
                onClicked: root.filterRows("issues")
            }
            CantaiButton {
                id: allFilter
                objectName: "cantaiShowExisting"
                navigation.order: cantaiPanel.contentOrder + 3
                text: qsTranslate("cantai", "All (%1)").arg(root.scoped.length)
                accentButton: root.listFilter === "all"
                onClicked: root.filterRows("all")
            }
        }
        LabelText {
            visible: !root.listed.length
            x: 16
            y: list.y + 7
            width: parent.width - 32
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            text: root.checking ? qsTranslate("cantai", "Finding matches…") :
                  root.reviewingLinks ? qsTranslate("cantai", "No link warnings.") :
                  root.scoped.length ? qsTranslate("cantai", "All passages have candidates.") :
                  root.rangeMode ? qsTranslate("cantai", "No Cantai notes in this range.") :
                  qsTranslate("cantai", "No unique match for the current notes. Press Refresh when synthesis finishes.")
        }
        ListView {
            id: list
            objectName: "cantaiList"
            x: 8
            y: filters.y + filters.implicitHeight + 8
            width: parent.width - 16
            height: Math.max(0, parent.height - y - panel.footer)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.listed
            spacing: 3
            QQC.ScrollBar.vertical: StyledScrollBar { policy: QQC.ScrollBar.AsNeeded }
            delegate: ListItemBlank {
                id: line
                objectName: "cantaiFragment" + index
                navigation.panel: cantaiPanel
                navigation.order: cantaiPanel.contentOrder + 4 + index * 2
                navigation.accessible.name: qsTranslate("cantai", "%1, voice %2, %3").arg(modelData.name).arg(modelData.voice).arg(modelData.span)
                                            + ", " + statusText
                onNavigationActivated: list.positionViewAtIndex(line.index, ListView.Contain)
                required property int index
                required property var modelData
                readonly property int rowIndex: modelData.row
                readonly property bool chosen: modelData.code === root.selectedCode
                readonly property var position: root.positions[modelData.code]
                readonly property bool queued: position !== undefined
                readonly property bool hasAudio: !!root.existing[modelData.code]
                readonly property bool picked: root.batch.includes(modelData.code)
                readonly property var link: root.links[modelData.code]
                readonly property string issue: root.checking ? "" : root.linkIssue(modelData.code)
                readonly property string statusText: modelData.rangeIssue || (queued ? root.queueLabel(position)
                    : root.checking ? qsTranslate("cantai", "Reading…")
                    : issue ? "!  " + qsTranslate("cantai", "Unlinked")
                    : link ? (link.partial ? qsTranslate("cantai", "Only in gaps")
                              : link.recovered ? qsTranslate("cantai", "Alternative")
                              : link.fixed ? qsTranslate("cantai", "Pinned") : qsTranslate("cantai", "Linked"))
                    : hasAudio ? qsTranslate("cantai", "Candidate") : qsTranslate("cantai", "Missing audio"))
                readonly property int inset: root.reviewingLinks ? 15 : 42
                width: list.width - 7
                height: chosen ? details.y + details.implicitHeight + 10 : 52 + 3 * panel.grow
                radius: 5
                isSelected: chosen
                normalColor: ui.theme.backgroundPrimaryColor
                onClicked: {
                    if (modelData.rangeIssue)
                        return
                    if (chosen) {
                        root.selectedCode = ""
                    } else {
                        root.choose(rowIndex, true)
                        Qt.callLater(function() { if (line) list.positionViewAtIndex(line.index, ListView.Contain) })
                    }
                }
                Rectangle {
                    x: 5
                    y: 8
                    height: 36
                    width: 3
                    radius: 1
                    color: line.queued ? (line.position === 0 ? root.activeInk : root.waitingInk) : line.issue ? root.warningColor : line.modelData.ink
                }
                CheckBox {
                    objectName: "cantaiMark" + line.index
                    visible: !root.reviewingLinks
                    x: 13
                    y: 15
                    checked: line.picked
                    enabled: !root.checking && !line.queued && !line.hasAudio && !line.modelData.rangeIssue
                    navigation.panel: cantaiPanel
                    navigation.order: cantaiPanel.contentOrder + 4 + list.count * 2 + line.index
                    navigation.accessible.name: line.navigation.accessible.name
                    onClicked: {
                        const code = line.modelData.code
                        root.marked = line.picked ? root.marked.filter(c => c !== code) : root.marked.concat([code])
                    }
                }
                LabelText {
                    x: line.inset
                    y: 7
                    width: Math.max(0, stateLabel.x - x - 5)
                    text: line.modelData.name.replace(/\s+/g, " ") + "  ·  V" + line.modelData.voice
                    font.weight: Font.DemiBold
                    font.pixelSize: ui.theme.bodyFont.pixelSize
                }
                LabelText {
                    id: stateLabel
                    objectName: "cantaiLinkState" + line.index
                    anchors.right: openFragment.left
                    anchors.rightMargin: 5
                    y: 8
                    width: Math.min(implicitWidth, parent.width * 0.43)
                    color: line.modelData.rangeIssue || (!line.queued && line.issue) ? root.warningColor : ui.theme.fontPrimaryColor
                    text: line.statusText
                    font.pixelSize: root.smallSize
                }
                LabelText {
                    x: line.inset
                    y: 28 + panel.grow
                    width: Math.max(0, openFragment.x - x - 5)
                    text: line.modelData.span + "  ·  #" + line.modelData.code
                }
                LabelText {
                    id: reason
                    x: 15
                    y: 53 + 3 * panel.grow
                    visible: line.chosen
                    width: parent.width - 28
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                    color: line.issue ? root.warningColor : ui.theme.fontPrimaryColor
                    font.pixelSize: root.smallSize
                    text: line.issue || (line.modelData.unlinked ? qsTranslate("cantai", "No uniquely identified request")
                                                                 : qsTranslate("cantai", "Request ID   ·   start   ·   language   ·   layers"))
                }
                TextEdit {
                    id: details
                    x: 15
                    y: reason.y + reason.implicitHeight + 4
                    width: parent.width - 22
                    visible: line.chosen
                    text: line.chosen ? line.modelData.requests.join("\n").replace(/   ·   /g, " · ") : ""
                    color: ui.theme.fontPrimaryColor
                    readOnly: true
                    selectByMouse: true
                    font.pixelSize: root.smallSize
                    wrapMode: TextEdit.WrapAnywhere
                    textFormat: TextEdit.PlainText
                }
                CantaiButton {
                    id: openFragment
                    objectName: "cantaiOpenFragment" + line.index
                    navigation.order: cantaiPanel.contentOrder + 5 + line.index * 2
                    enabled: !line.modelData.rangeIssue
                    anchors.right: parent.right
                    anchors.rightMargin: 6
                    y: 11 + panel.grow
                    toolTipTitle: qsTranslate("cantai", "Open fragment")
                    icon: IconCode.CHEVRON_RIGHT
                    transparent: true
                    onClicked: function(mouse) { root.openFromList(line.rowIndex, root.rangeMode ? selectionButton : listButton, !mouse) }
                }
            }
        }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 11
            spacing: 6
            visible: panel.canBatch && root.listed.length > 0
            CantaiButton {
                navigation.order: cantaiPanel.contentOrder + 4 + list.count * 3
                text: root.batch.length ? qsTranslate("cantai", "Clear selection") : qsTranslate("cantai", "Select all")
                enabled: !root.checking && root.available.length > 0
                onClicked: root.marked = root.batch.length ? [] : root.available.slice()
            }
            CantaiButton {
                objectName: "cantaiQueueBatch"
                navigation.order: cantaiPanel.contentOrder + 5 + list.count * 3
                text: root.checking ? qsTranslate("cantai", "Reading…") : qsTranslate("cantai", "Queue (%1)").arg(root.batch.length)
                accentButton: true
                enabled: !root.checking && root.batch.length > 0
                onClicked: {
                    regionsModel.enqueueFragments(root.batch)
                    root.showList = false
                    root.dismiss()
                }
            }
        }
    }

    component Bubble: CantaiButton {
        id: bubble

        property color tone: ui.theme.accentColor
        property alias border: ring.border
        property bool allowFavourite: false
        signal secondary()

        width: 26
        height: 26
        margins: 3
        backgroundRadius: height / 2
        normalColor: root.tinted(tone, 0.24)
        hoverHitColor: root.tinted(tone, 0.42)
        iconColor: Qt.colorEqual(tone, ui.theme.accentColor) ? ui.theme.fontPrimaryColor : tone
        textFont: ui.theme.bodyBoldFont
        navigation.accessible.name: toolTipTitle

        Rectangle {
            id: ring
            anchors.fill: parent
            color: "transparent"
            radius: bubble.backgroundRadius
            border.width: 0
        }

        MouseArea {
            anchors.fill: parent
            enabled: bubble.allowFavourite
            acceptedButtons: Qt.RightButton
            onClicked: bubble.secondary()
        }
    }

    Rectangle {
        id: clipPanel
        readonly property int actionOrder: cantaiPanel.contentOrder + 13 + layers.length + ranges.length
        objectName: "cantaiCard"
        z: 12
        readonly property var entry: root.entries[root.chosen] || null
        readonly property bool grouped: !!entry && !!entry.phrase
        readonly property bool canRenderPart: root.positions[root.selectedCode] === undefined
        readonly property string phraseTitle: grouped ? qsTranslate("cantai", "New take for the whole phrase (%1 fragments)").arg(entry.phrase.length) : ""
        readonly property var ranges: {
            if (!root.audioOpen || !entry)
                return []
            if (grouped)
                return root.entries.filter(e => entry.phrase.includes(e.code))
            const matches = root.entries.filter(e => !e.previewOnly && !e.rangeIssue
                && e.staff === entry.staff && e.voice === entry.voice
                && e.from < entry.to && entry.from < e.to
                && (e.isolated || e.code === entry.code || !!regionsModel.assignments[e.code]))
            return matches.length > 1 ? matches : []
        }
        // The score marker reports issues for the whole phrase. Keep the
        // selected take intact and point to the exact member needing review.
        readonly property bool showRelatedIssues: grouped && root.pinned && !action && !root.checking
                                                  && !warning && ranges.some(e => !!root.linkIssue(e.code))
        readonly property bool expanded: !!action || showWarning || showRelatedIssues
        readonly property var queuePosition: root.phrasePosition(entry)
        function switchRange(code, keyboard) {
            if (code === root.selectedCode || changedWords)
                return
            const next = ranges.find(e => e.code === code)
            if (!next)
                return
            const options = action === "render"
            const piece = root.pieces.findIndex(p => p.row === next.row && root.onScreen(p.box))
            if (piece < 0) {
                root.dismiss()
                root.openFromList(next.row, null)
                return
            }
            regionsModel.stopClip()
            root.openAt(piece, true)
            if (options)
                show("render", renderOptions, keyboard)
            else if (keyboard)
                Qt.callLater(root.focusControl, fragmentButton)
        }
        readonly property var anchor: root.piece ? root.placements[root.pieceIndex] : null
        readonly property real dotX: anchor ? anchor.x + 10 : root.piece ? root.markerX(root.piece.box) : 0
        readonly property real dotY: anchor ? anchor.y : root.piece && entry ? root.markerY(root.piece.box, entry.voice) : 0
        readonly property bool below: entry && (entry.voice % 2 === 0 ? dotY + height + 12 < root.height : dotY < height + 12)
        property string action: ""
        property string chosenId: ""
        property string chosenStamp: ""
        property var scoreWords: []
        property string draft: ""
        property string draftCode: ""
        readonly property bool editingWords: action === "render" && draftCode === root.selectedCode && scoreWords.length > 0
        readonly property var proposedWords: draft.split("|").map(s => s.trim())
        readonly property bool validWords: proposedWords.length === scoreWords.length && proposedWords.every(s => s.length > 0)
        readonly property bool changedWords: editingWords && draft !== scoreWords.join(" | ")
        property string referenceStamp: ""
        property string alternativeStamp: ""
        property int page: 0
        readonly property var link: regionsModel.assignments[root.selectedCode] || null
        readonly property string warning: root.checking ? "" : regionsModel.outdated[root.selectedCode] || ""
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
        // Reserve room for paging and the actions revealed by selecting a take.
        readonly property int perPage: Math.max(1, Math.min(5, Math.floor((root.width - fragmentButton.width - 222) / 30)))
        readonly property int lastPage: Math.max(0, Math.ceil(total / perPage) - 1)
        onLastPageChanged: page = Math.min(page, lastPage)
        readonly property bool paged: total > perPage
        readonly property var selected: regionsModel.clips.find(w => w.id === chosenId && w.stamp === chosenStamp) || null
        readonly property var reference: referenceStamp ? regionsModel.clips.find(w => w.stamp === referenceStamp) : null
        readonly property var alternative: alternativeStamp ? regionsModel.clips.find(w => w.stamp === alternativeStamp) : null
        readonly property bool comparing: !!reference && !!alternative
        function isLinked(id) {
            return !!link && (link.id === id || (!!link.parts && link.parts.indexOf(id) >= 0))
        }
        readonly property bool current: !!selected && isLinked(selected.id)
        readonly property bool fixed: current && !!link && !!selected && !!link.fixed && selected.id === link.id
        readonly property string recovery: link && link.recovered
                ? qsTranslate("cantai", "Playing a matching alternative. Your pinned choice is preserved.") : ""
        readonly property string selectedWarning: selected ? regionsModel.outdated[selected.take || root.selectedCode] || "" : ""
        readonly property bool stale: !!selectedWarning
        property string rechecking: ""
        property string checked: ""
        readonly property bool checkedHere: !!checked && checked === root.selectedCode
        readonly property bool showWarning: (!!warning || checkedHere) && (action === "info" || (!action && root.pinned))
        Connections {
            target: root
            function onSelectedCodeChanged() {
                clipPanel.rechecking = ""
                clipPanel.checked = ""
            }
            function onCheckingChanged() {
                if (root.checking || !clipPanel.rechecking)
                    return
                Qt.callLater(function() {
                    if (!root.checking && clipPanel.rechecking && clipPanel.rechecking === root.selectedCode) {
                        clipPanel.checked = clipPanel.rechecking
                        clipPanel.rechecking = ""
                    }
                })
            }
        }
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
            actionButton = null
            action = ""
            chosenId = ""
            chosenStamp = ""
            referenceStamp = alternativeStamp = ""
            page = 0
        }
        property var actionButton: null
        function show(which, source, keyboard) {
            root.pinMenu()
            if (which === "render") {
                draftCode = root.selectedCode
                scoreWords = Array.from(entry && entry.syllables || [])
                if (scoreWords.some(s => s.includes("|")))
                    scoreWords = []
                draft = scoreWords.join(" | ")
            }
            action = action === which ? "" : which
            actionButton = keyboard && action ? source : null
            if (actionButton)
                Qt.callLater(root.focusControl, which === "render" ? retryButton : closeButton)
        }
        function closeAction() {
            const target = actionButton
            actionButton = null
            action = ""
            root.focusControl(target || (root.returnButton ? fragmentButton : null))
        }
        function render(separate, skipOoh, custom) {
            const original = custom ? scoreWords : []
            const words = custom ? proposedWords : []
            closeAction()
            regionsModel.renderFragment(root.selectedCode, separate, !!skipOoh, original, words)
        }
        function select(w) {
            root.pinMenu()
            actionButton = null
            action = "layers"
            if (comparing && w.stamp !== referenceStamp)
                alternativeStamp = w.stamp
            chosenId = w.id
            chosenStamp = w.stamp
        }
        Connections {
            target: regionsModel
            function onClipsChanged() {
                if (!clipPanel.total && clipPanel.action !== "render")
                    clipPanel.reset()
            }
        }
        visible: root.audioOpen && root.review && root.piece !== null && entry !== null && regionsModel.hasCantai
        x: Math.max(4, Math.min(root.width - width - 4, dotX - 7))
        y: Math.min(root.height - height - 4, Math.max(4, below ? dotY + 10 : dotY - height - 10))
        width: Math.min(root.width - 8, Math.max(strip.width + 12,
                       inspecting ? Math.max(300, ui.theme.bodyFont.pixelSize * 22, 210 + Math.min(7, layers.length) * 30)
                                  : expanded ? Math.max(322, ui.theme.bodyFont.pixelSize * 22) : 0))
        height: 36 + (expanded ? extra.height + 12 : 0)
        radius: expanded ? 6 : height / 2
        color: ui.theme.popupBackgroundColor
        border.color: ui.theme.strokeColor
        border.width: Math.max(1, ui.theme.borderWidth)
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
            y: clipPanel.below ? 5 : parent.height - 31
            x: 6
            spacing: 4
            Bubble {
                id: fragmentButton
                objectName: "cantaiFragmentButton"
                navigation.order: cantaiPanel.contentOrder
                width: Math.max(54, 4.5 * ui.theme.bodyFont.pixelSize)
                text: root.selectedCode.slice(0, 4).toLowerCase() + (clipPanel.warning ? " !" : "…")
                tone: clipPanel.warning ? root.warningColor : ui.theme.accentColor
                navigation.accessible.description: clipPanel.warning
                toolTipTitle: clipPanel.info + " · #" + root.selectedCode
                toolTipDescription: clipPanel.warning || clipPanel.recovery || qsTranslate("cantai", "Click for details")
                onClicked: function(mouse) { clipPanel.show("info", fragmentButton, !mouse) }
            }
            Bubble {
                navigation.order: cantaiPanel.contentOrder + 1
                visible: clipPanel.paged
                icon: IconCode.CHEVRON_LEFT
                toolTipTitle: qsTranslate("cantai", "Previous")
                onClicked: {
                    root.pinMenu()
                    clipPanel.page = clipPanel.page > 0 ? clipPanel.page - 1 : Math.ceil(clipPanel.total / clipPanel.perPage) - 1
                }
            }
            Repeater {
                model: clipPanel.versions.slice(clipPanel.page * clipPanel.perPage, (clipPanel.page + 1) * clipPanel.perPage)
                delegate: Bubble {
                    id: take
                    objectName: "cantaiTake" + num
                    navigation.order: cantaiPanel.contentOrder + 2 + index
                    required property var modelData
                    required property int index
                    readonly property int num: clipPanel.page * clipPanel.perPage + index + 1
                    readonly property var linked: clipPanel.link && modelData.find(w => clipPanel.isLinked(w.id))
                    readonly property var chosen: modelData.find(w => w.id === clipPanel.chosenId)
                    readonly property var sample: chosen || linked || modelData[0]
                    readonly property bool playing: modelData.some(w => w.id === regionsModel.playingClip)
                    allowFavourite: true
                    text: playing ? "" : String(num)
                    icon: playing ? IconCode.STOP : IconCode.NONE
                    readonly property bool inScore: !!linked
                    readonly property string warning: regionsModel.outdated[sample.take] || ""
                    tone: warning ? root.warningColor : inScore ? root.linkedColor : ui.theme.accentColor
                    normalColor: root.tinted(tone, inScore || warning ? 0.38 : 0.16)
                    Rectangle {
                        visible: !!take.chosen
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: parent.height + 1
                        width: 12
                        height: 2
                        color: ui.theme.fontPrimaryColor
                        radius: 1
                    }
                    border.width: sample.locked || modelData.some(w => w.starred) ? 2 : 0
                    border.color: sample.locked ? root.protectedColor : root.warningColor
                    toolTipTitle: qsTranslate("cantai", "Take %1").arg(num) + (warning ? " · " + warning : "")
                    navigation.accessible.name: toolTipTitle + (sample.starred ? ", " + qsTranslate("cantai", "Favorite") : "")
                    toolTipDescription: [inScore && clipPanel.link ? (clipPanel.link.partial ? qsTranslate("cantai", "Only in gaps") : qsTranslate("cantai", "In score")) : "",
                                         sample.noOoh ? qsTranslate("cantai", "Take without Ooh") : "",
                                         modelData.length > 1 ? qsTranslate("cantai", "Layers: %1").arg(modelData.length) : "",
                                         sample.locked ? qsTranslate("cantai", "Protected") : "",
                                         (sample.ms / 1000).toFixed(1) + " s", sample.date].filter(Boolean).join(" · ")
                    onClicked: clipPanel.audition(sample)
                    onSecondary: {
                        const id = sample.id
                        clipPanel.select(sample)
                        regionsModel.toggleFavourite(id)
                    }
                }
            }
            Bubble {
                navigation.order: cantaiPanel.contentOrder + 7
                visible: clipPanel.paged
                icon: IconCode.CHEVRON_RIGHT
                toolTipTitle: qsTranslate("cantai", "Next")
                onClicked: {
                    root.pinMenu()
                    clipPanel.page = (clipPanel.page + 1) % Math.ceil(clipPanel.total / clipPanel.perPage)
                }
            }
            Bubble {
                id: unlinkedButton
                navigation.order: cantaiPanel.contentOrder + 8
                visible: !clipPanel.total
                icon: root.checking || regionsModel.clipScanning ? IconCode.CLOCK : IconCode.QUESTION_MARK
                toolTipTitle: icon === IconCode.CLOCK ? qsTranslate("cantai", "Reading…")
                                                      : qsTranslate("cantai", "No WAV identified. Audio may still be available.")
                onClicked: function(mouse) { clipPanel.show("info", unlinkedButton, !mouse) }
            }
            Bubble {
                navigation.order: cantaiPanel.contentOrder + 9
                visible: clipPanel.canAssign && !clipPanel.fixed
                enabled: !regionsModel.rendering && !regionsModel.scanning
                icon: IconCode.TICK
                tone: root.linkedColor
                toolTipTitle: qsTranslate("cantai", "Use the selected sample in the score")
                onClicked: {
                    root.pinMenu()
                    regionsModel.assignClip(root.selectedCode, clipPanel.chosenId, clipPanel.chosenStamp, false)
                }
            }
            Bubble {
                navigation.order: cantaiPanel.contentOrder + 10
                id: renderButton
                objectName: "cantaiRender"
                visible: clipPanel.queuePosition === undefined
                enabled: visible
                width: clipPanel.grouped ? Math.max(52, implicitWidth) : 26
                icon: IconCode.UPDATE
                text: clipPanel.grouped ? "×" + clipPanel.entry.phrase.length : ""
                toolTipTitle: clipPanel.grouped ? clipPanel.phraseTitle : qsTranslate("cantai", "New take")
                toolTipDescription: clipPanel.grouped ? clipPanel.ranges.map(e => e.span).join(" · ")
                                                    : clipPanel.info + "\n" + qsTranslate("cantai", "Render only this voice and range")
                onClicked: {
                    root.pinMenu()
                    clipPanel.closeAction()
                    regionsModel.renderPhrase(root.selectedCode)
                }
            }
            Rectangle {
                objectName: "cantaiQueuedBadge"
                visible: clipPanel.queuePosition !== undefined
                height: 26
                width: Math.max(44, badgeLabel.implicitWidth + 10)
                radius: height / 2
                color: clipPanel.queuePosition === 0 ? root.activeInk : root.waitingInk
                Accessible.role: Accessible.StaticText
                Accessible.name: root.queueLabel(clipPanel.queuePosition)
                LabelText {
                    id: badgeLabel
                    anchors.centerIn: parent
                    color: "white"
                    font: ui.theme.bodyBoldFont
                    text: root.queueBadge(clipPanel.queuePosition)
                }
            }
            Bubble {
                navigation.order: cantaiPanel.contentOrder + 11
                id: renderOptions
                objectName: "cantaiRenderOptions"
                width: 20
                icon: IconCode.SMALL_ARROW_DOWN
                toolTipTitle: qsTranslate("cantai", "Synthesis options")
                onClicked: function(mouse) { clipPanel.show("render", renderOptions, !mouse) }
            }
            Bubble {
                navigation.order: cantaiPanel.contentOrder + 12
                id: trashButton
                objectName: "cantaiTrash"
                visible: !!clipPanel.selected
                icon: IconCode.DELETE_TANK
                tone: root.destructiveColor
                toolTipTitle: qsTranslate("cantai", "Move the selected WAV to the Recycle Bin")
                onClicked: function(mouse) { clipPanel.show("trash", trashButton, !mouse) }
            }
        }
        Column {
            id: extra
            visible: clipPanel.expanded
            width: parent.width - 24
            x: 12
            y: clipPanel.below ? 41 : 8
            spacing: 6

            Flow {
                id: rangePicker
                objectName: "cantaiRangePicker"
                visible: clipPanel.showRelatedIssues || (clipPanel.action === "render" && clipPanel.ranges.length > 0)
                width: parent.width
                spacing: 4
                Repeater {
                    model: clipPanel.ranges
                    delegate: CantaiButton {
                        required property int index
                        required property var modelData
                        readonly property string words: Array.from(modelData.syllables || []).join(" ")
                        readonly property string issue: root.linkIssue(modelData.code)
                        readonly property string label: (issue ? "!  " : "") + modelData.span + " · "
                                                        + (clipPanel.showRelatedIssues || !words ? "#" + modelData.code.slice(0, 4) : words)
                        visible: !clipPanel.showRelatedIssues || !!issue
                        objectName: "cantaiRange" + modelData.code
                        navigation.order: cantaiPanel.contentOrder + 13 + clipPanel.layers.length + index
                        navigation.accessible.name: label + " · #" + modelData.code
                        width: Math.min(rangePicker.width, implicitWidth)
                        text: label
                        accentButton: root.selectedCode === modelData.code
                        enabled: !clipPanel.changedWords
                        toolTipTitle: label + " · #" + modelData.code
                        toolTipDescription: issue || qsTranslate("cantai", "Select the fragment to preview or regenerate.")
                        onClicked: function(mouse) { clipPanel.switchRange(modelData.code, !mouse) }
                    }
                }
            }
            CantaiButton {
                objectName: "cantaiRenderPart"
                navigation.order: clipPanel.actionOrder + 7
                visible: clipPanel.action === "render" && clipPanel.grouped && !clipPanel.changedWords
                enabled: clipPanel.canRenderPart
                text: qsTranslate("cantai", "New take for this fragment only")
                onClicked: clipPanel.render(true)
            }
            Flow {
                width: parent.width
                visible: clipPanel.inspecting
                spacing: 5
                LabelText {
                    visible: clipPanel.layers.length > 1
                    height: 25
                    verticalAlignment: Text.AlignVCenter
                    text: qsTranslate("cantai", "Layers")
                }
                Repeater {
                    model: clipPanel.inspecting && clipPanel.layers.length > 1 ? clipPanel.layers : []
                    delegate: Bubble {
                        navigation.order: cantaiPanel.contentOrder + 12 + index
                        required property int index
                        required property var modelData
                        objectName: "cantaiLayer" + index
                        readonly property bool linked: clipPanel.isLinked(modelData.id)
                        allowFavourite: true
                        text: regionsModel.playingClip === modelData.id ? "" : clipPanel.layerName(index)
                        icon: regionsModel.playingClip === modelData.id ? IconCode.STOP : IconCode.NONE
                        tone: linked ? root.linkedColor : ui.theme.accentColor
                        border.width: clipPanel.chosenId === modelData.id ? 2 : 0
                        border.color: ui.theme.fontPrimaryColor
                        Rectangle {
                            visible: modelData.starred
                            anchors.right: parent.right
                            anchors.top: parent.top
                            width: 7
                            height: 7
                            radius: 4
                            color: root.warningColor
                        }
                        toolTipTitle: qsTranslate("cantai", "Layer %1").arg(clipPanel.layerName(index)) + " · "
                                      + (linked ? qsTranslate("cantai", "Linked") + " · " : "")
                                      + (modelData.starred ? qsTranslate("cantai", "Favorite") + " · " : "") + modelData.file + ".wav"
                              + "\n" + qsTranslate("cantai", "Press to listen · ✓ to link · Right-click to toggle favorite")
                        onClicked: clipPanel.audition(modelData)
                        onSecondary: regionsModel.toggleFavourite(modelData.id)
                    }
                }
                CantaiButton {
                    navigation.order: clipPanel.actionOrder
                    objectName: "cantaiProtect"
                    accentButton: !!clipPanel.selected && clipPanel.selected.locked
                    icon: accentButton ? IconCode.LOCK_CLOSED : IconCode.LOCK_OPEN
                    toolTipTitle: clipPanel.selected && clipPanel.selected.take
                          ? (accentButton ? qsTranslate("cantai", "Unprotect take") : qsTranslate("cantai", "Protect take"))
                          : (accentButton ? qsTranslate("cantai", "Unprotect WAV") : qsTranslate("cantai", "Protect WAV"))
                    onClicked: regionsModel.setProtected(clipPanel.chosenId, clipPanel.chosenStamp, !accentButton)
                }
                CantaiButton {
                    objectName: "cantaiFavourite"
                    navigation.order: clipPanel.actionOrder + 1
                    icon: IconCode.STAR
                    accentButton: !!clipPanel.selected && clipPanel.selected.starred
                    toolTipTitle: accentButton ? qsTranslate("cantai", "Remove from favorites") : qsTranslate("cantai", "Add to favorites")
                    navigation.accessible.name: toolTipTitle
                    navigation.accessible.description: clipPanel.sampleName(clipPanel.selected)
                    onClicked: regionsModel.toggleFavourite(clipPanel.chosenId)
                }
                CantaiButton {
                    navigation.order: clipPanel.actionOrder + 2
                    objectName: "cantaiCompare"
                    visible: regionsModel.clips.length > 1
                    accentButton: clipPanel.comparing
                    text: accentButton ? qsTranslate("cantai", "End comparison") : qsTranslate("cantai", "Compare")
                    onClicked: clipPanel.toggleComparison()
                }
                CantaiButton {
                    navigation.order: clipPanel.actionOrder + 3
                    objectName: "cantaiKeep"
                    visible: clipPanel.canAssign && !(clipPanel.fixed && clipPanel.selected.locked)
                    enabled: !regionsModel.rendering && !regionsModel.scanning
                    text: qsTranslate("cantai", "Keep and protect")
                    toolTipTitle: qsTranslate("cantai", "Keep the selected layer and protect the entire take")
                    onClicked: regionsModel.assignClip(root.selectedCode, clipPanel.chosenId, clipPanel.chosenStamp, true)
                }
            }
            Row {
                visible: clipPanel.inspecting && clipPanel.comparing
                spacing: 6
                Repeater {
                    model: clipPanel.comparing ? [clipPanel.reference, clipPanel.alternative] : []
                    delegate: CantaiButton {
                        navigation.order: clipPanel.actionOrder + 4 + index
                        required property int index
                        required property var modelData
                        objectName: "cantaiCompare" + index
                        width: (extra.width - 6) / 2
                        accentButton: !!modelData && clipPanel.chosenStamp === modelData.stamp
                        icon: modelData && regionsModel.playingClip === modelData.id ? IconCode.STOP : IconCode.PLAY
                        text: (index ? qsTranslate("cantai", "Test %1") : qsTranslate("cantai", "Reference %1")).arg(clipPanel.sampleName(modelData))
                        onClicked: clipPanel.audition(modelData)
                    }
                }
            }
            LabelText {
                visible: clipPanel.inspecting
                width: parent.width
                color: clipPanel.stale ? root.warningColor : ui.theme.fontPrimaryColor
                text: qsTranslate("cantai", "Take %1").arg(clipPanel.sampleName(clipPanel.selected))
                      + (clipPanel.stale ? " · " + qsTranslate("cantai", "Unlinked") : clipPanel.fixed ? " · " + qsTranslate("cantai", "Pinned")
                         : clipPanel.current ? " · " + qsTranslate("cantai", "Linked") : " · " + qsTranslate("cantai", "Preview"))
                      + (clipPanel.selected && clipPanel.selected.locked ? " · " + qsTranslate("cantai", "Protected") : "")
                      + (clipPanel.selected && clipPanel.selected.customLyrics ? " · " + qsTranslate("cantai", "Custom pronunciation") : "")
                      + (clipPanel.selected && clipPanel.selected.partCount > 1
                         ? "\n" + qsTranslate("cantai", "Phrase %1 of %2 · Preview plays this phrase. Pinning it links the whole take.").arg(clipPanel.selected.part).arg(clipPanel.selected.partCount) : "")
                      + (clipPanel.stale ? "\n" + clipPanel.selectedWarning : "")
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
                visible: !clipPanel.inspecting && !!clipPanel.action
                width: parent.width
                text: clipPanel.info + " · #" + root.selectedCode
                font.weight: Font.DemiBold
            }
            LabelText {
                visible: !clipPanel.inspecting && (!!clipPanel.action || clipPanel.showWarning)
                width: parent.width
                wrapMode: Text.WordWrap
                elide: Text.ElideNone

                objectName: "cantaiLinkMessage"
                color: clipPanel.showWarning ? (clipPanel.link ? root.linkedColor : root.warningColor) : ui.theme.fontPrimaryColor
                text: {
                    if (clipPanel.showWarning && clipPanel.checkedHere && !root.checking) {
                        if (clipPanel.link)
                            return qsTranslate("cantai", "Link verified.")
                        if (!clipPanel.warning)
                            return qsTranslate("cantai", "No active link. Check the saved choice and other overlapping takes.")
                        return qsTranslate("cantai", "Still unlinked. %1").arg(clipPanel.warning)
                    }
                    if (clipPanel.showWarning)
                        return clipPanel.warning
                    const w = clipPanel.selected
                    if (clipPanel.action === "trash") {
                        if (!w)
                            return qsTranslate("cantai", "Select a sample by number first.")
                        if (w.locked)
                            return w.take ? qsTranslate("cantai", "Protected take. Unprotect the take before removing a layer.")
                                          : qsTranslate("cantai", "Protected WAV. Unprotect it before deleting it.")
                        if (w.chosen)
                            return qsTranslate("cantai", "This WAV is a saved choice. Choose another sample or open the fragment ID and clear the choice before deleting it.")
                        if (w.starred)
                            return qsTranslate("cantai", "Remove this sample from favorites before deleting it.")
                        if (w.retained)
                            return qsTranslate("cantai", "Linked, shared, saved or unverified take. No WAV was moved.")
                        return w.file + ".wav · " + (w.bytes / 1000000).toFixed(2) + " MB\n"
                             + (clipPanel.layers.length > 1 ? qsTranslate("cantai", "Only layer %1 will be deleted.").arg(clipPanel.layerName(clipPanel.layers.findIndex(l => l.id === w.id)))
                                : w.take ? qsTranslate("cantai", "Individual take.") : qsTranslate("cantai", "This is an estimated match. Other fragments may use this WAV."))
                             + " " + qsTranslate("cantai", "Move it to the Recycle Bin?")
                    }
                    if (clipPanel.editingWords && !clipPanel.validWords)
                        return qsTranslate("cantai", "Keep one non-empty entry per syllable.")
                    if (clipPanel.action === "render")
                        return clipPanel.entry && clipPanel.entry.ooh
                               ? qsTranslate("cantai", "Without Ooh affects this take only.")
                               : qsTranslate("cantai", "Retry checks the cache.")
                    return regionsModel.clipStatus || clipPanel.recovery || (clipPanel.link
                            ? (clipPanel.link.partial ? qsTranslate("cantai", "Only in gaps")
                               : clipPanel.link.replace ? qsTranslate("cantai", "Linked") : qsTranslate("cantai", "Estimated match · Manual mode"))
                            : qsTranslate("cantai", "No reliably linked WAV."))
                }
            }
            LabelText {
                visible: clipPanel.editingWords
                width: parent.width
                text: qsTranslate("cantai", "This take only · Separate syllables with |")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            TextInputField {
                objectName: "cantaiPronunciation"
                visible: clipPanel.editingWords
                width: parent.width
                navigation.panel: cantaiPanel
                navigation.order: clipPanel.actionOrder + 8
                accessible.name: qsTranslate("cantai", "Custom pronunciation")
                currentText: clipPanel.draft
                onTextEdited: function(value) { clipPanel.draft = value }
            }
            CantaiButton {
                objectName: "cantaiRenderLyrics"
                navigation.order: clipPanel.actionOrder + 9
                visible: clipPanel.changedWords
                enabled: clipPanel.canRenderPart && clipPanel.validWords
                accentButton: true
                text: qsTranslate("cantai", "New take with these lyrics")
                onClicked: clipPanel.render(true, false, true)
            }
            CantaiButton {
                navigation.order: clipPanel.actionOrder + 10
                visible: clipPanel.action === "render" && !!clipPanel.entry && clipPanel.entry.ooh
                enabled: clipPanel.canRenderPart
                text: qsTranslate("cantai", "New take without the Ooh marking")
                onClicked: clipPanel.render(true, true)
            }
            Flow {
                width: parent.width
                visible: !clipPanel.inspecting
                spacing: 5
                CantaiButton {
                    id: retryButton
                    objectName: "cantaiRetry"
                    navigation.order: clipPanel.actionOrder + 11
                    visible: clipPanel.action === "render"
                    enabled: clipPanel.canRenderPart
                    text: qsTranslate("cantai", "Retry")
                    onClicked: clipPanel.render(false)
                }
                CantaiButton {
                    objectName: "cantaiRecheck"
                    navigation.order: clipPanel.actionOrder + 12
                    visible: clipPanel.showWarning && !clipPanel.link
                    enabled: !root.checking
                    text: root.checking ? qsTranslate("cantai", "Reading…") : qsTranslate("cantai", "Recheck links")
                    toolTipTitle: qsTranslate("cantai", "Check saved audio again without generating a new take.")
                    onClicked: {
                        root.pinMenu()
                        clipPanel.rechecking = root.selectedCode
                        regionsModel.refreshFragments()
                    }
                }
                CantaiButton {
                    navigation.order: clipPanel.actionOrder + 13
                    visible: clipPanel.action === "info" && !!clipPanel.entry && clipPanel.entry.hasChoice
                    text: qsTranslate("cantai", "Clear choice")
                    onClicked: {
                        clipPanel.closeAction()
                        regionsModel.assignClip(root.selectedCode, "", "", false)
                    }
                }
                CantaiButton {
                    navigation.order: clipPanel.actionOrder + 14
                    visible: clipPanel.action === "trash" && !!clipPanel.selected && !clipPanel.selected.starred
                             && !clipPanel.selected.locked && !clipPanel.selected.chosen && !clipPanel.selected.retained
                    text: qsTranslate("cantai", "Move to Recycle Bin")
                    icon: IconCode.DELETE_TANK
                    iconColor: root.destructiveColor
                    onClicked: {
                        clipPanel.closeAction()
                        regionsModel.trashClip(clipPanel.chosenId, clipPanel.chosenStamp)
                    }
                }
                CantaiButton {
                    id: closeButton
                    visible: !!clipPanel.action
                    navigation.order: clipPanel.actionOrder + 15
                    text: qsTranslate("cantai", "Close")
                    onClicked: clipPanel.closeAction()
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
