import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Window {
    id: root
    width: 560
    height: 680
    minimumWidth: 500
    minimumHeight: 560
    title: "CatchyPills Settings"
    color: "#1e1e2e"

    property bool revealIotKey: false
    property bool revealSolarKey: false
    property bool revealWorklogKey: false
    property string envFeedbackText: ""
    property int activeSettingsTab: 0

    component EmeraldSwitch: Switch {
        id: sw
        implicitHeight: 28
        leftPadding: 0
        rightPadding: 0
        spacing: 10
        indicator: Rectangle {
            implicitWidth: 38
            implicitHeight: 20
            x: sw.leftPadding
            y: (sw.height - height) / 2
            radius: 10
            color: sw.checked
                   ? Qt.rgba(0.0, 0.90, 0.64, 0.24)
                   : Qt.rgba(1, 1, 1, 0.08)
            border.width: 1
            border.color: sw.checked ? "#00e5a3" : Qt.rgba(1, 1, 1, 0.18)

            Rectangle {
                x: sw.checked ? parent.width - width - 3 : 3
                anchors.verticalCenter: parent.verticalCenter
                width: 14
                height: 14
                radius: 7
                color: sw.checked ? "#00e5a3" : "#94a3b8"
                Behavior on x { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }
            }
        }
        contentItem: Text {
            text: sw.text
            color: "#e2e8f0"
            font.pixelSize: 12
            font.weight: Font.Medium
            verticalAlignment: Text.AlignVCenter
            leftPadding: sw.indicator.width + sw.spacing
        }
    }

    component EmeraldSlider: Slider {
        id: sl
        implicitHeight: 24
        background: Rectangle {
            x: sl.leftPadding
            y: sl.topPadding + sl.availableHeight / 2 - height / 2
            implicitWidth: 200
            implicitHeight: 4
            width: sl.availableWidth
            height: implicitHeight
            radius: 2
            color: Qt.rgba(1, 1, 1, 0.10)

            Rectangle {
                width: sl.visualPosition * parent.width
                height: parent.height
                radius: 2
                color: "#00e5a3"
            }
        }
        handle: Rectangle {
            x: sl.leftPadding + sl.visualPosition * (sl.availableWidth - width)
            y: sl.topPadding + sl.availableHeight / 2 - height / 2
            implicitWidth: 14
            implicitHeight: 14
            radius: 7
            color: sl.pressed ? "#f8fafc" : "#00e5a3"
            border.width: 2
            border.color: "#1e1e2e"
        }
    }
    readonly property var iotTileSpecs: [
        { key: "IOT_ENTITY_OFFICE_AC", label: "Gree AC (Office)", placeholder: "e.g. climate.shed_ac" },
        { key: "IOT_ENTITY_MITSUBISHI_AC", label: "Mitsubishi AC (House)", placeholder: "e.g. climate.melview_38_8d_3d_4b_c9_ae" },
        { key: "IOT_ENTITY_OFFICE_FAN", label: "Arlec Fan", placeholder: "e.g. fan.office_fan" },
        { key: "IOT_ENTITY_OFFICE_OUTLET", label: "Power Outlet", placeholder: "e.g. switch.office_socket" },
        { key: "IOT_ENTITY_OFFICE_LAMP", label: "Desk Lamp (Olamp)", placeholder: "e.g. light.office_olamp" }
    ]

    function syncEnvFields() {
        iotWebhookField.text = configManager.envValue("IOT_HA_URL") !== ""
                               ? configManager.envValue("IOT_HA_URL")
                               : configManager.envValue("IOT_WEBHOOK_BASE")
        iotKeyField.text = configManager.envValue("IOT_API_KEY")
        for (var i = 0; i < iotTileSpecs.length; ++i) {
            var item = iotEntityRepeater.itemAt(i)
            if (item) {
                item.entityText = configManager.envValue(iotTileSpecs[i].key)
            }
        }
        solarGenEntityField.text = configManager.envValue("SOLAR_GEN_ENTITY")
        solarLoadEntityField.text = configManager.envValue("SOLAR_LOAD_ENTITY")
        solarUrlField.text = configManager.envValue("SOLAR_API_URL")
        solarKeyField.text = configManager.envValue("SOLAR_API_KEY")
        var pollMs = parseInt(configManager.envValue("SOLAR_POLL_INTERVAL_MS", "15000"), 10)
        solarIntervalField.text = isNaN(pollMs) || pollMs <= 0
                                  ? "15"
                                  : Math.max(2, Math.round(pollMs / 1000)).toString()
        worklogDbField.text = configManager.envValue("WORKLOG_DB_PATH")
        worklogTableField.text = configManager.envValue("WORKLOG_DB_TABLE")
        worklogApiUrlField.text = configManager.envValue("WORKLOG_API_URL")
        worklogApiKeyField.text = configManager.envValue("WORKLOG_API_KEY")
    }

    function saveEnvFields() {
        var secs = parseInt(solarIntervalField.text, 10)
        var intervalMs = (!isNaN(secs) && secs >= 2) ? (secs * 1000).toString() : ""
        var entries = {
            "IOT_WEBHOOK_BASE": iotWebhookField.text,
            "IOT_API_KEY": iotKeyField.text,
            "SOLAR_GEN_ENTITY": solarGenEntityField.text,
            "SOLAR_LOAD_ENTITY": solarLoadEntityField.text,
            "SOLAR_API_URL": solarUrlField.text,
            "SOLAR_API_KEY": solarKeyField.text,
            "SOLAR_POLL_INTERVAL_MS": intervalMs,
            "WORKLOG_DB_PATH": worklogDbField.text,
            "WORKLOG_DB_TABLE": worklogTableField.text,
            "WORKLOG_API_URL": worklogApiUrlField.text,
            "WORKLOG_API_KEY": worklogApiKeyField.text
        }
        for (var i = 0; i < iotTileSpecs.length; ++i) {
            var item = iotEntityRepeater.itemAt(i)
            if (item) {
                entries[iotTileSpecs[i].key] = item.entityText
            }
        }
        var ok = configManager.saveIntegrationEnv(entries)
        envFeedbackText = ok
            ? "Saved & applied to " + configManager.envFilePath
            : "Failed writing " + configManager.envFilePath
        if (ok) {
            envFeedbackReset.restart()
        }
    }

    Component.onCompleted: syncEnvFields()
    onVisibleChanged: if (visible) syncEnvFields()

    Timer {
        id: envFeedbackReset
        interval: 3500
        onTriggered: root.envFeedbackText = ""
    }

    FolderDialog {
        id: screenshotsFolderDialog
        title: "Choose Default Screenshots Folder"
        currentFolder: "file://" + configManager.screenshotsDir
        onAccepted: configManager.setScreenshotsDirFromUrl(selectedFolder)
    }

    FileDialog {
        id: worklogDbDialog
        title: "Select Worklog SQLite Database"
        nameFilters: ["SQLite databases (*.db *.db3 *.sqlite *.sqlite3)", "All files (*)"]
        onAccepted: worklogDbField.text = configManager.urlToLocalPath(selectedFile)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top Header + Pill Tab Strip
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.topMargin: 16
            Layout.bottomMargin: 10
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: "CatchyPills Preferences"
                    color: "#f8fafc"
                    font.pixelSize: 17
                    font.bold: true
                }
                Item { Layout.fillWidth: true }
                Rectangle {
                    implicitWidth: daemonLbl.implicitWidth + 16
                    implicitHeight: 22
                    radius: 11
                    color: appController.daemonOnline
                           ? Qt.rgba(0.0, 0.90, 0.64, 0.12)
                           : Qt.rgba(0.96, 0.62, 0.04, 0.14)
                    border.width: 1
                    border.color: appController.daemonOnline
                                  ? Qt.rgba(0.0, 0.90, 0.64, 0.35)
                                  : Qt.rgba(0.96, 0.62, 0.04, 0.40)

                    Label {
                        id: daemonLbl
                        anchors.centerIn: parent
                        text: appController.daemonStatusText
                        color: appController.daemonOnline ? "#00e5a3" : "#f59e0b"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: ["Display & Tabs", "Capture & System", "Integrations", "Hydration"]
                    delegate: Rectangle {
                        id: sTab
                        required property int index
                        required property string modelData
                        readonly property bool selected: root.activeSettingsTab === index
                        Layout.preferredHeight: 30
                        Layout.preferredWidth: sTabLbl.implicitWidth + 24
                        radius: 10
                        color: selected
                               ? Qt.rgba(0.0, 0.90, 0.64, 0.16)
                               : (sTabHover.hovered ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.04))
                        border.width: 1
                        border.color: selected ? "#00e5a3" : Qt.rgba(1, 1, 1, 0.10)

                        HoverHandler { id: sTabHover }
                        TapHandler { onTapped: root.activeSettingsTab = sTab.index }

                        Label {
                            id: sTabLbl
                            anchors.centerIn: parent
                            text: sTab.modelData
                            color: sTab.selected ? "#00e5a3" : "#cbd5e1"
                            font.pixelSize: 12
                            font.weight: sTab.selected ? Font.DemiBold : Font.Medium
                        }
                    }
                }

                Item { Layout.fillWidth: true }
            }
        }

        ScrollView {
            id: settingsScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                x: 18
                width: Math.max(200, settingsScroll.availableWidth - 36)
                spacing: 14

            // -----------------------------------------------------------------
            // 1. Display & Position
            // -----------------------------------------------------------------
            Rectangle {
                visible: root.activeSettingsTab === 0
                Layout.fillWidth: true
                Layout.preferredHeight: displayCol.implicitHeight + 28
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.04)
                border.width: 1
                border.color: Qt.rgba(0.0, 0.90, 0.64, 0.16)

                ColumnLayout {
                    id: displayCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Label {
                        color: "#00e5a3"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        text: "Display & Position"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.preferredWidth: 160
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Target Monitor"
                        }
                        ComboBox {
                            id: monitorCombo
                            Layout.fillWidth: true
                            model: configManager.availableMonitors
                            currentIndex: Math.max(0, configManager.availableMonitors.indexOf(configManager.targetMonitor))
                            onActivated: configManager.targetMonitor = currentText
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                color: "#e2e8f0"
                                font.pixelSize: 12
                                text: "Horizontal Offset: " + configManager.horizontalOffset + " px"
                            }
                            Item { Layout.fillWidth: true }
                            Button {
                                text: "Center (0)"
                                onClicked: configManager.horizontalOffset = 0
                            }
                        }
                        EmeraldSlider {
                            Layout.fillWidth: true
                            from: -1000
                            to: 1000
                            stepSize: 10
                            value: configManager.horizontalOffset
                            onMoved: configManager.horizontalOffset = Math.round(value)
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Label {
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Top Margin: " + configManager.topMargin + " px"
                        }
                        EmeraldSlider {
                            Layout.fillWidth: true
                            from: 0
                            to: 64
                            stepSize: 1
                            value: configManager.topMargin
                            onMoved: configManager.topMargin = Math.round(value)
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Label {
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Collapse Hover Delay: " + configManager.collapseDelayMs + " ms"
                        }
                        EmeraldSlider {
                            Layout.fillWidth: true
                            from: 100
                            to: 1000
                            stepSize: 20
                            value: configManager.collapseDelayMs
                            onMoved: configManager.collapseDelayMs = Math.round(value)
                        }
                    }

                    EmeraldSwitch {
                        Layout.fillWidth: true
                        text: "Auto-hide on Fullscreen Apps & Games"
                        checked: configManager.autoHideFullscreen
                        onToggled: configManager.autoHideFullscreen = checked
                    }
                }
            }

            // -----------------------------------------------------------------
            // Dashboard Tabs Visibility
            // -----------------------------------------------------------------
            Rectangle {
                visible: root.activeSettingsTab === 0
                Layout.fillWidth: true
                Layout.preferredHeight: tabsCol.implicitHeight + 28
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.04)
                border.width: 1
                border.color: Qt.rgba(0.0, 0.90, 0.64, 0.16)

                ColumnLayout {
                    id: tabsCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8

                    Label {
                        color: "#00e5a3"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        text: "Dashboard Tabs"
                    }

                    Label {
                        Layout.fillWidth: true
                        color: "#94a3b8"
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        text: "Choose which tabs appear in the expanded Dynamic Island."
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 16
                        rowSpacing: 6

                        EmeraldSwitch {
                            Layout.fillWidth: true
                            text: "Media"
                            checked: configManager.enableMedia
                            onToggled: configManager.enableMedia = checked
                        }

                        EmeraldSwitch {
                            Layout.fillWidth: true
                            text: "Search"
                            checked: configManager.enableSearch
                            onToggled: configManager.enableSearch = checked
                        }

                        EmeraldSwitch {
                            Layout.fillWidth: true
                            text: "Notes"
                            checked: configManager.enableNotes
                            onToggled: configManager.enableNotes = checked
                        }

                        EmeraldSwitch {
                            Layout.fillWidth: true
                            text: "ITSM"
                            checked: configManager.enableITSM
                            onToggled: configManager.enableITSM = checked
                        }

                        EmeraldSwitch {
                            Layout.fillWidth: true
                            text: "Capture"
                            checked: configManager.enableCapture
                            onToggled: configManager.enableCapture = checked
                        }

                        EmeraldSwitch {
                            Layout.fillWidth: true
                            text: "IoT"
                            checked: configManager.enableIoT
                            onToggled: configManager.enableIoT = checked
                        }

                        EmeraldSwitch {
                            Layout.fillWidth: true
                            text: "Cameras"
                            checked: configManager.enableCameras
                            onToggled: configManager.enableCameras = checked
                        }

                        EmeraldSwitch {
                            Layout.fillWidth: true
                            text: "Hydration"
                            checked: configManager.enableHydration
                            onToggled: configManager.enableHydration = checked
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // 2. Clipboard
            // -----------------------------------------------------------------
            Rectangle {
                visible: root.activeSettingsTab === 1
                Layout.fillWidth: true
                Layout.preferredHeight: clipCol.implicitHeight + 28
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.04)
                border.width: 1
                border.color: Qt.rgba(0.0, 0.90, 0.64, 0.16)

                ColumnLayout {
                    id: clipCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Label {
                        color: "#00e5a3"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        text: "Clipboard"
                    }

                    EmeraldSwitch {
                        Layout.fillWidth: true
                        text: "Pause Clipboard Capture"
                        checked: configManager.clipboardPaused
                        onToggled: configManager.clipboardPaused = checked
                    }
                }
            }

            // -----------------------------------------------------------------
            // 3. OmniShot Capture & System
            // -----------------------------------------------------------------
            Rectangle {
                visible: root.activeSettingsTab === 1
                Layout.fillWidth: true
                Layout.preferredHeight: capCol.implicitHeight + 28
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.04)
                border.width: 1
                border.color: Qt.rgba(0.0, 0.90, 0.64, 0.16)

                ColumnLayout {
                    id: capCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Label {
                        color: "#00e5a3"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        text: "OmniShot Capture & System"
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Label {
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Default Screenshots Save Folder"
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            TextField {
                                Layout.fillWidth: true
                                text: configManager.screenshotsDir
                                onEditingFinished: configManager.screenshotsDir = text
                            }
                            Button {
                                text: "Browse..."
                                onClicked: screenshotsFolderDialog.open()
                            }
                        }
                    }

                    EmeraldSwitch {
                        Layout.fillWidth: true
                        text: "Auto-copy Capture to Wayland Clipboard"
                        checked: configManager.autoCopyCapture
                        onToggled: configManager.autoCopyCapture = checked
                    }

                    EmeraldSwitch {
                        Layout.fillWidth: true
                        text: "Start with System (KDE Autostart)"
                        checked: configManager.startWithSystem
                        onToggled: configManager.startWithSystem = checked
                    }
                }
            }

            // -----------------------------------------------------------------
            // 4. Weather
            // -----------------------------------------------------------------
            Rectangle {
                visible: root.activeSettingsTab === 1
                Layout.fillWidth: true
                Layout.preferredHeight: weatherCol.implicitHeight + 28
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.04)
                border.width: 1
                border.color: Qt.rgba(0.0, 0.90, 0.64, 0.16)

                ColumnLayout {
                    id: weatherCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Label {
                        color: "#00e5a3"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        text: "Weather"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Label {
                                color: "#e2e8f0"
                                text: "Latitude (-90 to 90)"
                            }
                            TextField {
                                id: latField
                                Layout.fillWidth: true
                                inputMethodHints: Qt.ImhFormattedNumbersOnly
                                validator: DoubleValidator {
                                    bottom: -90.0
                                    top: 90.0
                                    decimals: 4
                                    notation: DoubleValidator.StandardNotation
                                }
                                text: configManager.weatherLatitude.toString()
                                onEditingFinished: {
                                    var parsed = parseFloat(text)
                                    if (!isNaN(parsed)) {
                                        configManager.weatherLatitude = parsed
                                    } else {
                                        text = configManager.weatherLatitude.toString()
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Label {
                                color: "#e2e8f0"
                                text: "Longitude (-180 to 180)"
                            }
                            TextField {
                                id: lonField
                                Layout.fillWidth: true
                                inputMethodHints: Qt.ImhFormattedNumbersOnly
                                validator: DoubleValidator {
                                    bottom: -180.0
                                    top: 180.0
                                    decimals: 4
                                    notation: DoubleValidator.StandardNotation
                                }
                                text: configManager.weatherLongitude.toString()
                                onEditingFinished: {
                                    var parsed = parseFloat(text)
                                    if (!isNaN(parsed)) {
                                        configManager.weatherLongitude = parsed
                                    } else {
                                        text = configManager.weatherLongitude.toString()
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            color: "#94a3b8"
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            text: "Updates the Open-Meteo 7-day forecast immediately when coordinates change."
                        }
                        Button {
                            text: "Apply"
                            onClicked: {
                                var latVal = parseFloat(latField.text)
                                var lonVal = parseFloat(lonField.text)
                                if (!isNaN(latVal)) {
                                    configManager.weatherLatitude = latVal
                                }
                                if (!isNaN(lonVal)) {
                                    configManager.weatherLongitude = lonVal
                                }
                            }
                        }
                        Button {
                            text: "Default"
                            onClicked: {
                                configManager.weatherLatitude = -27.82
                                configManager.weatherLongitude = 152.96
                                latField.text = configManager.weatherLatitude.toString()
                                lonField.text = configManager.weatherLongitude.toString()
                            }
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // Hydration Tab: Goals & Bottles (YetiAmbush Parity)
            // -----------------------------------------------------------------
            Rectangle {
                visible: root.activeSettingsTab === 3
                Layout.fillWidth: true
                Layout.preferredHeight: hydrationGoalsCol.implicitHeight + 28
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.04)
                border.width: 1
                border.color: Qt.rgba(0.0, 0.90, 0.64, 0.16)

                ColumnLayout {
                    id: hydrationGoalsCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Label {
                        color: "#00e5a3"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        text: "Goals & Bottle Sizes"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            Layout.preferredWidth: 165
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Daily Goal (ml)"
                        }
                        TextField {
                            id: hydrationGoalField
                            Layout.fillWidth: true
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator { bottom: 500; top: 10000 }
                            text: hydrationController.targetMl.toString()
                            onEditingFinished: {
                                var parsed = parseInt(text, 10)
                                if (!isNaN(parsed)) {
                                    hydrationController.targetMl = parsed
                                } else {
                                    text = hydrationController.targetMl.toString()
                                }
                            }
                        }
                        Button {
                            text: "2000"
                            onClicked: {
                                hydrationController.targetMl = 2000
                                hydrationGoalField.text = "2000"
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            Layout.preferredWidth: 165
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Default Drink / Sip (ml)"
                        }
                        TextField {
                            id: hydrationDrinkField
                            Layout.fillWidth: true
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator { bottom: 25; top: 2000 }
                            text: hydrationController.amountPerDrinkMl.toString()
                            onEditingFinished: {
                                var parsed = parseInt(text, 10)
                                if (!isNaN(parsed)) {
                                    hydrationController.amountPerDrinkMl = parsed
                                } else {
                                    text = hydrationController.amountPerDrinkMl.toString()
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            Layout.preferredWidth: 165
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Yeti Bottle Size"
                        }
                        ComboBox {
                            id: yetiCombo
                            Layout.fillWidth: true
                            model: ["1.39L (1390 ml)", "796 ml", "Custom"]
                            currentIndex: hydrationController.yetiSizeMl === 1390 ? 0
                                          : (hydrationController.yetiSizeMl === 796 ? 1 : 2)
                            onActivated: {
                                if (currentIndex === 0) {
                                    hydrationController.yetiSizeMl = 1390
                                } else if (currentIndex === 1) {
                                    hydrationController.yetiSizeMl = 796
                                }
                            }
                        }
                    }

                    RowLayout {
                        visible: yetiCombo.currentIndex === 2
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            Layout.preferredWidth: 165
                            color: "#94a3b8"
                            font.pixelSize: 12
                            text: "Custom Yeti Size (ml)"
                        }
                        TextField {
                            Layout.fillWidth: true
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator { bottom: 100; top: 5000 }
                            text: hydrationController.yetiSizeMl.toString()
                            onEditingFinished: {
                                var parsed = parseInt(text, 10)
                                if (!isNaN(parsed)) {
                                    hydrationController.yetiSizeMl = parsed
                                }
                            }
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // Hydration Tab: Reminder Schedule & Quiet Hours
            // -----------------------------------------------------------------
            Rectangle {
                visible: root.activeSettingsTab === 3
                Layout.fillWidth: true
                Layout.preferredHeight: hydrationSchedCol.implicitHeight + 28
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.04)
                border.width: 1
                border.color: Qt.rgba(0.0, 0.90, 0.64, 0.16)

                ColumnLayout {
                    id: hydrationSchedCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Label {
                        color: "#00e5a3"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        text: "Reminder Schedule & Quiet Hours"
                    }

                    EmeraldSwitch {
                        Layout.fillWidth: true
                        text: "Enable Hydration Reminders (" + hydrationController.engineState + ")"
                        checked: hydrationController.remindersEnabled
                        onToggled: hydrationController.remindersEnabled = checked
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Label {
                            Layout.preferredWidth: 165
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Timing Strategy"
                        }
                        ComboBox {
                            Layout.fillWidth: true
                            model: ["Scheduled Interval (Fixed)", "Random Ambush (Min–Max)"]
                            currentIndex: hydrationController.mode === 1 ? 0 : 1
                            onActivated: hydrationController.mode = (currentIndex === 0 ? 1 : 2)
                        }
                    }

                    ColumnLayout {
                        visible: hydrationController.mode === 1
                        Layout.fillWidth: true
                        spacing: 4
                        Label {
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Scheduled Interval: " + hydrationController.scheduledIntervalMin + " min"
                        }
                        EmeraldSlider {
                            Layout.fillWidth: true
                            from: 5
                            to: 120
                            stepSize: 5
                            value: hydrationController.scheduledIntervalMin
                            onMoved: hydrationController.scheduledIntervalMin = Math.round(value)
                        }
                    }

                    ColumnLayout {
                        visible: hydrationController.mode === 2
                        Layout.fillWidth: true
                        spacing: 6
                        Label {
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Random Ambush Window: " + hydrationController.randomMin + "–" + hydrationController.randomMax + " min"
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Label { color: "#94a3b8"; font.pixelSize: 11; text: "Min" }
                            EmeraldSlider {
                                Layout.fillWidth: true
                                from: 5
                                to: 120
                                stepSize: 5
                                value: hydrationController.randomMin
                                onMoved: hydrationController.randomMin = Math.round(value)
                            }
                            Label { color: "#94a3b8"; font.pixelSize: 11; text: "Max" }
                            EmeraldSlider {
                                Layout.fillWidth: true
                                from: 10
                                to: 180
                                stepSize: 5
                                value: hydrationController.randomMax
                                onMoved: hydrationController.randomMax = Math.round(value)
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            Layout.preferredWidth: 165
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Quiet Hours (HH:mm)"
                        }
                        TextField {
                            Layout.fillWidth: true
                            placeholderText: "04:30"
                            text: hydrationController.quietStart
                            onEditingFinished: hydrationController.setQuietStart(text)
                        }
                        Label { color: "#94a3b8"; text: "to" }
                        TextField {
                            Layout.fillWidth: true
                            placeholderText: "06:00"
                            text: hydrationController.quietEnd
                            onEditingFinished: hydrationController.setQuietEnd(text)
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // Hydration Tab: Quotes, Audio & Test Actions
            // -----------------------------------------------------------------
            Rectangle {
                visible: root.activeSettingsTab === 3
                Layout.fillWidth: true
                Layout.preferredHeight: hydrationNotifCol.implicitHeight + 28
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.04)
                border.width: 1
                border.color: Qt.rgba(0.0, 0.90, 0.64, 0.16)

                ColumnLayout {
                    id: hydrationNotifCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Label {
                        color: "#00e5a3"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        text: "Notifications, Quotes & Audio"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            Layout.preferredWidth: 165
                            color: "#e2e8f0"
                            font.pixelSize: 12
                            text: "Quote Style"
                        }
                        ComboBox {
                            id: quoteStyleCombo
                            Layout.fillWidth: true
                            model: ["Unhinged", "Polite", "Mixed", "Custom"]
                            currentIndex: Math.max(0, model.indexOf(hydrationController.quoteStyle))
                            onActivated: hydrationController.quoteStyle = currentText
                        }
                    }

                    RowLayout {
                        visible: hydrationController.quoteStyle === "Custom"
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            Layout.preferredWidth: 165
                            color: "#94a3b8"
                            font.pixelSize: 12
                            text: "Custom Quote"
                        }
                        TextField {
                            Layout.fillWidth: true
                            text: hydrationController.customQuote
                            onEditingFinished: hydrationController.customQuote = text
                        }
                    }

                    EmeraldSwitch {
                        Layout.fillWidth: true
                        text: "Play Alert Drop Sound (drop.wav)"
                        checked: hydrationController.playSound
                        onToggled: hydrationController.playSound = checked
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Button {
                            text: "Test Reminder"
                            onClicked: hydrationController.sendTestReminder()
                        }
                        Button {
                            text: "Snooze 15m"
                            onClicked: hydrationController.snooze(15, "15m")
                        }
                        Button {
                            text: "Rest of Day"
                            onClicked: hydrationController.snoozeRestOfDay()
                        }
                        Item { Layout.fillWidth: true }
                        Button {
                            text: "Reset Today"
                            onClicked: hydrationController.resetToday()
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // 6. Bespoke Integrations (Advanced)
            // -----------------------------------------------------------------
            Rectangle {
                visible: root.activeSettingsTab === 2
                Layout.fillWidth: true
                Layout.preferredHeight: bespokeCol.implicitHeight + 28
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.04)
                border.width: 1
                border.color: Qt.rgba(0.0, 0.90, 0.64, 0.16)

                ColumnLayout {
                    id: bespokeCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Label {
                        color: "#00e5a3"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        text: "Bespoke Integrations (Advanced)"
                    }

                    Label {
                        Layout.fillWidth: true
                        color: "#94a3b8"
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        text: "Secrets & endpoints save locally to " + configManager.envFilePath + " (0600, excluded from git). Toggle a module on to configure its endpoint."
                    }

                    EmeraldSwitch {
                        Layout.fillWidth: true
                        text: "ServiceNow ITSM Prompt Generator"
                        checked: configManager.enableITSM
                        onToggled: configManager.enableITSM = checked
                    }

                    EmeraldSwitch {
                        Layout.fillWidth: true
                        text: "IoT & Smart Device Controls"
                        checked: configManager.enableIoT
                        onToggled: configManager.enableIoT = checked
                    }

                    Rectangle {
                        visible: configManager.enableIoT
                        Layout.fillWidth: true
                        Layout.preferredHeight: iotCfgCol.implicitHeight + 20
                        radius: 10
                        color: Qt.rgba(0.118, 0.118, 0.180, 0.72)
                        border.width: 1
                        border.color: Qt.rgba(0.0, 0.90, 0.64, 0.25)

                        ColumnLayout {
                            id: iotCfgCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8

                            Label {
                                Layout.fillWidth: true
                                color: "#e2e8f0"
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                text: "Home Assistant URL or Webhook Base (IOT_WEBHOOK_BASE)"
                            }

                            TextField {
                                id: iotWebhookField
                                Layout.fillWidth: true
                                placeholderText: "e.g. http://192.168.1.244:8123"
                            }

                            Label {
                                Layout.fillWidth: true
                                color: "#e2e8f0"
                                font.pixelSize: 11
                                text: "Long-Lived Access Token / Bearer Key (IOT_API_KEY)"
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                TextField {
                                    id: iotKeyField
                                    Layout.fillWidth: true
                                    echoMode: root.revealIotKey ? TextInput.Normal : TextInput.Password
                                    placeholderText: "Home Assistant Long-Lived Access Token"
                                }

                                Button {
                                    text: root.revealIotKey ? "Hide" : "Show"
                                    onClicked: root.revealIotKey = !root.revealIotKey
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                color: "#e2e8f0"
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                text: "Home Assistant Entity IDs (per tile)"
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 8
                                rowSpacing: 6

                                Repeater {
                                    id: iotEntityRepeater
                                    model: root.iotTileSpecs

                                    delegate: ColumnLayout {
                                        id: entityRow
                                        required property var modelData
                                        property alias entityText: entityInput.text
                                        Layout.fillWidth: true
                                        spacing: 3

                                        Label {
                                            Layout.fillWidth: true
                                            color: "#cbd5e1"
                                            font.pixelSize: 10
                                            text: entityRow.modelData.label
                                        }

                                        TextField {
                                            id: entityInput
                                            Layout.fillWidth: true
                                            text: configManager.envValue(entityRow.modelData.key)
                                            placeholderText: entityRow.modelData.placeholder
                                        }
                                    }
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                color: "#94a3b8"
                                font.pixelSize: 10
                                wrapMode: Text.WordWrap
                                text: "Set an entity_id (e.g. light.olamp) to call /api/services/<domain>/toggle, or leave blank to use legacy IOT_WEBHOOK_<ID> overrides."
                            }
                        }
                    }

                    EmeraldSwitch {
                        Layout.fillWidth: true
                        text: "Solar & Energy Telemetry"
                        checked: configManager.enableSolar
                        onToggled: configManager.enableSolar = checked
                    }

                    Rectangle {
                        visible: configManager.enableSolar
                        Layout.fillWidth: true
                        Layout.preferredHeight: solarCfgCol.implicitHeight + 20
                        radius: 10
                        color: Qt.rgba(0.118, 0.118, 0.180, 0.72)
                        border.width: 1
                        border.color: Qt.rgba(0.0, 0.90, 0.64, 0.25)

                        ColumnLayout {
                            id: solarCfgCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8

                            Label {
                                Layout.fillWidth: true
                                color: "#e2e8f0"
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                text: "Home Assistant Solar Entities"
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 4

                                    Label {
                                        color: "#94a3b8"
                                        font.pixelSize: 10
                                        text: "PV Generation Entity (SOLAR_GEN_ENTITY)"
                                    }

                                    TextField {
                                        id: solarGenEntityField
                                        Layout.fillWidth: true
                                        placeholderText: "e.g. sensor.beans_residence_plant_power"
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 4

                                    Label {
                                        color: "#94a3b8"
                                        font.pixelSize: 10
                                        text: "Household Load Entity (SOLAR_LOAD_ENTITY)"
                                    }

                                    TextField {
                                        id: solarLoadEntityField
                                        Layout.fillWidth: true
                                        placeholderText: "e.g. sensor.beans_residence_sensor_83128"
                                    }
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                color: "#64748b"
                                font.pixelSize: 10
                                wrapMode: Text.WordWrap
                                text: "Reuses your Home Assistant URL and token. Supports Sungrow and other inverters in W, kW, Wh, or kWh automatically."
                            }

                            Label {
                                Layout.fillWidth: true
                                color: "#e2e8f0"
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                text: "Direct Endpoint Override (Optional)"
                            }

                            TextField {
                                id: solarUrlField
                                Layout.fillWidth: true
                                placeholderText: "Leave blank to use Home Assistant entities above, or custom URL"
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 4

                                    Label {
                                        color: "#e2e8f0"
                                        font.pixelSize: 11
                                        text: "API Key (SOLAR_API_KEY, optional)"
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        TextField {
                                            id: solarKeyField
                                            Layout.fillWidth: true
                                            echoMode: root.revealSolarKey ? TextInput.Normal : TextInput.Password
                                            placeholderText: "Optional (reuses IOT_API_KEY if blank)"
                                        }

                                        Button {
                                            text: root.revealSolarKey ? "Hide" : "Show"
                                            onClicked: root.revealSolarKey = !root.revealSolarKey
                                        }
                                    }
                                }

                                ColumnLayout {
                                    Layout.preferredWidth: 110
                                    spacing: 4

                                    Label {
                                        color: "#e2e8f0"
                                        font.pixelSize: 11
                                        text: "Poll (sec)"
                                    }

                                    TextField {
                                        id: solarIntervalField
                                        Layout.fillWidth: true
                                        inputMethodHints: Qt.ImhDigitsOnly
                                        validator: IntValidator { bottom: 2; top: 300 }
                                        placeholderText: "15"
                                    }
                                }
                            }
                        }
                    }

                    EmeraldSwitch {
                        Layout.fillWidth: true
                        text: "Worklog & Timesheet Sync"
                        checked: configManager.enableWorklog
                        onToggled: configManager.enableWorklog = checked
                    }

                    Rectangle {
                        visible: configManager.enableWorklog
                        Layout.fillWidth: true
                        Layout.preferredHeight: worklogCfgCol.implicitHeight + 20
                        radius: 10
                        color: Qt.rgba(0.118, 0.118, 0.180, 0.72)
                        border.width: 1
                        border.color: Qt.rgba(0.0, 0.90, 0.64, 0.25)

                        ColumnLayout {
                            id: worklogCfgCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8

                            Label {
                                Layout.fillWidth: true
                                color: "#e2e8f0"
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                text: "Local/Mounted SQLite Database (WORKLOG_DB_PATH)"
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                TextField {
                                    id: worklogDbField
                                    Layout.fillWidth: true
                                    placeholderText: "Leave blank for ~/.local/share/CatchyPills/worklog.db3"
                                }

                                Button {
                                    text: "Browse..."
                                    onClicked: worklogDbDialog.open()
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                color: "#e2e8f0"
                                font.pixelSize: 11
                                text: "SQLite Table Name (WORKLOG_DB_TABLE, optional)"
                            }

                            TextField {
                                id: worklogTableField
                                Layout.fillWidth: true
                                placeholderText: "Auto-detects shifts/worklog or creates worklog_shifts"
                            }

                            Label {
                                Layout.fillWidth: true
                                color: "#e2e8f0"
                                font.pixelSize: 11
                                text: "HTTP Endpoint Fallback (WORKLOG_API_URL, used when DB path is blank)"
                            }

                            TextField {
                                id: worklogApiUrlField
                                Layout.fillWidth: true
                                placeholderText: "e.g. http://192.168.1.200:8501/api/worklog"
                            }

                            Label {
                                Layout.fillWidth: true
                                color: "#e2e8f0"
                                font.pixelSize: 11
                                text: "HTTP Bearer Token (WORKLOG_API_KEY, optional)"
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                TextField {
                                    id: worklogApiKeyField
                                    Layout.fillWidth: true
                                    echoMode: root.revealWorklogKey ? TextInput.Normal : TextInput.Password
                                    placeholderText: "Optional Bearer token"
                                }

                                Button {
                                    text: root.revealWorklogKey ? "Hide" : "Show"
                                    onClicked: root.revealWorklogKey = !root.revealWorklogKey
                                }
                            }
                        }
                    }

                }
            }

            Item { Layout.preferredHeight: 8 }
        }
        }

        // Sticky bottom action bar — always accessible without scrolling
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 54
            color: "#171726"

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Qt.rgba(0.0, 0.90, 0.64, 0.18)
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    color: root.envFeedbackText.startsWith("Failed") ? "#f59e0b" : "#00e5a3"
                    font.pixelSize: 11
                    text: root.envFeedbackText
                }

                Button {
                    text: "Reload .env"
                    onClicked: {
                        configManager.reloadEnv()
                        root.syncEnvFields()
                        root.envFeedbackText = "Reloaded from .env"
                        envFeedbackReset.restart()
                    }
                    background: Rectangle {
                        radius: 8
                        color: parent.hovered ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(1, 1, 1, 0.06)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.16)
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#e2e8f0"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                Button {
                    text: "Open .env"
                    onClicked: appController.openEnvFile()
                    background: Rectangle {
                        radius: 8
                        color: parent.hovered ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(1, 1, 1, 0.06)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.16)
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#e2e8f0"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                Button {
                    text: "Save & Apply"
                    onClicked: root.saveEnvFields()
                    background: Rectangle {
                        radius: 8
                        color: parent.hovered
                               ? Qt.rgba(0.0, 0.90, 0.64, 0.28)
                               : Qt.rgba(0.0, 0.90, 0.64, 0.18)
                        border.width: 1
                        border.color: "#00e5a3"
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "#00e5a3"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }
    }
}
