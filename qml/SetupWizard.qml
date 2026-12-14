import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

FocusScope {
    id: root
    required property var layoutModel
    signal initialSetupFinished()
    signal reviewClosed()

    property string step: "welcome"
    property int selected: 0
    property int starterIndex: 0
    property int paletteIndex: 0
    property int presetIndex: 0
    property var preview: null
    property string problem: ""
    property bool changingStep: false
    readonly property bool comparingPresets: step === "presets"
    readonly property bool networkOpen: step === "network"
    readonly property bool reviewing: setupState.complete
    readonly property var presets: layoutModel.skins.filter(entry => entry.builtIn)
    readonly property var starters: layoutModel.skinLayoutChoices()
    readonly property var palettes: layoutModel.skinThemeChoices()
    property bool editingPresetTheme: false
    readonly property bool canQuickBuild: starters.length > 0 && palettes.length > 0
    readonly property var design: presets[presetIndex]
    readonly property var previewHome: preview
        ? (preview.homePageId ? preview.pageModel(preview.homePageId) || preview : preview) : null
    readonly property var choices: {
        switch (step) {
        case "presets": return presets.map(entry => entry.name).concat(
            canQuickBuild ? [qsTr("Quick build your own")] : [])
        case "layout": return starters.map(entry => entry.name)
        case "colors": return palettes.map(entry => entry.name)
        case "build": return [qsTr("Build"), qsTr("Back")]
        case "preview": return [qsTr("Use this skin"), qsTr("Change theme"), qsTr("Back")]
        case "recovery": return [qsTr("Retry"), qsTr("Start for this session")]
        default: return reviewing ? [qsTr("Done"), qsTr("Check network")] : [qsTr("Continue")]
        }
    }

    // Move both keyboard and remote focus with the choice the user can see.
    function focusChoice(index) {
        const previous = selected
        selected = Math.max(0, Math.min(choices.length - 1, index))
        const button = buttons.itemAt(selected)
        if (button) {
            button.forceActiveFocus()
            scroller.contentY = Math.max(0, Math.min(button.y,
                Math.max(0, list.height - scroller.height)))
        }
        if (step === "layout" && selected !== previous)
            previewLayout(selected)
        else if (comparingPresets)
            previewPreset(selected < presets.length ? selected : presetIndex)
    }

    // Clear draft rendering before retiring its scratch model.
    function releasePreview() {
        if (preview) {
            preview = null
            layoutModel.closeSkinPreview()
        }
    }

    // Keep each step's controls and focus local to that step.
    function showStep(next, index) {
        changingStep = true
        releasePreview()
        problem = ""
        step = next
        if (networkOpen)
            network.focusChoice(index > 0)
        else
            focusChoice(index)
        if (next === "layout")
            previewLayout(selected)
        else if (next === "colors" || next === "build")
            previewTheme(next === "colors" ? selected : paletteIndex)
        changingStep = false
    }

    // Restore Quick Build after the chooser has finished rebuilding its delegates.
    function returnFromQuickBuild() {
        showStep("presets", presets.length)
        Qt.callLater(function() {
            if (comparingPresets)
                focusChoice(presets.length)
        })
    }

    // Compare layouts in the same neutral theme to make their placement easier to see.
    function previewLayout(index) {
        releasePreview()
        problem = ""
        if (starters[index] && palettes[0])
            preview = layoutModel.previewSkinPair(starters[index].id, starters[index].themeId || palettes[0].id)
        if (!preview)
            problem = layoutModel.errorString
    }

    // Compare the focused theme on Home without publishing changes.
    function previewTheme(index) {
        paletteIndex = index
        problem = ""
        releasePreview()
        if (starters[starterIndex] && palettes[index])
            preview = layoutModel.previewSkinPair(starters[starterIndex].id, palettes[index].id)
        if (!preview)
            problem = layoutModel.errorString
    }

    // Keep the preview on the chooser while the user compares complete skins.
    function previewPreset(index) {
        if (!presets[index] || (preview && presetIndex === index))
            return
        releasePreview()
        problem = ""
        presetIndex = index
        preview = layoutModel.previewSkinPair(presets[index].id, presets[index].id)
        if (!preview)
            problem = layoutModel.errorString
    }

    // Confirm the already-previewed skin without reopening or applying it.
    function showPresetConfirmation(index) {
        previewPreset(index)
        if (!preview) {
            return
        }
        step = "preview"
        focusChoice(0)
    }

    // Finish after applying a skin. A receipt failure retries only the receipt.
    function finish(forSession) {
        if (reviewing) {
            setupState.finish()
            reviewClosed()
        } else if (forSession) {
            setupState.continueForSession()
            if (setupState.complete)
                initialSetupFinished()
        } else if (setupState.finish()) {
            initialSetupFinished()
        } else {
            showStep("recovery", 0)
        }
    }

    // Return to the exact choice that opened the next screen.
    function goBack() {
        switch (step) {
        case "welcome": if (reviewing) finish(false); break
        case "network": showStep("welcome", reviewing ? 1 : 0); break
        case "presets": showStep("network", 0); break
        case "layout": returnFromQuickBuild(); break
        case "colors":
            if (editingPresetTheme) {
                editingPresetTheme = false
                showStep("presets", presetIndex)
                showPresetConfirmation(presetIndex)
                focusChoice(1)
            } else showStep("layout", starterIndex)
            break
        case "build": showStep("colors", paletteIndex); break
        case "preview": showStep("presets", presetIndex); break
        }
    }

    // Advance the selected route, committing design data only on explicit approval.
    function choose(index) {
        switch (step) {
        case "welcome":
            if (reviewing && index === 0) finish(false)
            else showStep("network", 0)
            break
        case "presets":
            if (index < presets.length)
                showPresetConfirmation(index)
            else if (canQuickBuild) {
                editingPresetTheme = false
                showStep("layout", starterIndex)
            }
            break
        case "layout": starterIndex = index; showStep("colors", paletteIndex); break
        case "colors":
            paletteIndex = index
            showStep("build", 0)
            break
        case "build":
            if (index === 1) {
                goBack()
            } else if (preview && layoutModel.applySkinPair(starters[starterIndex].id, palettes[paletteIndex].id)) {
                releasePreview()
                finish(false)
            } else {
                problem = layoutModel.errorString
            }
            break
        case "preview":
            if (index === 2) goBack()
            else if (index === 1) {
                editingPresetTheme = true
                starterIndex = Math.max(0, starters.findIndex(entry => entry.id === design.id))
                showStep("colors", Math.max(0, palettes.findIndex(entry => entry.id === design.id)))
            }
            else if (preview) {
                if (layoutModel.applySkinPair(design.id, design.id)) {
                    releasePreview()
                    finish(false)
                } else {
                    problem = layoutModel.errorString
                }
            }
            break
        case "recovery": finish(index === 1); break
        }
    }

    // Give remote and keyboard commands the same behaviour as activating a button.
    function handleCommand(command) {
        if (networkOpen) {
            network.handleCommand(command)
        } else if (command === inputManager.navigateUp || command === inputManager.navigateLeft) {
            focusChoice(selected - 1)
        } else if (command === inputManager.navigateDown || command === inputManager.navigateRight) {
            focusChoice(selected + 1)
        } else if (command === inputManager.confirm) {
            const button = buttons.itemAt(selected)
            if (button && button.enabled)
                choose(selected)
        } else if (command === inputManager.back || command === inputManager.home) {
            goBack()
        }
    }

    onVisibleChanged: {
        if (visible) {
            presetIndex = Math.max(0, presets.findIndex(entry => entry.id === layoutModel.activeSkinId))
            starterIndex = 0
            paletteIndex = 0
            editingPresetTheme = false
            showStep("welcome", 0)
        } else {
            releasePreview()
        }
    }
    Component.onCompleted: if (visible) focusChoice(0)

    SurfacePalette { id: shell; appearance: root.layoutModel.homeAppearance }
    Rectangle { anchors.fill: parent; color: shell.surface }

    GridLayout {
        id: stepLayout
        readonly property bool sideBySide: root.comparingPresets && root.width >= 960
        columns: sideBySide ? 2 : 1
        anchors.centerIn: parent
        width: Math.min(sideBySide ? 1440 : previewFrame.visible ? 840 : 620,
                        Math.max(0, parent.width - 64))
        height: Math.min(implicitHeight, Math.max(0, parent.height - 48))
        visible: !root.networkOpen
        rowSpacing: 12
        columnSpacing: 24

        Text {
            Layout.row: 0
            Layout.column: 0
            Layout.columnSpan: stepLayout.columns
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: shell.text
            font.family: shell.fontFamily
            font.pixelSize: 32 * shell.textScale
            text: ({
                presets: qsTr("Choose a skin"),
                layout: qsTr("Choose a layout"),
                colors: qsTr("Choose a theme"),
                build: qsTr("Preview your skin"),
                preview: qsTr("Preview your Home"),
                recovery: qsTr("Setup couldn't be saved")
            })[root.step] || (root.reviewing ? qsTr("Setup guide") : qsTr("Welcome to Isolde"))
            Accessible.role: Accessible.Heading
        }
        Text {
            id: guidance
            Layout.row: 1
            Layout.column: 0
            Layout.columnSpan: stepLayout.columns
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: shell.text
            font.family: shell.fontFamily
            font.pixelSize: 18 * shell.textScale
            textFormat: Text.PlainText
            text: ({
                presets: root.selected === root.presets.length && root.canQuickBuild
                    ? qsTr("Make a skin by choosing a layout and colors.")
                    : qsTr("Browse skins to preview Home."),
                layout: root.starters[root.selected]?.description || qsTr("Choose how Home is arranged."),
                colors: qsTr("Preview a theme, then continue."),
                build: qsTr("%1 · %2").arg(root.starters[root.starterIndex]?.name || "")
                    .arg(root.palettes[root.paletteIndex]?.name || ""),
                preview: root.design?.name || "",
                recovery: qsTr("Try saving again or start Isolde for this session.")
            })[root.step] || (root.reviewing ? qsTr("Check your connection or return to Settings.")
                                            : qsTr("Set up your connection and choose how Home looks."))
        }
        Item {
            id: previewFrame
            objectName: "setupSkinPreview"
            Layout.row: 2
            Layout.column: stepLayout.sideBySide ? 1 : 0
            Layout.fillWidth: true
            Layout.preferredWidth: stepLayout.sideBySide ? 800 : 0
            Layout.preferredHeight: stepLayout.sideBySide
                ? Math.min(root.height * 0.68, width * 9 / 16)
                : Math.min(360, root.height * 0.42)
            visible: root.comparingPresets || ((root.step === "preview" || root.step === "layout" || root.step === "colors"
                || root.step === "build") && !!root.previewHome)
            clip: true

            Item {
                anchors.centerIn: parent
                readonly property var viewport: root.layoutModel.studioOptions.referenceViewport || ({})
                width: viewport.width || 1280
                height: viewport.height || 720
                scale: Math.min(previewFrame.width / width, previewFrame.height / height)
                enabled: false

                Loader {
                    anchors.fill: parent
                    active: previewFrame.visible && !!root.previewHome
                    sourceComponent: Screensaver {
                        pageModel: root.previewHome
                        artworkResolver: root.preview
                        reducedMotion: true
                        samplePreview: root.step !== "preview" && !root.comparingPresets
                    }
                }
            }
        }
        Text {
            Layout.row: 3
            Layout.column: 0
            Layout.columnSpan: stepLayout.columns
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.problem
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: shell.text
            font.pixelSize: 18 * shell.textScale
            Accessible.role: Accessible.AlertMessage
        }
        Flickable {
            id: scroller
            Layout.row: stepLayout.sideBySide ? 2 : 4
            Layout.column: 0
            Layout.fillWidth: true
            Layout.preferredWidth: stepLayout.sideBySide ? 272 : 0
            Layout.alignment: Qt.AlignTop
            Layout.minimumHeight: Math.min(list.height, 54)
            Layout.preferredHeight: list.height
            contentWidth: width
            contentHeight: list.height
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            ScrollBar.vertical: ScrollBar {}

            Column {
                id: list
                width: scroller.width
                spacing: 8
                Repeater {
                    id: buttons
                    model: root.choices
                    delegate: Button {
                        id: fontForChoice
                        required property int index
                        required property string modelData
                        objectName: index === 0 ? "setupStart" : "setupChoice" + index
                        width: list.width
                        implicitHeight: Math.max(48, 42 * shell.textScale)
                        enabled: !((root.step === "preview" || root.step === "build") && index === 0 && !root.preview)
                        highlighted: activeFocus
                        font.family: shell.fontFamily
                        font.pixelSize: 19 * shell.textScale
                        text: modelData
                        contentItem: RowLayout {
                            Text {
                                Layout.fillWidth: true
                                text: modelData
                                font: fontForChoice.font
                                color: fontForChoice.activeFocus ? shell.selectedText : shell.text
                                opacity: fontForChoice.enabled ? 1 : 0.55
                                elide: Text.ElideRight
                            }
                            Repeater {
                                model: root.step === "colors" ? ["background", "cards", "accent", "text"] : []
                                delegate: Rectangle {
                                    required property string modelData
                                    Layout.preferredWidth: 18
                                    Layout.preferredHeight: 18
                                    radius: width / 2
                                    border.color: shell.outline
                                    color: (root.palettes[fontForChoice.index]?.colors || {})[modelData] || shell.surface
                                }
                            }
                        }
                        background: Rectangle {
                            radius: shell.radius
                            color: parent.activeFocus ? shell.selected : shell.elevated
                            border.width: parent.activeFocus ? 3 : 1
                            border.color: parent.activeFocus ? shell.selectedFocus : shell.outline
                        }
                        Accessible.description: guidance.text
                        onActiveFocusChanged: {
                            if (activeFocus && !root.changingStep
                                    && (!root.comparingPresets || focusReason === Qt.TabFocusReason
                                        || focusReason === Qt.BacktabFocusReason)) {
                                const changed = root.selected !== index
                                root.selected = index
                                if (root.step === "colors" && index !== root.paletteIndex)
                                    root.previewTheme(index)
                                else if (root.step === "layout" && changed)
                                    root.previewLayout(index)
                                else if (root.comparingPresets)
                                    root.previewPreset(index)
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: root.comparingPresets
                            hoverEnabled: enabled
                            acceptedButtons: Qt.NoButton
                            // A stationary pointer must not take focus back from the remote.
                            onPositionChanged: {
                                if (containsMouse && !root.changingStep && root.selected !== fontForChoice.index)
                                    root.focusChoice(fontForChoice.index)
                            }
                        }
                        onClicked: root.choose(index)
                    }
                }
            }
        }
    }

    SetupNetworkPage {
        id: network
        objectName: "setupNetworkPage"
        anchors { fill: parent; margins: 32 }
        visible: root.networkOpen
        onContinueRequested: root.reviewing ? root.finish(false) : root.showStep("presets", root.presetIndex)
        onBackRequested: root.goBack()
    }
}
