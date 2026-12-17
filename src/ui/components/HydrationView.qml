pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * Dedicated Hydration Tracker tab (full YetiAmbush parity) organized into:
 * 1. Today's Summary (progress bar, intake/goal, drinks logged, last drink, next ambush)
 * 2. "I Drank" Quick-Log Bar (configured sip, Full Yeti, Small Yeti 796ml, Undo, Reset)
 */
Item {
    id: root

    readonly property int pct: Math.round(hydrationController.progress * 100)

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        // ---------------------------------------------------------------------
        // 1. Today's Summary
        // ---------------------------------------------------------------------
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 14
            color: Qt.rgba(0.16, 0.16, 0.24, 0.72)
            border.width: 1
            border.color: hydrationController.reminderOverdue
                          ? "#f59e0b"
                          : Qt.rgba(0.0, 0.90, 0.64, 0.26)

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 18
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Label {
                        font.pixelSize: 26
                        text: "💧"
                    }

                    ColumnLayout {
                        spacing: 2

                        Label {
                            color: "#f8fafc"
                            font.pixelSize: 21
                            font.weight: Font.Bold
                            text: hydrationController.currentMl + " / " + hydrationController.targetMl + " ml"
                        }

                        Label {
                            color: "#94a3b8"
                            font.pixelSize: 11
                            text: (hydrationController.currentMl >= hydrationController.targetMl
                                   ? "Daily hydration goal reached!"
                                   : ((hydrationController.targetMl - hydrationController.currentMl) + " ml remaining"))
                                  + "  •  " + hydrationController.drinksLoggedToday + " drinks today"
                                  + "  •  Last: " + hydrationController.lastLoggedText
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Rectangle {
                        Layout.preferredWidth: pctLbl.implicitWidth + 18
                        Layout.preferredHeight: 30
                        radius: 10
                        color: Qt.rgba(0.0, 0.90, 0.64, 0.16)
                        border.width: 1
                        border.color: Qt.rgba(0.0, 0.90, 0.64, 0.45)

                        Label {
                            id: pctLbl
                            anchors.centerIn: parent
                            color: "#00e5a3"
                            font.pixelSize: 13
                            font.weight: Font.Bold
                            text: root.pct + "%"
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 12
                    radius: 6
                    color: Qt.rgba(1, 1, 1, 0.08)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.10)

                    Rectangle {
                        width: Math.max(0, Math.min(parent.width, parent.width * hydrationController.progress))
                        height: parent.height
                        radius: 6
                        color: "#00e5a3"
                        Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                    }
                }

                // Engine status & quick snooze/stop line
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Rectangle {
                        Layout.preferredWidth: 7
                        Layout.preferredHeight: 7
                        radius: 3.5
                        color: hydrationController.engineState === "active"
                               ? (hydrationController.inQuietHours ? "#38bdf8" : "#00e5a3")
                               : (hydrationController.engineState === "snoozed" ? "#f59e0b" : "#64748b")
                    }

                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        color: "#cbd5e1"
                        font.pixelSize: 11
                        text: {
                            if (hydrationController.engineState === "stopped") {
                                return "Reminders stopped"
                            }
                            if (hydrationController.inQuietHours) {
                                return "Quiet hours (" + hydrationController.quietStart + "–" + hydrationController.quietEnd + ")"
                            }
                            if (hydrationController.engineState === "snoozed") {
                                return "Snoozed (" + hydrationController.snoozeReason + ") • " + hydrationController.remainingMinutes + "m left"
                            }
                            return (hydrationController.mode === 1 ? "Scheduled" : "Random Ambush")
                                   + " • Next in ~" + hydrationController.remainingMinutes + "m"
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: snooze15Lbl.implicitWidth + 14
                        Layout.preferredHeight: 24
                        radius: 6
                        color: snooze15Hover.hovered ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(1, 1, 1, 0.06)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.14)

                        HoverHandler { id: snooze15Hover }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: hydrationController.snooze(15, "15m")
                        }
                        Label {
                            id: snooze15Lbl
                            anchors.centerIn: parent
                            color: "#cbd5e1"
                            font.pixelSize: 10
                            text: "Snooze 15m"
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: toggleEngineLbl.implicitWidth + 14
                        Layout.preferredHeight: 24
                        radius: 6
                        color: toggleEngineHover.hovered ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(1, 1, 1, 0.06)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.14)

                        HoverHandler { id: toggleEngineHover }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: hydrationController.remindersEnabled
                                       ? hydrationController.stopForNow()
                                       : hydrationController.resume()
                        }
                        Label {
                            id: toggleEngineLbl
                            anchors.centerIn: parent
                            color: hydrationController.remindersEnabled ? "#fca5a5" : "#00e5a3"
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                            text: hydrationController.remindersEnabled ? "Pause" : "Resume"
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------------------------
        // 2. "I Drank" Quick-Log Bar
        // ---------------------------------------------------------------------
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 68
            radius: 14
            color: Qt.rgba(0.16, 0.16, 0.24, 0.72)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.10)

            RowLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 10
                    color: sipHover.hovered
                           ? Qt.rgba(0.0, 0.90, 0.64, 0.26)
                           : Qt.rgba(0.0, 0.90, 0.64, 0.12)
                    border.width: 1
                    border.color: "#00e5a3"

                    HoverHandler { id: sipHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: hydrationController.logDefaultDrink()
                    }
                    Column {
                        anchors.centerIn: parent
                        spacing: 1
                        Label {
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: "#00e5a3"
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            text: "+" + hydrationController.amountPerDrinkMl + " ml"
                        }
                        Label {
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: "#cbd5e1"
                            font.pixelSize: 10
                            text: "Log Drink"
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 10
                    color: yetiHover.hovered
                           ? Qt.rgba(0.0, 0.90, 0.64, 0.26)
                           : Qt.rgba(0.0, 0.90, 0.64, 0.12)
                    border.width: 1
                    border.color: "#00e5a3"

                    HoverHandler { id: yetiHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: hydrationController.logYeti()
                    }
                    Column {
                        anchors.centerIn: parent
                        spacing: 1
                        Label {
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: "#00e5a3"
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            text: "+" + hydrationController.yetiSizeMl + " ml"
                        }
                        Label {
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: "#cbd5e1"
                            font.pixelSize: 10
                            text: "Full Yeti"
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 10
                    color: smallYetiHover.hovered
                           ? Qt.rgba(0.0, 0.90, 0.64, 0.22)
                           : Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: Qt.rgba(0.0, 0.90, 0.64, 0.40)

                    HoverHandler { id: smallYetiHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: hydrationController.addWater(796)
                    }
                    Column {
                        anchors.centerIn: parent
                        spacing: 1
                        Label {
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: "#f8fafc"
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            text: "+796 ml"
                        }
                        Label {
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: "#94a3b8"
                            font.pixelSize: 10
                            text: "Small Yeti"
                        }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 74
                    Layout.fillHeight: true
                    radius: 10
                    color: undoHover.hovered ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.16)

                    HoverHandler { id: undoHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: hydrationController.addWater(-250)
                    }
                    Label {
                        anchors.centerIn: parent
                        color: "#e2e8f0"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        text: "-250 ml"
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 46
                    Layout.fillHeight: true
                    radius: 10
                    color: resetHover.hovered ? Qt.rgba(0.94, 0.27, 0.27, 0.24) : Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: resetHover.hovered ? "#ef4444" : Qt.rgba(1, 1, 1, 0.16)

                    HoverHandler { id: resetHover }
                    ToolTip.visible: resetHover.hovered
                    ToolTip.delay: 250
                    ToolTip.text: "Reset today's hydration"

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: hydrationController.resetToday()
                    }
                    Label {
                        anchors.centerIn: parent
                        color: resetHover.hovered ? "#fca5a5" : "#94a3b8"
                        font.pixelSize: 15
                        font.weight: Font.Bold
                        text: "↺"
                    }
                }
            }
        }
    }
}
