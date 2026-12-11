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
    property bool quick: false
    property var preview: null
    property string problem: ""
    readonly property bool networkOpen: step === "network"
    readonly property bool reviewing: setupState.complete
    readonly property var presets: layoutModel.skins.filter(entry => entry.builtIn)
    readonly property var starters: layoutModel.pageStarterChoices()
    readonly property var palettes: layoutModel.studioOptions.simpleStudio?.schemes || []
    readonly property var design: quick ? starters[starterIndex] : presets[presetIndex]
    readonly property var colors: palettes[paletteIndex]?.colors || ({})
    readonly property var previewHome: preview
        ? (preview.homePageId ? preview.pageModel(preview.homePageId) || preview : preview) : null
    readonly property var choices: {
        switch (step) {
        case "options": return [qsTr("Choose a ready-made skin"), qsTr("Quick build a skin")]
        case "presets": return presets.map(entry => entry.name)
        case "layout": return starters.map(entry => entry.name)
        case "colors": return palettes.map(entry => entry.name)
        case "preview": return [qsTr("Use this skin"), qsTr("Back")]
        case "recovery": return [qsTr("Retry"), qsTr("Start for this session")]
        default: return reviewing ? [qsTr("Done"), qsTr("Check network")] : [qsTr("Continue")]
        }
    }

    // Move both keyboard and remote focus with the choice the user can see.
    function focusChoice(index) {
        selected = Math.max(0, Math.min(choices.length - 1, index))
        const button = buttons.itemAt(selected)
        if (button) {
            button.forceActiveFocus()
            scroller.contentY = Math.max(0, Math.min(button.y,
                Math.max(0, list.height - scroller.height)))
        }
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
        releasePreview()
        problem = ""
        step = next
        if (networkOpen)
            network.focusChoice(index > 0)
        else
            focusChoice(index)
    }

    // Show the real Home renderer against a draft that cannot change the profile.
    function showPreview() {
        showStep("preview", 0)
        preview = quick ? layoutModel.openQuickSetupPreview(design.id, colors)
                        : layoutModel.openSkinPreview(design.id)
        if (!preview) {
            problem = layoutModel.errorString
            focusChoice(1)
        }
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
        case "options": showStep("network", 0); break
        case "presets": showStep("options", 0); break
        case "layout": showStep("options", 1); break
        case "colors": showStep("layout", starterIndex); break
        case "preview": showStep(quick ? "colors" : "presets", quick ? paletteIndex : presetIndex); break
        }
    }

    // Advance the selected route, committing design data only on explicit approval.
    function choose(index) {
        switch (step) {
        case "welcome":
            if (reviewing && index === 0) finish(false)
            else showStep("network", 0)
            break
        case "options":
            showStep(index === 0 ? "presets" : "layout", index === 0 ? presetIndex : starterIndex)
            break
        case "presets": quick = false; presetIndex = index; showPreview(); break
        case "layout": starterIndex = index; showStep("colors", paletteIndex); break
        case "colors": quick = true; paletteIndex = index; showPreview(); break
        case "preview":
            if (index === 1) goBack()
            else if (preview) {
                const applied = quick ? layoutModel.applyQuickSetup(design.id, colors)
                                      : layoutModel.activateSkin(design.id)
                if (applied) {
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
            showStep("welcome", 0)
        } else {
            releasePreview()
        }
    }
    Component.onCompleted: if (visible) focusChoice(0)

    SurfacePalette { id: shell; appearance: root.layoutModel.homeAppearance }
    Rectangle { anchors.fill: parent; color: shell.surface }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(root.step === "preview" ? 840 : 620, Math.max(0, parent.width - 64))
        height: Math.min(implicitHeight, Math.max(0, parent.height - 48))
        visible: !root.networkOpen
        spacing: 12

        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: shell.text
            font.family: shell.fontFamily
            font.pixelSize: 32 * shell.textScale
            text: ({
                options: qsTr("Choose a skin"),
                presets: qsTr("Choose a ready-made skin"),
                layout: qsTr("Choose a layout"),
                colors: qsTr("Choose colours"),
                preview: qsTr("Preview your Home"),
                recovery: qsTr("Setup couldn't be saved")
            })[root.step] || (root.reviewing ? qsTr("Setup guide") : qsTr("Welcome to Isolde"))
            Accessible.role: Accessible.Heading
        }
        Text {
            id: guidance
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: shell.text
            font.family: shell.fontFamily
            font.pixelSize: 18 * shell.textScale
            textFormat: Text.PlainText
            text: ({
                options: qsTr("Pick a design or choose your own layout and colours."),
                presets: qsTr("Select a design to see how Home will look."),
                layout: qsTr("Choose how Home is arranged."),
                colors: qsTr("Choose a colour palette to preview with your layout."),
                preview: root.quick
                    ? qsTr("%1 · %2").arg(root.design?.name || "").arg(root.palettes[root.paletteIndex]?.name || "")
                    : root.design?.name || "",
                recovery: qsTr("Try saving again or start Isolde for this session.")
            })[root.step] || (root.reviewing ? qsTr("Check your connection or return to Settings.")
                                            : qsTr("Set up your connection and choose how Home looks."))
        }
        Item {
            id: previewFrame
            objectName: "setupSkinPreview"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(360, root.height * 0.42)
            visible: root.step === "preview" && !!root.previewHome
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
                    active: previewFrame.visible
                    sourceComponent: Screensaver {
                        pageModel: root.previewHome
                        artworkResolver: root.preview
                        reducedMotion: true
                    }
                }
            }
        }
        Text {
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
            Layout.fillWidth: true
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
                        required property int index
                        required property string modelData
                        objectName: index === 0 ? "setupStart" : "setupChoice" + index
                        width: list.width
                        implicitHeight: Math.max(48, 42 * shell.textScale)
                        enabled: !(root.step === "preview" && index === 0 && !root.preview)
                            && !(root.step === "options" && (index === 0 ? !root.presets.length
                                                                        : !root.starters.length || !root.palettes.length))
                        highlighted: activeFocus
                        font.family: shell.fontFamily
                        font.pixelSize: 19 * shell.textScale
                        text: modelData
                        contentItem: Text {
                            text: parent.text
                            font: parent.font
                            color: parent.activeFocus ? shell.selectedText : shell.text
                            opacity: parent.enabled ? 1 : 0.55
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        background: Rectangle {
                            radius: shell.radius
                            color: parent.activeFocus ? shell.selected : shell.elevated
                            border.width: parent.activeFocus ? 3 : 1
                            border.color: parent.activeFocus ? shell.selectedFocus : shell.outline
                        }
                        Accessible.description: guidance.text
                        onActiveFocusChanged: if (activeFocus) root.selected = index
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
        onContinueRequested: root.reviewing ? root.finish(false) : root.showStep("options", 0)
        onBackRequested: root.goBack()
    }
}
