import QtQuick
import QtQuick.Controls

Item {
    id: root
    readonly property bool showSongRow: showNowPlaying && !alarmActive && !recordingActive
    implicitWidth: Math.max(240, Math.ceil(pillColumn.implicitWidth) + 18)
    implicitHeight: Math.max(36, Math.ceil(pillColumn.implicitHeight) + 12)

    property date currentDateTime: new Date()
    property bool recordingActive: false
    property bool daemonOnline: true
    property bool externalDragActive: false
    property bool alarmActive: false
    property string alarmText: ""
    readonly property bool dragging: dragArea.dragging
    readonly property bool repositioning: dragArea.pressed || dragArea.dragging
    readonly property bool hasSysMon: typeof sysMonController !== "undefined" && sysMonController !== null
    readonly property int cpuUsage: hasSysMon ? sysMonController.cpuPercent : 0
    readonly property int ramUsage: hasSysMon ? sysMonController.ramPercent : 0
    readonly property var cpuSamples: hasSysMon ? sysMonController.cpuHistory : []
    readonly property bool hasMedia: typeof mprisController !== "undefined" && mprisController !== null
    readonly property bool hasHa: typeof haClient !== "undefined" && haClient !== null
    readonly property bool hasHydration: typeof hydrationController !== "undefined" && hydrationController !== null
                                         && typeof configManager !== "undefined" && configManager !== null
                                         && configManager.enableHydration
    readonly property bool hydrationOverdue: hasHydration && hydrationController.reminderOverdue
    readonly property bool haConnected: hasHa ? haClient.haConnected : true
    readonly property bool showNowPlaying: hasMedia && mprisController.hasPlayer && mprisController.title !== ""
    readonly property bool isPlaying: hasMedia && mprisController.playing
    readonly property string nowPlayingText: {
        if (!showNowPlaying) {
            return ""
        }
        return mprisController.artist !== ""
               ? (mprisController.title + " — " + mprisController.artist)
               : mprisController.title
    }

    signal dragPressed()
    signal dragStarted()
    signal dragMoved(real dx, real dy, real anchorX, real anchorY)
    signal dragFinished()
    signal clicked()
    signal snoozeAlarmRequested()
    signal dismissAlarmRequested()

    Timer {
        interval: 1000
        running: true
        repeat: true
        onTriggered: root.currentDateTime = new Date()
    }

    TapHandler {
        acceptedButtons: Qt.LeftButton
        enabled: !root.externalDragActive && !dragArea.pressed && !dragArea.dragging
        onTapped: root.clicked()
    }

    MouseArea {
        id: dragArea
        anchors.fill: parent
        enabled: !root.externalDragActive
        acceptedButtons: Qt.RightButton
        hoverEnabled: false
        cursorShape: (pressed || dragging) ? Qt.ClosedHandCursor : Qt.PointingHandCursor
        onEnabledChanged: {
            if (!enabled) {
                dragging = false
            }
        }

        property real pressX: 0
        property real pressY: 0
        property bool dragging: false

        onPressed: function(mouse) {
            if (mouse.button !== Qt.RightButton) {
                mouse.accepted = false
                return
            }
            pressX = mouse.x
            pressY = mouse.y
            dragging = false
            root.dragPressed()
        }

        onPositionChanged: function(mouse) {
            if (!pressed || !(mouse.buttons & Qt.RightButton)) {
                return
            }
            var dx = mouse.x - pressX
            var dy = mouse.y - pressY
            if (!dragging) {
                if (Math.hypot(dx, dy) < 5) {
                    return
                }
                dragging = true
                root.dragStarted()
            }
            root.dragMoved(dx, dy, pressX, pressY)
        }

        onReleased: {
            if (dragging) {
                dragging = false
                root.dragFinished()
            }
        }

        onCanceled: {
            if (dragging) {
                dragging = false
                root.dragFinished()
            }
        }
    }

    Column {
        id: pillColumn
        anchors.centerIn: parent
        spacing: 5

        Row {
            id: pillRow
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8

        Image {
            id: pillLogo
            anchors.verticalCenter: parent.verticalCenter
            width: 22
            height: 22
            source: "qrc:/assets/logo.png"
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: true
        }

        // Brand wordmark & live status / triggered alarm banner
        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 0
            visible: !root.alarmActive && !root.recordingActive && root.daemonOnline

            Text {
                color: "#f8fafc"
                font.pixelSize: 13
                font.weight: Font.DemiBold
                text: "Catchy"
            }

            Text {
                color: "#00e5a3"
                font.pixelSize: 13
                font.weight: Font.Bold
                text: "Pills"
            }
        }

        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6
            visible: root.alarmActive

            Text {
                anchors.verticalCenter: parent.verticalCenter
                color: "#fcd34d"
                font.pixelSize: 12
                font.weight: Font.DemiBold
                maximumLineCount: 1
                elide: Text.ElideRight
                width: Math.min(implicitWidth, 160)
                text: "⏰ " + root.alarmText
            }

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: pillSnoozeTxt.implicitWidth + 10
                implicitHeight: 20
                radius: 6
                color: pillSnoozeHover.hovered
                       ? Qt.rgba(0.0, 0.90, 0.64, 0.30)
                       : Qt.rgba(0.0, 0.90, 0.64, 0.16)
                border.width: 1
                border.color: "#00e5a3"

                HoverHandler { id: pillSnoozeHover }

                Text {
                    id: pillSnoozeTxt
                    anchors.centerIn: parent
                    color: "#00e5a3"
                    font.pixelSize: 9
                    font.weight: Font.Bold
                    text: "+10m"
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.snoozeAlarmRequested()
                }
            }

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: 18
                implicitHeight: 20
                radius: 6
                color: pillDismissHover.hovered
                       ? Qt.rgba(0.94, 0.27, 0.27, 0.34)
                       : Qt.rgba(1, 1, 1, 0.10)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.22)

                HoverHandler { id: pillDismissHover }

                Text {
                    anchors.centerIn: parent
                    color: "#f8fafc"
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    text: "×"
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.dismissAlarmRequested()
                }
            }
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: !root.alarmActive && (root.recordingActive || !root.daemonOnline)
            color: root.recordingActive ? "#fca5a5" : "#fcd34d"
            font.pixelSize: 12
            font.weight: Font.Medium
            text: root.recordingActive ? "Recording active..." : "Daemon offline"
        }

        // Status indicator dot: amber pulse on alarm, red pulse when recording, emerald when HA & daemon connected.
        Rectangle {
            width: 7
            height: 7
            radius: 3.5
            anchors.verticalCenter: parent.verticalCenter
            color: root.alarmActive
                   ? "#f59e0b"
                   : (root.recordingActive
                      ? "#ef4444"
                      : ((root.daemonOnline && root.haConnected) ? "#00e5a3" : "#f59e0b"))

            HoverHandler { id: statusDotHover }

            ToolTip.visible: statusDotHover.hovered && !root.repositioning && root.hasHa
            ToolTip.delay: 250
            ToolTip.text: "HA WebSocket: " + (root.hasHa ? haClient.statusText : "N/A")

            SequentialAnimation on opacity {
                running: root.recordingActive || root.alarmActive || !root.haConnected
                loops: Animation.Infinite
                NumberAnimation { to: 0.25; duration: 420 }
                NumberAnimation { to: 1.0; duration: 420 }
            }
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: 14
            color: Qt.rgba(1, 1, 1, 0.14)
        }

        // Compact CPU sparkline + CPU/RAM monospace readout
        Item {
            id: sysMonCluster
            anchors.verticalCenter: parent.verticalCenter
            implicitWidth: sysMonRow.implicitWidth
            implicitHeight: 24

            HoverHandler { id: sysMonHover }

            ToolTip.visible: sysMonHover.hovered && !root.repositioning
            ToolTip.delay: 250
            ToolTip.text: "CPU: " + root.cpuUsage + "% | RAM: " + root.ramUsage + "%"

            Row {
                id: sysMonRow
                anchors.centerIn: parent
                spacing: 6

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 48
                    height: 18
                    radius: 5
                    color: Qt.rgba(0.0, 0.0, 0.0, 0.22)
                    border.width: 1
                    border.color: Qt.rgba(0.0, 0.90, 0.64, 0.20)

                    Canvas {
                        id: sparklineCanvas
                        anchors.centerIn: parent
                        width: 44
                        height: 14

                        Connections {
                            target: root.hasSysMon ? sysMonController : null
                            function onCpuHistoryChanged() {
                                sparklineCanvas.requestPaint()
                            }
                        }

                        Component.onCompleted: requestPaint()
                        onVisibleChanged: if (visible) requestPaint()

                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)

                            var samples = root.cpuSamples
                            if (!samples || samples.length === 0) {
                                return
                            }

                            var n = samples.length
                            var padY = 1.5
                            var drawH = height - padY * 2
                            var stepX = n > 1 ? (width / (n - 1)) : width

                            ctx.beginPath()
                            if (n === 1) {
                                var v0 = Math.max(0, Math.min(100, Number(samples[0])))
                                var y0 = padY + drawH * (1.0 - v0 / 100.0)
                                ctx.moveTo(0, y0)
                                ctx.lineTo(width, y0)
                            } else {
                                for (var i = 0; i < n; ++i) {
                                    var val = Math.max(0, Math.min(100, Number(samples[i])))
                                    var px = i * stepX
                                    var py = padY + drawH * (1.0 - val / 100.0)
                                    if (i === 0) {
                                        ctx.moveTo(px, py)
                                    } else {
                                        ctx.lineTo(px, py)
                                    }
                                }
                            }

                            ctx.strokeStyle = "#00e5a3"
                            ctx.lineWidth = 1.5
                            ctx.lineJoin = "round"
                            ctx.lineCap = "round"
                            ctx.stroke()

                            // Subtle translucent emerald area fill under the sparkline
                            ctx.lineTo(width, height)
                            ctx.lineTo(0, height)
                            ctx.closePath()
                            var grad = ctx.createLinearGradient(0, 0, 0, height)
                            grad.addColorStop(0.0, "rgba(0, 229, 163, 0.28)")
                            grad.addColorStop(1.0, "rgba(0, 229, 163, 0.03)")
                            ctx.fillStyle = grad
                            ctx.fill()
                        }
                    }
                }

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: -1

                    Text {
                        color: "#00e5a3"
                        font.pixelSize: 9
                        font.weight: Font.DemiBold
                        font.family: "monospace"
                        text: "CPU " + root.cpuUsage + "%"
                    }

                    Text {
                        color: "#94a3b8"
                        font.pixelSize: 9
                        font.family: "monospace"
                        text: "RAM " + root.ramUsage + "%"
                    }
                }
            }
        }
        }

        Rectangle {
            visible: !root.alarmActive && !root.recordingActive
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.max(200, pillRow.implicitWidth)
            height: 1
            color: Qt.rgba(0.0, 0.90, 0.64, 0.14)
        }

        // Current song / media track readout underneath the main pill row
        Item {
            id: nowPlayingCluster
            visible: root.showSongRow
            anchors.horizontalCenter: parent.horizontalCenter
            implicitWidth: nowPlayingRow.implicitWidth
            implicitHeight: 18

            HoverHandler { id: nowPlayingHover }

            ToolTip.visible: nowPlayingHover.hovered && !root.repositioning && root.nowPlayingText !== ""
            ToolTip.delay: 250
            ToolTip.text: (root.hasMedia && mprisController.playerName !== "" ? mprisController.playerName + ": " : "") + root.nowPlayingText

            Row {
                id: nowPlayingRow
                anchors.centerIn: parent
                spacing: 6

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 16
                    height: 14
                    radius: 4
                    color: root.isPlaying
                           ? Qt.rgba(0.0, 0.90, 0.64, 0.16)
                           : Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: root.isPlaying
                                  ? Qt.rgba(0.0, 0.90, 0.64, 0.45)
                                  : Qt.rgba(1, 1, 1, 0.14)

                    Text {
                        anchors.centerIn: parent
                        color: root.isPlaying ? "#00e5a3" : "#94a3b8"
                        font.pixelSize: 8
                        font.weight: Font.Bold
                        text: root.isPlaying ? "♪" : "❚❚"
                    }
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    color: root.isPlaying ? "#f8fafc" : "#94a3b8"
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    maximumLineCount: 1
                    elide: Text.ElideRight
                    width: Math.min(implicitWidth, 236)
                    text: root.nowPlayingText
                }
            }
        }

        // Compact Hydration Progress Row (between song and clock)
        Item {
            id: hydrationCluster
            visible: root.hasHydration && !root.alarmActive && !root.recordingActive
            anchors.horizontalCenter: parent.horizontalCenter
            implicitWidth: hydrationRow.implicitWidth
            implicitHeight: 16

            HoverHandler { id: hydrationPillHover }
            ToolTip.visible: hydrationPillHover.hovered && !root.repositioning && root.hasHydration
            ToolTip.delay: 250
            ToolTip.text: root.hasHydration
                          ? ("Hydration: " + hydrationController.currentMl + " / " + hydrationController.targetMl + " ml"
                             + (root.hydrationOverdue ? " (Reminder overdue)" : ""))
                          : ""

            Row {
                id: hydrationRow
                anchors.centerIn: parent
                spacing: 6

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 16
                    height: 14
                    radius: 4
                    color: root.hydrationOverdue
                           ? Qt.rgba(0.96, 0.62, 0.04, 0.18)
                           : Qt.rgba(0.0, 0.90, 0.64, 0.16)
                    border.width: 1
                    border.color: root.hydrationOverdue
                                  ? "#f59e0b"
                                  : Qt.rgba(0.0, 0.90, 0.64, 0.45)

                    // Crisp vector water droplet matching the ♪ badge visual weight
                    Canvas {
                        id: dropletCanvas
                        anchors.centerIn: parent
                        width: 10
                        height: 10
                        readonly property color dropColor: root.hydrationOverdue ? "#f59e0b" : "#00e5a3"

                        onDropColorChanged: requestPaint()
                        onVisibleChanged: if (visible) requestPaint()
                        Component.onCompleted: requestPaint()

                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.beginPath()
                            ctx.moveTo(width * 0.5, 0.8)
                            ctx.bezierCurveTo(width * 0.85, height * 0.48,
                                              width * 0.88, height * 0.78,
                                              width * 0.5, height * 0.92)
                            ctx.bezierCurveTo(width * 0.12, height * 0.78,
                                              width * 0.15, height * 0.48,
                                              width * 0.5, 0.8)
                            ctx.closePath()
                            ctx.fillStyle = dropColor
                            ctx.fill()
                        }
                    }
                }

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 84
                    height: 4
                    radius: 2
                    color: Qt.rgba(1, 1, 1, 0.10)

                    Rectangle {
                        width: root.hasHydration
                               ? Math.max(0, Math.min(parent.width, parent.width * hydrationController.progress))
                               : 0
                        height: parent.height
                        radius: 2
                        color: root.hydrationOverdue ? "#f59e0b" : "#00e5a3"
                        Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    }
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    color: root.hydrationOverdue ? "#f59e0b" : "#cbd5e1"
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                    text: root.hasHydration
                          ? ((hydrationController.currentMl / 1000.0).toFixed(1)
                             + " / "
                             + (hydrationController.targetMl / 1000.0).toFixed(1) + " L")
                          : "0.0 / 2.0 L"
                }
            }
        }

        // 24-hour clock (HH:mm) and date (ddd, MMM dd) underneath song title
        Column {
            id: clockCluster
            visible: !root.alarmActive && !root.recordingActive
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 0

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: "#00e5a3"
                font.pixelSize: 15
                font.weight: Font.Bold
                text: Qt.formatTime(root.currentDateTime, "HH:mm")
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: "#94a3b8"
                font.pixelSize: 10
                font.weight: Font.Medium
                text: Qt.formatDate(root.currentDateTime, "ddd, MMM dd")
            }
        }
    }
}
