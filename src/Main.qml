import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtMultimedia

ApplicationWindow {
    id: win
    width: 1180
    height: 760
    minimumWidth: 860
    minimumHeight: 560
    visible: true
    title: "Lektor"
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property int pendingDeleteIndex: -1
    property bool confirmQuitVisible: false
    property bool textInputFocused: titleInput.activeFocus || textEditor.activeFocus || bookTitleInput.activeFocus

    // Sync playing audio file with Qt Multimedia player.
    MediaPlayer {
        id: player
        audioOutput: AudioOutput { id: audioOut; volume: 1.0 }
        source: backend.playingPath.length > 0 ? ("file://" + backend.playingPath) : ""
    }

    Connections {
        target: backend
        function onTextImported(title, content) {
            titleInput.text = title
            textEditor.text = content
        }
        function onGenerationFinished(firstFilePath) {
            if (titleInput.text.trim() === "" || titleInput.text === backend.nextPartTitle) {
                titleInput.text = backend.nextPartTitle
            }
        }
    }

    function togglePlayFile(path) {
        if (backend.playingPath === path) {
            if (player.playbackState === MediaPlayer.PlayingState)
                player.pause()
            else
                player.play()
        } else {
            backend.playingPath = path
            player.play()
        }
    }

    function requestQuit() {
        if (backend.busy) {
            confirmQuitVisible = true
        } else {
            Qt.quit()
        }
    }

    // Keyboard shortcuts: single-key bindings stay disabled while typing in an input.
    Shortcut { sequence: "?"; enabled: !win.textInputFocused; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.confirmQuitVisible = false; win.pendingDeleteIndex = -1 } }
    Shortcut { sequence: "Q"; enabled: !win.textInputFocused; context: Qt.ApplicationShortcut; onActivated: win.requestQuit() }
    Shortcut { sequence: "Ctrl+Q"; context: Qt.ApplicationShortcut; onActivated: win.requestQuit() }
    Shortcut {
        sequence: "Space"
        enabled: !win.textInputFocused && backend.playingPath.length > 0
        context: Qt.ApplicationShortcut
        onActivated: togglePlayFile(backend.playingPath)
    }
    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        context: Qt.ApplicationShortcut
        onActivated: {
            if (!backend.busy)
                backend.generate(titleInput.text, textEditor.text)
        }
    }
    Shortcut {
        sequence: "Ctrl+M"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (!backend.busy && backend.selectedClipCount >= 2)
                backend.mergeSelected(bookTitleInput.text, formatCombo.currentIndex === 0 ? "m4b" : "mp3")
        }
    }
    Shortcut { sequence: "Ctrl+O"; context: Qt.ApplicationShortcut; onActivated: backend.openOutputDir() }
    Shortcut { sequence: "Ctrl+I"; context: Qt.ApplicationShortcut; onActivated: backend.importTextFile() }

    onClosing: function(close) {
        if (backend.busy) {
            close.accepted = false
            confirmQuitVisible = true
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            // Top bar: app title, output folder controls, help trigger.
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    width: 10
                    height: 10
                    radius: 5
                    color: theme.accent
                }

                Label {
                    text: "Lektor"
                    font.pixelSize: 20
                    font.bold: true
                    color: "#f5f5f7"
                }

                Label {
                    text: qsTr("Chapters → Audio, Shorts & Audiobooks")
                    font.pixelSize: 13
                    color: "#8e8e98"
                    Layout.leftMargin: 4
                }

                Item { Layout.fillWidth: true }

                Rectangle {
                    color: "#18181d"
                    border.color: "#2a2a33"
                    border.width: 1
                    radius: Math.min(4, theme.radius)
                    implicitHeight: 34
                    implicitWidth: Math.min(360, folderPathLabel.implicitWidth + 24)

                    Label {
                        id: folderPathLabel
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 10
                        text: backend.outputDir
                        elide: Text.ElideMiddle
                        font.pixelSize: 12
                        color: "#b4b4c0"
                    }
                }

                Button {
                    text: qsTr("Folder")
                    flat: true
                    onClicked: backend.chooseOutputDir()
                }

                Button {
                    text: qsTr("Open Folder")
                    flat: true
                    onClicked: backend.openOutputDir()
                }

                Button {
                    text: "?"
                    flat: true
                    implicitWidth: 36
                    onClicked: win.helpVisible = !win.helpVisible
                }
            }

            // Inline error banner when a tool is missing or generation fails.
            Rectangle {
                Layout.fillWidth: true
                visible: backend.errorText.length > 0
                color: "#3b171b"
                border.color: "#a8323e"
                border.width: 1
                radius: theme.radius
                implicitHeight: errRow.implicitHeight + 16

                RowLayout {
                    id: errRow
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 10

                    Label {
                        Layout.fillWidth: true
                        text: backend.errorText
                        wrapMode: Text.WordWrap
                        color: "#ffd7db"
                        font.pixelSize: 13
                    }

                    Button {
                        text: qsTr("Dismiss")
                        flat: true
                        onClicked: backend.clearError()
                    }
                }
            }

            // Main two-pane workspace.
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 14

                // LEFT PANE: Chapter / Excerpt Studio
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 62
                    color: "#141418"
                    border.color: "#25252e"
                    border.width: 1
                    radius: theme.radius

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        // Title & import row
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            TextField {
                                id: titleInput
                                Layout.fillWidth: true
                                placeholderText: qsTr("Chapter or part name")
                                text: backend.nextPartTitle
                                font.pixelSize: 14
                                Material.roundedScale: theme.radius
                            }

                            Button {
                                text: qsTr("Import .txt")
                                flat: true
                                enabled: !backend.busy
                                onClicked: backend.importTextFile()
                            }

                            Button {
                                text: qsTr("Clear")
                                flat: true
                                enabled: !backend.busy && textEditor.text.length > 0
                                onClicked: {
                                    textEditor.text = ""
                                    titleInput.text = backend.nextPartTitle
                                }
                            }
                        }

                        // Voice + Speed + Pitch controls
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            ComboBox {
                                id: voiceCombo
                                Layout.preferredWidth: 295
                                model: backend.voices
                                textRole: "label"
                                valueRole: "id"
                                enabled: !backend.busy
                                currentIndex: {
                                    for (let i = 0; i < backend.voices.length; ++i) {
                                        if (backend.voices[i].id === backend.voice)
                                            return i
                                    }
                                    return 0
                                }
                                onActivated: backend.voice = backend.voices[currentIndex].id
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0

                                Label {
                                    text: qsTr("Speed: %1").arg(backend.formatRateLabel(backend.ratePercent))
                                    font.pixelSize: 11
                                    color: "#a0a0ae"
                                }

                                Slider {
                                    Layout.fillWidth: true
                                    from: -30
                                    to: 40
                                    stepSize: 5
                                    value: backend.ratePercent
                                    enabled: !backend.busy
                                    onMoved: backend.ratePercent = Math.round(value)
                                }
                            }

                            ColumnLayout {
                                Layout.preferredWidth: 130
                                spacing: 0
                                opacity: backend.currentVoiceIsPiper ? 0.45 : 1.0

                                Label {
                                    text: qsTr("Pitch: %1").arg(backend.formatPitchLabel(backend.pitchHz))
                                    font.pixelSize: 11
                                    color: "#a0a0ae"
                                }

                                Slider {
                                    Layout.fillWidth: true
                                    from: -20
                                    to: 20
                                    stepSize: 2
                                    value: backend.pitchHz
                                    enabled: !backend.busy && !backend.currentVoiceIsPiper
                                    onMoved: backend.pitchHz = Math.round(value)
                                }
                            }
                        }

                        // Shorts split & subtitle options
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Switch {
                                text: qsTr("Split for YouTube Shorts (~55 s)")
                                checked: backend.splitForShorts
                                enabled: !backend.busy
                                onToggled: backend.splitForShorts = checked
                            }

                            SpinBox {
                                visible: backend.splitForShorts
                                from: 350
                                to: 1200
                                stepSize: 50
                                value: backend.shortsMaxChars
                                enabled: !backend.busy
                                onValueModified: backend.shortsMaxChars = value
                            }

                            Label {
                                visible: backend.splitForShorts
                                text: qsTr("chars/part")
                                font.pixelSize: 12
                                color: "#8e8e98"
                            }

                            Item { Layout.fillWidth: true }

                            Switch {
                                text: backend.currentVoiceIsPiper ? qsTr("Save .srt subtitles (Edge only)") : qsTr("Save .srt subtitles")
                                checked: backend.writeSubtitles && !backend.currentVoiceIsPiper
                                enabled: !backend.busy && !backend.currentVoiceIsPiper
                                onToggled: backend.writeSubtitles = checked
                            }
                        }

                        // Main chapter paste editor
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            color: "#0e0e11"
                            border.color: textEditor.activeFocus ? theme.accent : "#272730"
                            border.width: 1
                            radius: theme.radius

                            ScrollView {
                                anchors.fill: parent
                                anchors.margins: 4
                                clip: true

                                TextArea {
                                    id: textEditor
                                    placeholderText: qsTr("Paste a chapter or excerpt here...")
                                    wrapMode: TextEdit.Wrap
                                    selectByMouse: true
                                    font.pixelSize: 14
                                    color: "#f0f0f4"
                                    background: null
                                }
                            }
                        }

                        // Live stats & generate button
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Label {
                                Layout.fillWidth: true
                                font.pixelSize: 12
                                color: "#9c9ca8"
                                text: {
                                    const _lang = translator.language
                                    const words = backend.countWords(textEditor.text)
                                    const dur = backend.previewDuration(textEditor.text)
                                    const chunks = backend.previewChunkCount(textEditor.text)
                                    if (words === 0)
                                        return qsTr("Ready. Paste text and press Ctrl+Enter to generate.")
                                    if (backend.splitForShorts && chunks > 1)
                                        return qsTr("%1 words · ~%2 · %n Shorts parts", "", chunks).arg(words).arg(dur)
                                    return qsTr("%1 words · ~%2").arg(words).arg(dur)
                                }
                            }

                            Button {
                                visible: backend.busy
                                text: qsTr("Cancel")
                                flat: true
                                onClicked: backend.cancelWork()
                            }

                            Button {
                                text: backend.busy ? qsTr("Generating...") : qsTr("Generate Audio")
                                enabled: !backend.busy && textEditor.text.trim().length > 0
                                highlighted: true
                                Material.background: theme.accent
                                Material.foreground: theme.accentForeground
                                onClicked: backend.generate(titleInput.text, textEditor.text)
                            }
                        }

                        // Progress + status footer
                        RowLayout {
                            Layout.fillWidth: true
                            visible: backend.busy || backend.statusText.length > 0
                            spacing: 10

                            ProgressBar {
                                visible: backend.busy
                                Layout.preferredWidth: 160
                                indeterminate: backend.progress <= 0.0
                                value: backend.progress
                            }

                            Label {
                                Layout.fillWidth: true
                                text: backend.statusText
                                font.pixelSize: 12
                                color: "#b6b6c2"
                                elide: Text.ElideRight
                            }
                        }
                    }
                }

                // RIGHT PANE: Saved Parts, Built-in Player & Audiobook Merger
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 38
                    color: "#141418"
                    border.color: "#25252e"
                    border.width: 1
                    radius: theme.radius

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        // Library header
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Label {
                                Layout.fillWidth: true
                                font.pixelSize: 15
                                font.bold: true
                                color: "#f5f5f7"
                                text: {
                                    const _lang = translator.language
                                    return qsTr("%n saved parts", "", backend.clips.length)
                                }
                            }

                            Button {
                                text: qsTr("All")
                                flat: true
                                implicitHeight: 30
                                onClicked: backend.selectAllClips(true)
                            }

                            Button {
                                text: qsTr("None")
                                flat: true
                                implicitHeight: 30
                                onClicked: backend.selectAllClips(false)
                            }

                            Button {
                                text: "↻"
                                flat: true
                                implicitWidth: 32
                                implicitHeight: 30
                                onClicked: backend.refreshClips()
                            }
                        }

                        // Clips list
                        ListView {
                            id: clipsList
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 6
                            model: backend.clips

                            Label {
                                anchors.centerIn: parent
                                visible: clipsList.count === 0
                                width: parent.width - 32
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                color: "#767682"
                                font.pixelSize: 13
                                text: qsTr("Generated chapters and Shorts parts will appear here. Play them directly or combine into one audiobook.")
                            }

                            delegate: Rectangle {
                                required property int index
                                required property var modelData
                                width: clipsList.width
                                height: 58
                                radius: Math.min(4, theme.radius)
                                color: backend.playingPath === modelData.path ? "#20202a" : "#1a1a20"
                                border.color: backend.playingPath === modelData.path ? theme.accent : "#282832"
                                border.width: 1

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 6
                                    anchors.rightMargin: 6
                                    spacing: 4

                                    CheckBox {
                                        checked: modelData.selected
                                        onToggled: backend.toggleClipSelected(index)
                                    }

                                    Button {
                                        flat: true
                                        implicitWidth: 34
                                        implicitHeight: 34
                                        text: (backend.playingPath === modelData.path && player.playbackState === MediaPlayer.PlayingState) ? "❚❚" : "▶"
                                        onClicked: win.togglePlayFile(modelData.path)
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Label {
                                            Layout.fillWidth: true
                                            text: modelData.name
                                            elide: Text.ElideMiddle
                                            font.pixelSize: 13
                                            color: "#f2f2f6"
                                        }

                                        RowLayout {
                                            spacing: 8
                                            Label {
                                                text: modelData.durationText
                                                font.pixelSize: 11
                                                color: "#9898a6"
                                            }
                                            Label {
                                                text: modelData.ext
                                                font.pixelSize: 10
                                                font.bold: true
                                                color: modelData.ext === "M4B" ? theme.accent : "#7e7e8c"
                                            }
                                            Label {
                                                visible: modelData.hasSrt
                                                text: "SRT"
                                                font.pixelSize: 10
                                                font.bold: true
                                                color: "#7dd3fc"
                                            }
                                        }
                                    }

                                    Button {
                                        flat: true
                                        implicitWidth: 28
                                        implicitHeight: 30
                                        text: "↑"
                                        enabled: index > 0
                                        onClicked: backend.moveClip(index, -1)
                                    }

                                    Button {
                                        flat: true
                                        implicitWidth: 28
                                        implicitHeight: 30
                                        text: "↓"
                                        enabled: index < backend.clips.length - 1
                                        onClicked: backend.moveClip(index, 1)
                                    }

                                    Button {
                                        flat: true
                                        implicitWidth: 28
                                        implicitHeight: 30
                                        text: "×"
                                        onClicked: win.pendingDeleteIndex = index
                                    }
                                }
                            }
                        }

                        // Built-in audio player bar
                        Rectangle {
                            Layout.fillWidth: true
                            visible: backend.playingPath.length > 0
                            color: "#1b1b22"
                            border.color: "#2c2c38"
                            border.width: 1
                            radius: theme.radius
                            implicitHeight: playerCol.implicitHeight + 16

                            ColumnLayout {
                                id: playerCol
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 4

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Button {
                                        flat: true
                                        implicitWidth: 36
                                        implicitHeight: 32
                                        text: player.playbackState === MediaPlayer.PlayingState ? "❚❚" : "▶"
                                        onClicked: win.togglePlayFile(backend.playingPath)
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: backend.playingPath.split("/").pop()
                                        elide: Text.ElideMiddle
                                        font.pixelSize: 12
                                        color: "#e6e6ee"
                                    }

                                    Label {
                                        text: backend.formatTimeMs(player.position) + " / " + backend.formatTimeMs(player.duration)
                                        font.pixelSize: 11
                                        color: "#9a9aa8"
                                    }
                                }

                                Slider {
                                    Layout.fillWidth: true
                                    from: 0
                                    to: Math.max(1, player.duration)
                                    value: player.position
                                    onMoved: player.position = Math.round(value)
                                }
                            }
                        }

                        // Merge into audiobook bar
                        Rectangle {
                            Layout.fillWidth: true
                            color: "#18181f"
                            border.color: "#2a2a35"
                            border.width: 1
                            radius: theme.radius
                            implicitHeight: mergeCol.implicitHeight + 16

                            ColumnLayout {
                                id: mergeCol
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    TextField {
                                        id: bookTitleInput
                                        Layout.fillWidth: true
                                        placeholderText: qsTr("Audiobook name")
                                        text: "audiobook"
                                        font.pixelSize: 13
                                        Material.roundedScale: theme.radius
                                    }

                                    ComboBox {
                                        id: formatCombo
                                        Layout.preferredWidth: 120
                                        model: [".m4b", ".mp3"]
                                    }
                                }

                                Button {
                                    Layout.fillWidth: true
                                    enabled: !backend.busy && backend.selectedClipCount >= 2
                                    text: {
                                        const _lang = translator.language
                                        return backend.selectedClipCount >= 2
                                            ? qsTr("Combine %n parts into audiobook", "", backend.selectedClipCount)
                                            : qsTr("Select at least 2 parts to combine")
                                    }
                                    onClicked: backend.mergeSelected(bookTitleInput.text, formatCombo.currentIndex === 0 ? "m4b" : "mp3")
                                }
                            }
                        }
                    }
                }
            }
        }

        // Delete confirmation overlay
        Rectangle {
            anchors.fill: parent
            visible: win.pendingDeleteIndex >= 0
            color: "#b0000000"

            MouseArea { anchors.fill: parent; onClicked: win.pendingDeleteIndex = -1 }

            Rectangle {
                anchors.centerIn: parent
                width: 380
                implicitHeight: delCol.implicitHeight + 32
                color: "#1a1a21"
                border.color: "#363644"
                border.width: 1
                radius: theme.radius

                ColumnLayout {
                    id: delCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 12

                    Label {
                        text: qsTr("Delete this audio part?")
                        font.pixelSize: 16
                        font.bold: true
                        color: "#f5f5f7"
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        font.pixelSize: 13
                        color: "#b0b0bc"
                        text: win.pendingDeleteIndex >= 0 && win.pendingDeleteIndex < backend.clips.length
                            ? backend.clips[win.pendingDeleteIndex].name
                            : ""
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        Button {
                            text: qsTr("Cancel")
                            flat: true
                            onClicked: win.pendingDeleteIndex = -1
                        }
                        Button {
                            text: qsTr("Delete")
                            highlighted: true
                            Material.background: "#c53030"
                            Material.foreground: "white"
                            onClicked: {
                                const idx = win.pendingDeleteIndex
                                win.pendingDeleteIndex = -1
                                backend.deleteClip(idx)
                            }
                        }
                    }
                }
            }
        }

        // Quit-while-busy confirmation overlay
        Rectangle {
            anchors.fill: parent
            visible: win.confirmQuitVisible
            color: "#b0000000"

            MouseArea { anchors.fill: parent; onClicked: win.confirmQuitVisible = false }

            Rectangle {
                anchors.centerIn: parent
                width: 380
                implicitHeight: quitCol.implicitHeight + 32
                color: "#1a1a21"
                border.color: "#363644"
                border.width: 1
                radius: theme.radius

                ColumnLayout {
                    id: quitCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 12

                    Label {
                        text: qsTr("Generation is still running")
                        font.pixelSize: 16
                        font.bold: true
                        color: "#f5f5f7"
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        font.pixelSize: 13
                        color: "#b0b0bc"
                        text: qsTr("Cancel active work and quit Lektor?")
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        Button {
                            text: qsTr("Keep Running")
                            flat: true
                            onClicked: win.confirmQuitVisible = false
                        }
                        Button {
                            text: qsTr("Quit")
                            highlighted: true
                            Material.background: "#c53030"
                            Material.foreground: "white"
                            onClicked: {
                                backend.cancelWork()
                                Qt.quit()
                            }
                        }
                    }
                }
            }
        }

        // Keyboard shortcuts help overlay (?)
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#b0000000"

            MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }

            Rectangle {
                anchors.centerIn: parent
                width: 440
                implicitHeight: helpCol.implicitHeight + 32
                color: "#1a1a21"
                border.color: theme.accent
                border.width: 1
                radius: theme.radius

                ColumnLayout {
                    id: helpCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 10

                    Label {
                        text: qsTr("Keyboard Shortcuts")
                        font.pixelSize: 17
                        font.bold: true
                        color: "#f5f5f7"
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 18
                        rowSpacing: 8

                        Label { text: "Ctrl+Enter"; font.bold: true; color: theme.accent }
                        Label { text: qsTr("Generate audio from text"); color: "#e4e4ec" }

                        Label { text: "Space"; font.bold: true; color: theme.accent }
                        Label { text: qsTr("Play / pause selected clip (outside text fields)"); color: "#e4e4ec" }

                        Label { text: "Ctrl+M"; font.bold: true; color: theme.accent }
                        Label { text: qsTr("Combine selected parts into audiobook"); color: "#e4e4ec" }

                        Label { text: "Ctrl+I"; font.bold: true; color: theme.accent }
                        Label { text: qsTr("Import .txt chapter file"); color: "#e4e4ec" }

                        Label { text: "Ctrl+O"; font.bold: true; color: theme.accent }
                        Label { text: qsTr("Open output folder"); color: "#e4e4ec" }

                        Label { text: "?"; font.bold: true; color: theme.accent }
                        Label { text: qsTr("Toggle this shortcuts overlay"); color: "#e4e4ec" }

                        Label { text: "Q / Ctrl+Q"; font.bold: true; color: theme.accent }
                        Label { text: qsTr("Quit Lektor"); color: "#e4e4ec" }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        Button {
                            text: qsTr("Close")
                            flat: true
                            onClicked: win.helpVisible = false
                        }
                    }
                }
            }
        }
    }
}
