import QtQuick
import QtQuick.Controls

FocusScope {
    id: root

    signal continueRequested()
    signal backRequested()

    property bool choosing: false
    property bool changeSelected: false
    readonly property string connectionName: currentConnection()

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

    SurfacePalette { id: shell }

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
            Accessible.role: Accessible.Heading
        }
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: root.connectionName || qsTr("No network connected")
            color: shell.text
            font.family: shell.fontFamily
            font.pixelSize: 24 * shell.textScale
            Accessible.role: Accessible.StaticText
        }
        Column {
            width: parent.width
            spacing: 12 * shell.gapScale
            Button {
                id: continueButton
                objectName: "setupNetworkContinue"
                width: parent.width
                implicitHeight: 54 * shell.gapScale
                font.pixelSize: 20 * shell.textScale
                text: root.connectionName ? qsTr("Use this connection") : qsTr("Continue offline")
                highlighted: !root.changeSelected
                Accessible.description: root.connectionName || qsTr("No network connected")
                onActiveFocusChanged: if (activeFocus) root.changeSelected = false
                onClicked: root.continueRequested()
            }
            Button {
                id: changeButton
                objectName: "setupNetworkChange"
                width: parent.width
                implicitHeight: 54 * shell.gapScale
                font.pixelSize: 20 * shell.textScale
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
        setupMode: true
        onSetupConnectionAccepted: {
            root.choosing = false
            root.focusChoice(false)
        }
    }
}
