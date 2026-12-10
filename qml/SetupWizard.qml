import QtQuick
import QtQuick.Controls

FocusScope {
    id: root

    signal initialSetupFinished()
    signal reviewClosed()

    property bool networkOpen: false
    property bool saveFailed: false
    readonly property bool reviewing: setupState.complete

    // Keep remote selection and actual keyboard focus on the same control.
    function focusChoice(alternate) {
        if (alternate)
            secondary.forceActiveFocus()
        else
            primary.forceActiveFocus()
    }

    // A repeat visit closes in place. First run opens Home only after completion or session recovery.
    function finish(forSession) {
        const wasReviewing = reviewing
        if (forSession) {
            setupState.continueForSession()
            if (setupState.complete)
                initialSetupFinished()
        } else if (setupState.finish()) {
            if (wasReviewing)
                reviewClosed()
            else
                initialSetupFinished()
        } else {
            networkOpen = false
            saveFailed = true
            focusChoice(false)
        }
    }

    // Reveal network choices only on request and keep failed-save recovery on one screen.
    function chooseAlternate() {
        if (saveFailed) {
            finish(true)
        } else {
            networkOpen = true
            network.focusChoice(false)
        }
    }

    // Follow the visible controls with either the D-pad or keyboard navigation.
    function handleCommand(command) {
        if (networkOpen) {
            network.handleCommand(command)
        } else if (command === inputManager.navigateUp || command === inputManager.navigateLeft) {
            focusChoice(false)
        } else if (command === inputManager.navigateDown || command === inputManager.navigateRight) {
            focusChoice(true)
        } else if (command === inputManager.confirm) {
            if (secondary.activeFocus)
                chooseAlternate()
            else
                finish(false)
        } else if ((command === inputManager.back || command === inputManager.home) && reviewing) {
            finish(false)
        }
    }

    onVisibleChanged: {
        if (visible) {
            networkOpen = false
            saveFailed = false
            focusChoice(false)
        }
    }
    Component.onCompleted: if (visible) focusChoice(false)

    SurfacePalette { id: shell }
    Rectangle { anchors.fill: parent; color: shell.surface }

    Column {
        id: welcome
        visible: !root.networkOpen
        anchors.centerIn: parent
        width: Math.min(620, Math.max(0, parent.width - 64))
        spacing: 14

        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            color: shell.text
            font.family: shell.fontFamily
            font.pixelSize: 34 * shell.textScale
            text: root.saveFailed ? qsTr("Setup couldn't be saved")
                  : root.reviewing ? qsTr("Setup guide") : qsTr("Welcome to Isolde")
            Accessible.role: Accessible.Heading
        }
        Text {
            id: guidance
            width: parent.width
            wrapMode: Text.WordWrap
            color: shell.text
            font.family: shell.fontFamily
            font.pixelSize: 19 * shell.textScale
            text: root.saveFailed ? qsTr("Try saving again or start Isolde for this session.")
                  : root.reviewing ? qsTr("Check your connection or return to Settings.")
                  : qsTr("Start with your current settings. You can make changes later in Settings.")
        }
        Button {
            id: primary
            objectName: "setupStart"
            width: parent.width
            implicitHeight: 52
            focus: true
            highlighted: activeFocus
            font.pixelSize: 20 * shell.textScale
            text: root.saveFailed ? qsTr("Retry") : root.reviewing ? qsTr("Done") : qsTr("Start Isolde")
            Accessible.description: guidance.text
            onClicked: root.finish(false)
        }
        Button {
            id: secondary
            objectName: "setupNetworkOption"
            width: parent.width
            implicitHeight: 52
            highlighted: activeFocus
            font.pixelSize: 20 * shell.textScale
            text: root.saveFailed ? qsTr("Start for this session") : qsTr("Check network")
            onClicked: root.chooseAlternate()
        }
    }

    SetupNetworkPage {
        id: network
        objectName: "setupOptionalNetwork"
        anchors { fill: parent; margins: 32 }
        visible: root.networkOpen
        onContinueRequested: root.finish(false)
        onBackRequested: {
            root.networkOpen = false
            root.focusChoice(true)
        }
    }
}
