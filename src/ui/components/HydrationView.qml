pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * Dedicated Hydration Tracker tab (YetiAmbush replacement) matching CatchyPills'
 * #1E1E2E dark glassmorphism and #00E5A3 emerald theme.
 */
Item {
    id: root

    readonly property int pct: Math.round(hydrationController.progress * 100)

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        // Top status strip
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            radius: 10
            color: Qt.rgba(0.16, 0.16, 0.24, 0.66)
            border.width: 1
            border.color: hydrationController.remindersEnabled
                          ? Qt.rgba(0.0, 0.90, 0.64, 0.28)
                          : Qt.rgba(1, 1, 1, 0.12)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 7
                    Layout.preferredHeight: 7
                    radius: 3.5
                    color: hydrationController.remindersEnabled ? "#00e5a3" : "#64748b"
                }

                Label {
                    Layout.fillWidth: true
                    color: "#e2e8f0"
                    font.pixelSize: 11
                    text: hydrationController.remindersEnabled
                          ? "90m daytime reminders active (07:00–20:00)"
                          : "Hydration reminders paused"
                }

                Label {
                    color: "#94a3b8"
                    font.pixelSize: 11
                    text: "Last drink: " + hydrationController.lastLoggedText
                }
            }
        }

        // Main Hydration Progress Card
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 14
            color: Qt.rgba(0.16, 0.16, 0.24, 0.72)
            border.width: 1
            border.color: Qt.rgba(0.0, 0.90, 0.64, 0.26)

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 16

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    Label {
                        font.pixelSize: 28
                        text: "💧"
                    }

                    ColumnLayout {
                        spacing: 2

                        Label {
                            color: "#f8fafc"
                            font.pixelSize: 22
                            font.weight: Font.Bold
                            text: hydrationController.currentMl + " / " + hydrationController.targetMl + " ml"
                        }

                        Label {
                            color: "#94a3b8"
                            font.pixelSize: 11
                            text: hydrationController.currentMl >= hydrationController.targetMl
                                  ? "Daily hydration goal reached!"
                                  : ((hydrationController.targetMl - hydrationController.currentMl) + " ml remaining today")
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Rectangle {
                        Layout.preferredWidth: pctLbl.implicitWidth + 20
                        Layout.preferredHeight: 32
                        radius: 10
                        color: Qt.rgba(0.0, 0.90, 0.64, 0.16)
                        border.width: 1
                        border.color: Qt.rgba(0.0, 0.90, 0.64, 0.45)

                        Label {
                            id: pctLbl
                            anchors.centerIn: parent
                            color: "#00e5a3"
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            text: root.pct + "%"
                        }
                    }
                }

                // Emerald progress bar
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 14
                    radius: 7
                    color: Qt.rgba(1, 1, 1, 0.08)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.10)

                    Rectangle {
                        width: Math.max(0, Math.min(parent.width, parent.width * hydrationController.progress))
                        height: parent.height
                        radius: 7
                        color: "#00e5a3"
                        Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                    }
                }

                Item { Layout.fillHeight: true }

                // Quick-add Yeti & Undo/Reset action row
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        radius: 10
                        color: smallYetiHover.hovered
                               ? Qt.rgba(0.0, 0.90, 0.64, 0.28)
                               : Qt.rgba(0.0, 0.90, 0.64, 0.14)
                        border.width: 1
                        border.color: "#00e5a3"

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
                                color: "#00e5a3"
                                font.pixelSize: 13
                                font.weight: Font.Bold
                                text: "+796 ml"
                            }
                            Label {
                                anchors.horizontalCenter: parent.horizontalCenter
                                color: "#cbd5e1"
                                font.pixelSize: 10
                                text: "Small Yeti"
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        radius: 10
                        color: largeYetiHover.hovered
                               ? Qt.rgba(0.0, 0.90, 0.64, 0.28)
                               : Qt.rgba(0.0, 0.90, 0.64, 0.14)
                        border.width: 1
                        border.color: "#00e5a3"

                        HoverHandler { id: largeYetiHover }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: hydrationController.addWater(1390)
                        }

                        Column {
                            anchors.centerIn: parent
                            spacing: 1
                            Label {
                                anchors.horizontalCenter: parent.horizontalCenter
                                color: "#00e5a3"
                                font.pixelSize: 13
                                font.weight: Font.Bold
                                text: "+1.39 L"
                            }
                            Label {
                                anchors.horizontalCenter: parent.horizontalCenter
                                color: "#cbd5e1"
                                font.pixelSize: 10
                                text: "Large Yeti"
                            }
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 88
                        Layout.preferredHeight: 46
                        radius: 10
                        color: undoHover.hovered
                               ? Qt.rgba(1, 1, 1, 0.14)
                               : Qt.rgba(1, 1, 1, 0.06)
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
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            text: "-250 ml"
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 46
                        Layout.preferredHeight: 46
                        radius: 10
                        color: resetHover.hovered
                               ? Qt.rgba(0.94, 0.27, 0.27, 0.24)
                               : Qt.rgba(1, 1, 1, 0.06)
                        border.width: 1
                        border.color: resetHover.hovered
                                      ? "#ef4444"
                                      : Qt.rgba(1, 1, 1, 0.16)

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
                            font.pixelSize: 16
                            font.weight: Font.Bold
                            text: "↺"
                        }
                    }
                }
            }
        }
    }
}
