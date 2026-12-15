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
    property var overrides:({})
    property int editingRole:-1
    property bool trying:false
    property int trialPage:0
    property bool hideSamples:false
    readonly property var roles:["background","cards","text","accent"]
    readonly property var roleLabels:[qsTr("Background"),qsTr("Cards"),qsTr("Text"),qsTr("Accent")]
    readonly property var swatches:Object.assign({},palettes[paletteIndex]?.colors || {},overrides)
    readonly property var customPalette:Object.keys(overrides).length?Object.assign({},swatches,{highlight:swatches.accent}):({})
    property var preview: null
    property string problem: ""
    property bool changingStep: false
    readonly property bool browsingPair: step === "colors" || step === "layout"
    readonly property bool designing: step === "build" || browsingPair
    readonly property bool networkOpen: step === "network"
    readonly property bool reviewing: setupState.complete
    readonly property var starters: layoutModel.skinLayoutChoices()
    readonly property var palettes: layoutModel.skinThemeChoices()
    readonly property var sampleMedia: visible ? layoutModel.setupPreviewMedia() : []
    readonly property var previewHome: preview
        ? (preview.homePageId ? preview.pageModel(preview.homePageId) || preview : preview) : null
    readonly property var choices: {
        switch (step) {
        case "layout": return starters.map(entry => entry.name)
        case "colors": return palettes.map(entry => entry.name)
        case "build": return [
            qsTr("Layout · %1").arg(starters[starterIndex]?.name || ""),
            qsTr("Theme · %1").arg(palettes[paletteIndex]?.name || ""),
            qsTr("Use this skin"),qsTr("Try with remote")
        ].concat(roleLabels)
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
        if (!changingStep && browsingPair && selected !== previous)
            refreshPreview()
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
        changingStep = false
        if (designing)
            refreshPreview()
    }

    // Render the focused choice with the retained choice from the other step.
    function refreshPreview() {
        releasePreview()
        problem = ""
        const layout = starters[step === "layout" ? selected : starterIndex]
        const theme = palettes[step === "colors" ? selected : paletteIndex]
        if (layout && theme)
            preview = step!=="colors" && Object.keys(overrides).length
                ? layoutModel.previewSetupColors(layout.id,theme.id,customPalette)
                : layoutModel.previewSetupSkinPair(layout.id, theme.id)
        if (!preview)
            problem = layoutModel.errorString || qsTr("The preview couldn’t be loaded.")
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
        case "colors": showStep("build", 1); break
        case "layout": showStep("build", 0); break
        case "build": showStep("network", 0); break
        }
    }

    // Advance the selected route, committing design data only on explicit approval.
    function choose(index) {
        switch (step) {
        case "welcome":
            if (reviewing && index === 0) finish(false)
            else showStep("network", 0)
            break
        case "colors":
            overrides=({})
            paletteIndex = index
            showStep("build", 1)
            break
        case "layout":
            starterIndex = index
            showStep("build", 0)
            break
        case "build":
            if (index === 0) {
                showStep("layout", starterIndex)
            } else if (index === 1) {
                showStep("colors", paletteIndex)
            } else if(index>=4){
                editingRole=index-4
                picker.begin(swatches[roles[editingRole]])
            } else if(index===3){
                if(preview){trialPage=0;hideSamples=false;trying=true}
            } else if (preview && layoutModel.applyStudioPair(starters[starterIndex].id,palettes[paletteIndex].id,customPalette)) {
                releasePreview()
                finish(false)
            } else {
                problem = layoutModel.errorString
            }
            break
        case "recovery": finish(index === 1); break
        }
    }

    // Give remote and keyboard commands the same behaviour as activating a button.
    function handleCommand(command) {
        if(editingRole>=0){picker.handleCommand(command);return}
        if(trying){
            if(trial.handleTrial(command))return
            if(command===inputManager.back || command===inputManager.home){trying=false;focusChoice(3)}
            else if(command===inputManager.search)hideSamples=!hideSamples
            else if(command===inputManager.menu)trialPage=(trialPage+1)%Math.max(1,preview.studioPages.length)
            else trial.navigatePreview(command)
            return
        }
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
        trying=false;editingRole=-1;overrides=({})
        if (visible) {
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

    GridLayout {
        id: stepLayout
        readonly property bool sideBySide: root.designing && root.width >= 960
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
            font.pixelSize: (root.browsingPair ? 36 : 32) * shell.textScale
            font.weight: Font.DemiBold
            text: ({
                layout: qsTr("Choose a layout"),
                colors: qsTr("Choose a theme"),
                build: qsTr("Make Isolde yours"),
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
            color: shell.muted
            font.family: shell.fontFamily
            font.pixelSize: 17 * shell.textScale
            textFormat: Text.PlainText
            text: ({
                layout: root.starters[root.selected]?.description || qsTr("Choose how Home is arranged."),
                colors: qsTr("Compare backgrounds, cards, and the focus outline."),
                build: qsTr("Start with either choice. The preview shows how they work together."),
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
            visible: root.designing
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
                    sourceComponent: layoutPreview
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
        Text {
            Layout.row: stepLayout.sideBySide ? 4 : 5
            Layout.column: stepLayout.sideBySide ? 1 : 0
            Layout.fillWidth: true
            visible: previewFrame.visible
            text: qsTr("%1 layout · %2 theme").arg(root.starters[root.step === "layout" ? root.selected : root.starterIndex]?.name || "")
                .arg(root.palettes[root.step === "colors" ? root.selected : root.paletteIndex]?.name || "")
            font.family: shell.fontFamily
            font.pixelSize: 13 * shell.textScale
            color: shell.muted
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
                spacing: root.browsingPair ? 5 : 8
                Repeater {
                    id: buttons
                    model: root.choices
                    delegate: Button {
                        id: fontForChoice
                        required property int index
                        required property string modelData
                        objectName: index === 0 ? "setupStart" : "setupChoice" + index
                        width: list.width
                        implicitHeight: root.browsingPair ? Math.max(44, 40 * shell.textScale)
                                                         : Math.max(48, 42 * shell.textScale)
                        leftPadding: root.browsingPair ? 15 : 10
                        rightPadding: leftPadding
                        enabled: !(root.step === "build" && (index===2 || index===3) && !root.preview)
                        highlighted: activeFocus
                        font.family: shell.fontFamily
                        font.pixelSize: 19 * shell.textScale
                        text: modelData
                        contentItem: RowLayout {
                            Rectangle {
                                visible:root.step==="build" && fontForChoice.index>=4
                                Layout.preferredWidth:24;Layout.preferredHeight:24;radius:12
                                color:root.swatches[root.roles[fontForChoice.index-4]] || shell.surface
                                border.width:1;border.color:shell.outline
                            }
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
                                    Layout.preferredWidth: 15 * shell.textScale
                                    Layout.preferredHeight: 15 * shell.textScale
                                    radius: 4
                                    border.color: shell.outline
                                    color: (root.palettes[fontForChoice.index]?.colors || {})[modelData] || shell.surface
                                }
                            }
                        }
                        background: Rectangle {
                            radius: root.browsingPair ? Math.min(10, shell.radius) : shell.radius
                            color: parent.activeFocus ? shell.selected
                                : root.browsingPair ? shell.surface : shell.elevated
                            border.width: parent.activeFocus ? 2 : root.browsingPair ? 0 : 1
                            border.color: parent.activeFocus ? shell.selectedFocus : shell.outline
                        }
                        Accessible.description: guidance.text
                        onActiveFocusChanged: {
                            if (activeFocus && !root.changingStep
                                    && (!root.browsingPair || focusReason === Qt.TabFocusReason
                                        || focusReason === Qt.BacktabFocusReason)) {
                                const changed = root.selected !== index
                                root.selected = index
                                if (root.browsingPair && changed)
                                    root.refreshPreview()
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: root.browsingPair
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

    Component {
        id: layoutPreview
        Screensaver {
            pageModel: root.previewHome
            artworkResolver: root.preview
            reducedMotion: true
            samplePreview: true
            setupPreview: true
            setupSamples: root.sampleMedia
        }
    }

    Rectangle {
        anchors.fill:parent;visible:root.trying;z:5;color:shell.surface
        MouseArea {anchors.fill:parent;onClicked:{root.trying=false;root.focusChoice(3)}}
        Screensaver {
            id:trial
            anchors.fill:parent;anchors.bottomMargin:56*shell.textScale
            readonly property string pageId:root.trying?root.preview?.studioPages[root.trialPage]?.id || "":""
            pageModel:!root.trying?null:pageId?root.preview?.pageModel(pageId):root.preview
            samplePreview:true;setupPreview:true;setupSamples:root.sampleMedia;hideSamples:root.hideSamples
            artworkResolver:root.preview;reducedMotion:true
        }
        Text {
            anchors.bottom:parent.bottom;anchors.horizontalCenter:parent.horizontalCenter
            width:parent.width-48;height:56*shell.textScale;wrapMode:Text.Wrap
            horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
            font.pixelSize:18*shell.textScale;color:shell.text
            text:qsTr("D-pad moves focus · Menu changes page · OK previews · Search toggles samples · Back returns")
        }
    }
    StudioColorPicker {
        id:picker;anchors.fill:parent;z:6;visible:root.editingRole>=0;allowExact:false
        appearance:root.layoutModel.homeAppearance;settings:root.layoutModel.studioOptions.colorPicker || ({})
        roleName:root.roleLabels[root.editingRole] || ""
        themeColors:root.roles.map((role,index)=>({name:root.roleLabels[index],value:root.swatches[role]}))
        onCanceled:{root.editingRole=-1;root.focusChoice(root.selected)}
        onAccepted:(color,reset)=>{
            const next=Object.assign({},root.overrides),role=root.roles[root.editingRole]
            if(reset)delete next[role];else next[role]=color
            root.overrides=next;root.editingRole=-1;root.refreshPreview();root.focusChoice(root.selected)
        }
    }
    SetupNetworkPage {
        id: network
        objectName: "setupNetworkPage"
        anchors { fill: parent; margins: 32 }
        visible: root.networkOpen
        appearance: root.layoutModel.homeAppearance
        onContinueRequested: root.reviewing ? root.finish(false) : root.showStep("build", 0)
        onBackRequested: root.goBack()
    }
}
