import QtQuick
import QtQuick.Controls

FocusScope {
    id: root

    signal continueRequested()
    signal backRequested()

    property bool choosing: false
    property bool changeSelected: false
    property var appearance: ({})
    readonly property string connectionName: currentConnection()
    readonly property string connectionStatus: {
        if (!connectionName)
            return qsTr("You can finish setup now and connect later in Settings.")
        switch (networkSettings.connectivity) {
        case "full": return qsTr("Internet available")
        case "portal": return qsTr("This network may need a sign-in to use the internet.")
        case "limited":
        case "none": return qsTr("Connected to the network. Internet access is unavailable.")
        default: return qsTr("Connected to the network. Internet access is unconfirmed.")
        }
    }

    // Use NetworkManager's existing connection without scanning or reconnecting on this page.
    function currentConnection() {
        const connected = networkSettings.devices.filter(device =>
            /^connected(?:\s|$)/i.test(device.state))
        if (connected.some(device => device.type === "ethernet"))
            return qsTr("Wired connection")
        const wifi = connected.find(device => device.type === "wifi")
        if (!wifi)
            return ""
        const active = networkSettings.wifiNetworks.find(network => network.active)
        return active ? active.ssid : wifi.connection || qsTr("Wi-Fi")
    }

    // Put keyboard and accessibility focus on the same choice highlighted for the remote.
    function focusChoice(change) {
        changeSelected = change
        if (change)
            changeButton.forceActiveFocus()
        else
            continueButton.forceActiveFocus()
    }

    // Keep troubleshooting inside the chooser and return to the invoking choice on Back.
    function handleCommand(command) {
        if (choosing) {
            if (command === inputManager.back && !picker.dialogOpen) {
                choosing = false
                focusChoice(true)
            } else {
                picker.handleCommand(command)
            }
        } else if (command === inputManager.navigateLeft || command === inputManager.navigateUp) {
            focusChoice(false)
        } else if (command === inputManager.navigateRight || command === inputManager.navigateDown) {
            focusChoice(true)
        } else if (command === inputManager.confirm) {
            if (changeSelected)
                openChooser()
            else
                continueRequested()
        } else if (command === inputManager.back) {
            backRequested()
        }
    }

    // Open the picker's list only after the user explicitly asks to change networks.
    function openChooser() {
        choosing = true
        picker.selectedIndex = picker.firstNetworkIndex < picker.totalRows ? picker.firstNetworkIndex : 0
        picker.forceActiveFocus()
    }

    onVisibleChanged: {
        if (visible) {
            choosing = false
            focusChoice(false)
        }
    }

    SurfacePalette { id: shell; appearance: root.appearance }

    component SetupChoice: Button {
        id: choice
        leftPadding: 18 * shell.gapScale
        rightPadding: leftPadding
        implicitHeight: Math.max(48, 54 * shell.gapScale)
        font.family: shell.fontFamily
        font.pixelSize: 20 * shell.textScale
        contentItem: Text {
            text: choice.text
            font: choice.font
            color: choice.activeFocus ? shell.selectedText : shell.text
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: shell.radius
            color: choice.activeFocus ? shell.selected : shell.surface
            border.width: choice.activeFocus ? 3 : 1
            border.color: choice.activeFocus ? shell.selectedFocus : shell.outline
        }
    }

    Column {
        visible: !root.choosing
        anchors.centerIn: parent
        width: Math.min(620, parent.width)
        spacing: 18 * shell.gapScale

        Text {
            text: qsTr("Network settings")
            color: shell.text
            font.family: shell.fontFamily
            font.pixelSize: 34 * shell.textScale
            font.weight: Font.DemiBold
            Accessible.role: Accessible.Heading
        }
        Rectangle {
            id: connectionCard
            width: parent.width
            height: connectionDetails.implicitHeight + 36
            radius: shell.radius
            color: shell.elevated
            Column {
                id: connectionDetails
                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 18 }
                spacing: 6
                Text {
                    id: connectionTitle
                    width: parent.width
                    wrapMode: Text.WrapAnywhere
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    text: root.connectionName || qsTr("No network connected")
                    textFormat: Text.PlainText
                    color: shell.elevatedText
                    font.family: shell.fontFamily
                    font.pixelSize: 22 * shell.textScale
                    font.weight: Font.DemiBold
                }
                Text {
                    objectName: "setupConnectionStatus"
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: root.connectionStatus
                    color: shell.elevatedMuted
                    font.family: shell.fontFamily
                    font.pixelSize: 16 * shell.textScale
                }
            }
        }
        Column {
            width: parent.width
            spacing: 12 * shell.gapScale
            SetupChoice {
                id: continueButton
                objectName: "setupNetworkContinue"
                width: parent.width
                text: root.connectionName ? qsTr("Use this connection") : qsTr("Continue offline")
                highlighted: !root.changeSelected
                Accessible.description: qsTr("%1. %2").arg(connectionTitle.text).arg(root.connectionStatus)
                onActiveFocusChanged: if (activeFocus) root.changeSelected = false
                onClicked: root.continueRequested()
            }
            SetupChoice {
                id: changeButton
                objectName: "setupNetworkChange"
                width: parent.width
                text: root.connectionName ? qsTr("Change") : qsTr("Choose Wi-Fi")
                highlighted: root.changeSelected
                onActiveFocusChanged: if (activeFocus) root.changeSelected = true
                onClicked: root.openChooser()
            }
        }
    }

    NetworkSettingsView {
        id: picker
        objectName: "setupNetworkPicker"
        anchors.fill: parent
        visible: root.choosing
        appearance: root.appearance
        setupMode: true
        onSetupConnectionAccepted: {
            root.choosing = false
            root.continueRequested()
        }
    }
}
