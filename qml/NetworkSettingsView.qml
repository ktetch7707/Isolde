import QtQuick
import QtQuick.Controls

Item {
    id: root
    signal setupConnectionAccepted()
    SurfacePalette { id: shell; appearance: root.appearance }
    Rectangle {anchors.fill:parent;z:-1;color:shell.surface}
    property var appearance: ({})
    property bool setupMode: false
    property int selectedIndex: 0
    property bool passwordPrompt: false
    property bool hiddenNetworkPrompt: false
    property bool connectionPrompt: false
    property string selectedSsid: ""
    property bool selectedNetworkSecured: false
    property string selectedConnectionName: ""
    property string selectedConnectionUuid: ""
    property int selectedConnectionAction: 0
    property bool keyboardOpen: false
    property string keyboardTarget: "password"
    property string joinState: ""
    property string joinSsid: ""
    property string joinMessage: ""
    property bool joinNeedsPassword: false
    property bool joinHidden: false
    readonly property bool joinDialogOpen: joinState.length > 0
    readonly property bool dialogOpen: keyboardOpen || passwordPrompt || hiddenNetworkPrompt || connectionPrompt || joinDialogOpen
    readonly property var actions: setupMode
        ? (networkSettings.wifiEnabled ? ["Refresh", "Join hidden Wi-Fi"] : ["Turn Wi-Fi on"])
        : ["Refresh", networkSettings.wifiEnabled ? "Turn Wi-Fi off" : "Turn Wi-Fi on", "Join hidden Wi-Fi"]
    readonly property var cast: setupMode || typeof localCast === "undefined" ? null : localCast
    readonly property bool tvCastActive: cast !== null && cast.enabled && cast.tvSelected
    readonly property bool remoteCastActive: cast !== null && cast.enabled && cast.remoteSelected
    readonly property var castActions: !cast ? [] : [
        { id: "cast", label: cast.enabled ? "Cast on local network · On" : "Cast on local network · Off" },
        { id: "tv", label: "TV view · " + (cast.tvSelected ? (cast.enabled ? "On" : "On when Cast is on") : "Off") },
        { id: "remote", label: "Phone remote · " + (cast.remoteSelected ? (cast.enabled ? "On" : "On when Cast is on") : "Off") },
        ...(!tvCastActive ? [{ id: "cast-tv", label: "Set TV password" }] : []),
        ...(!remoteCastActive ? [{ id: "cast-remote", label: "Set remote password" }] : [])
    ]
    readonly property int firstDeviceIndex: actions.length + castActions.length
    readonly property var listedDevices: setupMode ? [] : networkSettings.devices
    readonly property var listedConnections: setupMode ? [] : networkSettings.savedConnections
    readonly property int firstNetworkIndex: firstDeviceIndex + listedDevices.length
    readonly property int firstSavedIndex: firstNetworkIndex + networkSettings.wifiNetworks.length
    readonly property int totalRows: firstSavedIndex + listedConnections.length
    // Prevent the TV view from capturing the pairing credentials.
    onVisibleChanged: if (cast) cast.setPairingVisible(visible)
    readonly property var connectionActions: ["Connect", "Forget", "Cancel"]

    function selectedNetwork() {
        const index = selectedIndex - firstNetworkIndex
        if (index < 0 || index >= networkSettings.wifiNetworks.length)
            return null
        return networkSettings.wifiNetworks[index]
    }

    function selectedSavedConnection() {
        const index = selectedIndex - firstSavedIndex
        if (index < 0 || index >= listedConnections.length)
            return null
        return listedConnections[index]
    }

    // Route remote input to the visible dialog or to the network list after it closes.
    function handleCommand(command) {
        if (joinDialogOpen) {
            if (joinState === "pending") {
                if (command === inputManager.back || command === inputManager.confirm)
                    networkSettings.cancelWifiConnection()
            } else if (command === inputManager.back || command === inputManager.confirm) {
                const retry = command === inputManager.confirm && joinState === "failed"
                const advanceSetup = setupMode && joinState === "connected" && command === inputManager.confirm
                joinState = ""
                if (retry && joinNeedsPassword) {
                    selectedSsid = joinSsid
                    hiddenNetworkPrompt = joinHidden
                    if (joinHidden)
                        wifiSsid.text = joinSsid
                    passwordPrompt = true
                    wifiPassword.forceActiveFocus()
                } else if (retry) {
                    startWifiJoin(joinSsid, "", false, false)
                } else if (advanceSetup) {
                    setupConnectionAccepted()
                } else {
                    root.forceActiveFocus()
                }
            }
            return
        }
        if (keyboardOpen) {
            tvKeyboard.handleCommand(command)
            return
        }
        if (connectionPrompt) {
            if (command === inputManager.navigateLeft)
                selectedConnectionAction = Math.max(0, selectedConnectionAction - 1)
            else if (command === inputManager.navigateRight)
                selectedConnectionAction = Math.min(connectionActions.length - 1, selectedConnectionAction + 1)
            else if (command === inputManager.back) {
                connectionPrompt = false
                selectedConnectionAction = 0
            } else if (command === inputManager.confirm) {
                if (selectedConnectionAction === 0)
                    networkSettings.reconnect(selectedConnectionUuid)
                else if (selectedConnectionAction === 1)
                    networkSettings.forgetConnection(selectedConnectionUuid)
                connectionPrompt = false
                selectedConnectionAction = 0
            }
            return
        }
        if (passwordPrompt || hiddenNetworkPrompt) {
            if (command === inputManager.back) {
                closePasswordPrompts()
            } else if (command === inputManager.confirm) {
                if (hiddenNetworkPrompt && wifiSsid.activeFocus) {
                    wifiPassword.forceActiveFocus()
                    return
                }
                submitPassword(wifiPassword.text)
            }
            return
        }
        if (command === inputManager.navigateLeft && selectedIndex > 0 && selectedIndex < actions.length)
            selectedIndex--
        else if (command === inputManager.navigateRight && selectedIndex >= 0 && selectedIndex < actions.length - 1)
            selectedIndex++
        else if (command === inputManager.navigateUp)
            selectedIndex = Math.max(0, selectedIndex - 1)
        else if (command === inputManager.navigateDown) {
            const nextRow = selectedIndex < actions.length ? actions.length : selectedIndex + 1
            if (nextRow < totalRows)
                selectedIndex = nextRow
        }
        else if (command === inputManager.confirm) {
            const action = actions[selectedIndex]
            if (action === "Refresh") networkSettings.refresh()
            else if (action === "Turn Wi-Fi on" || action === "Turn Wi-Fi off")
                networkSettings.setWifiEnabled(!networkSettings.wifiEnabled)
            else if (action === "Join hidden Wi-Fi") {
                selectedSsid = ""
                hiddenNetworkPrompt = true
                passwordPrompt = true
                wifiSsid.forceActiveFocus()
            }
            else if (selectedIndex < firstDeviceIndex) {
                activateCastAction(selectedIndex - actions.length)
            }
            else {
                const network = selectedNetwork()
                if (network) {
                    selectedSsid = network.ssid
                    selectedNetworkSecured = network.security.length > 0
                    if (setupMode && network.active) {
                        joinSsid = network.ssid
                        joinState = "connected"
                    } else if (selectedNetworkSecured) {
                        passwordPrompt = true
                        wifiPassword.forceActiveFocus()
                    } else {
                        startWifiJoin(selectedSsid, "", false, false)
                    }
                }
            }
            const connection = selectedSavedConnection()
            if (connection) {
                selectedConnectionName = connection.name
                selectedConnectionUuid = connection.uuid
                selectedConnectionAction = 0
                connectionPrompt = true
            }
        }
    }

    // Use the TV keyboard to set either password before opening the listener.
    function activateCastAction(index) {
        const action = castActions[index].id
        if (action === "cast") {
            cast.setPairingVisible(true)
            cast.setEnabled(!cast.enabled)
        } else if (action === "tv") {
            cast.setViewEnabled(false, !cast.tvSelected)
        } else if (action === "remote") {
            cast.setViewEnabled(true, !cast.remoteSelected)
        } else {
            keyboardTarget = action
            tvKeyboard.passwordMode = true
            tvKeyboard.value = ""
            tvKeyboard.selectedIndex = 0
            keyboardOpen = true
            root.forceActiveFocus()
        }
    }

    function openKeyboard(target) {
        keyboardTarget = target
        tvKeyboard.passwordMode = target === "password"
        tvKeyboard.value = target === "ssid" ? wifiSsid.text : wifiPassword.text
        tvKeyboard.selectedIndex = 0
        keyboardOpen = true
        // Remote keys belong to the TV keyboard, not the underlying TextField.
        root.forceActiveFocus()
    }

    // Release text input and return focus before the dialog's fields become unavailable.
    function closePasswordPrompts() {
        passwordPrompt = false
        hiddenNetworkPrompt = false
        keyboardOpen = false
        tvKeyboard.value = ""
        wifiSsid.text = ""
        wifiPassword.text = ""
        root.forceActiveFocus()
    }

    // All input paths submit once and return to the same network selection.
    function submitPassword(password) {
        const ssid = hiddenNetworkPrompt ? wifiSsid.text : selectedSsid
        const hidden = hiddenNetworkPrompt
        closePasswordPrompts()
        startWifiJoin(ssid, password, true, hidden)
    }

    // Claim the progress dialog before starting the request so immediate errors have a visible home.
    function startWifiJoin(ssid, password, needsPassword, hidden) {
        joinSsid = ssid
        joinNeedsPassword = needsPassword
        joinHidden = hidden
        joinMessage = ""
        joinState = "pending"
        if (!networkSettings.connectToWifi(ssid, password, hidden)) {
            joinMessage = networkSettings.errorString || "Wi-Fi is busy. Try again."
            joinState = "failed"
        }
    }

    Connections {
        target: networkSettings
        // Only the view that started the request owns its confirmation and focus.
        function onWifiConnectionFinished(connected, message) {
            if (root.joinState !== "pending")
                return
            root.joinMessage = message
            root.joinState = connected ? "connected" : message.length ? "failed" : ""
            if (root.visible)
                root.forceActiveFocus()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: shell.scrim
        z: 30
        visible: root.joinDialogOpen
        MouseArea { anchors.fill: parent }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(620, parent.width - 80)
            height: joinContent.implicitHeight + 56
            radius: shell.radius
            color: shell.elevated
            Column {
                id: joinContent
                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 28 }
                spacing: 16 * shell.gapScale
                Text {
                    width: parent.width
                    wrapMode: Text.Wrap
                    color: shell.elevatedText
                    font.pixelSize: 26 * shell.textScale
                    text: root.joinState === "pending" ? "Connecting to " + root.joinSsid
                          : root.joinState === "connected" ? "Connected to " + root.joinSsid : root.joinMessage
                    Accessible.role: Accessible.StaticText
                }
                Button {
                    highlighted: true
                    implicitHeight: 54 * shell.gapScale
                    implicitWidth: Math.min(parent.width, 240 * shell.gapScale)
                    font.pixelSize: 20 * shell.textScale
                    text: root.joinState === "pending" ? qsTr("Stop waiting") : root.joinState === "failed" ? qsTr("Try again")
                        : root.setupMode ? qsTr("Continue") : qsTr("Done")
                    onClicked: root.handleCommand(inputManager.confirm)
                }
            }
        }
    }

    Rectangle {
        visible: root.connectionPrompt
        anchors.fill: parent
        color: shell.scrim
        z: 11
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(660, parent.width - 80)
            height: 270
            radius: shell.radius
            color: shell.elevated
            border.width: 2
            border.color: root.selectedConnectionAction === 1 ? shell.elevatedError : shell.elevatedFocus
            Column {
                anchors.fill: parent
                anchors.margins: 28
                spacing: 18 * shell.gapScale
                Text { font.family: shell.fontFamily; text: "SAVED NETWORK"; color: shell.elevatedText; font.pixelSize: 28 * shell.textScale; font.weight: Font.DemiBold; font.letterSpacing: 3 }
                Text { font.family: shell.fontFamily; text: root.selectedConnectionName; color: shell.elevatedMuted; font.pixelSize: 19 * shell.textScale; elide: Text.ElideRight; width: parent.width }
                Text { font.family: shell.fontFamily; text: "Connect brings this saved profile online. Forget removes its saved credentials and settings."; color: shell.elevatedMuted; font.pixelSize: 16 * shell.textScale; wrapMode: Text.WordWrap; width: parent.width }
                Row {
                    spacing: 12 * shell.gapScale
                    Repeater {
                        model: root.connectionActions
                        delegate: Rectangle {
                            required property int index
                            required property string modelData
                            objectName: "networkConnectionAction-" + index
                            width: 170; height: 52; radius: shell.radius
                            color: root.selectedConnectionAction === index ? shell.selected : shell.surface
                            border.width: root.selectedConnectionAction === index ? 3 : 1
                            border.color: root.selectedConnectionAction === index ? shell.selectedFocus : shell.focus
                            Text { font.family: shell.fontFamily; anchors.centerIn: parent; text: modelData; color: root.selectedConnectionAction === index ? shell.selectedText : shell.text; font.pixelSize: 17 * shell.textScale; font.weight: Font.DemiBold }
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        visible: !root.keyboardOpen && (root.passwordPrompt || root.hiddenNetworkPrompt)
        anchors.fill: parent
        color: shell.scrim
        z: 10
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(620, parent.width - 80)
            height: root.hiddenNetworkPrompt ? 330 : 260
            radius: shell.radius
            color: shell.elevated
            border.width: 2
            border.color: shell.elevatedFocus
            Column {
                anchors.fill: parent
                anchors.margins: 28
                spacing: 16 * shell.gapScale
                Text { font.family: shell.fontFamily; text: "JOIN WI-FI"; color: shell.elevatedText; font.pixelSize: 28 * shell.textScale; font.weight: Font.DemiBold; font.letterSpacing: 3 }
                Text { font.family: shell.fontFamily; visible: !root.hiddenNetworkPrompt; text: root.selectedSsid; color: shell.elevatedMuted; font.pixelSize: 18 * shell.textScale; elide: Text.ElideRight; width: parent.width }
                TextField {
                    id: wifiSsid; objectName: "networkSsidField"
                    visible: root.hiddenNetworkPrompt
                    width: parent.width
                    height: 54
                    color: shell.inputText
                    font.pixelSize: 19 * shell.textScale
                    placeholderText: "Network name"
                    placeholderTextColor: shell.inputMuted
                    background: Rectangle { radius: shell.radius; color: shell.input; border.width: 2; border.color: shell.inputFocus }
                    onActiveFocusChanged: if (activeFocus && root.hiddenNetworkPrompt) root.openKeyboard("ssid")
                    onAccepted: wifiPassword.forceActiveFocus()
                }
                TextField {
                    id: wifiPassword; objectName: "networkPasswordField"
                    width: parent.width
                    height: 54
                    echoMode: TextInput.Password
                    color: shell.inputText
                    font.pixelSize: 19 * shell.textScale
                    placeholderText: "Wi-Fi password"
                    placeholderTextColor: shell.inputMuted
                    background: Rectangle { radius: shell.radius; color: shell.input; border.width: 2; border.color: shell.inputFocus }
                    onActiveFocusChanged: if (activeFocus && (root.passwordPrompt || root.hiddenNetworkPrompt)) root.openKeyboard("password")
                    onAccepted: root.submitPassword(text)
                }
                Text { font.family: shell.fontFamily; text: "Enter connect    Esc cancel    Text fields open TV keyboard"; color: shell.elevatedMuted; font.pixelSize: 16 * shell.textScale }
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: root.keyboardOpen
        z: 19
        color: shell.scrim
        MouseArea { anchors.fill: parent }
    }

    OnScreenKeyboard { appearance: root.appearance;
        id: tvKeyboard; objectName: "networkTvKeyboard"
        visible: root.keyboardOpen
        z: 20
        readonly property bool wifiEntry: root.keyboardTarget === "ssid" || root.keyboardTarget === "password"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(0, Math.min(wifiEntry ? 960 : 1100, parent.width - 32))
        height: Math.max(0, Math.min(wifiEntry ? 560 : 400, parent.height - 24))
        entryTitle: !wifiEntry ? "" : root.keyboardTarget === "ssid" ? qsTr("Enter network name")
            : qsTr("Connect to %1").arg(root.hiddenNetworkPrompt ? wifiSsid.text : root.selectedSsid)
        entryPlaceholder: !wifiEntry ? "" : root.keyboardTarget === "ssid" ? qsTr("Network name") : qsTr("Wi-Fi password")
        submitLabel: !wifiEntry ? "" : root.keyboardTarget === "ssid" ? qsTr("Next") : qsTr("Connect")
        onAccepted: text => {
            if (root.keyboardTarget === "cast-tv" || root.keyboardTarget === "cast-remote") {
                root.cast.setPassword(root.keyboardTarget === "cast-remote", text)
                tvKeyboard.value = ""
                root.keyboardOpen = false
                root.forceActiveFocus()
            } else if (root.keyboardTarget === "ssid") {
                wifiSsid.text = text
                root.keyboardOpen = false
                wifiPassword.forceActiveFocus()
            } else {
                root.submitPassword(text)
            }
        }
        onCanceled: root.closePasswordPrompts()
    }

    Flickable {
        id: networkScroller
        anchors.fill: parent
        contentHeight: contentColumn.height
        contentY: Math.max(0, Math.min(Math.max(0, contentHeight - height), root.selectedIndex * 76 - 120))
        clip: true

        Column {
            id: contentColumn
            width: parent.width
            spacing: 20 * shell.gapScale

            Text { font.family: shell.fontFamily; text: root.setupMode ? qsTr("Choose Wi-Fi") : "NETWORK"; color: shell.text; font.pixelSize: 30 * shell.textScale; font.weight: Font.DemiBold }
            Text { visible: !root.setupMode; font.family: shell.fontFamily; text: networkSettings.summary + "  |  " + networkSettings.connectivity; color: shell.muted; font.pixelSize: 18 * shell.textScale }

        Row {
            spacing: 12 * shell.gapScale
            Repeater {
                model: root.actions
                delegate: Rectangle {
                    required property int index
                    required property string modelData
                    width: 220; height: 54; radius: shell.radius
                    color: root.selectedIndex === index ? shell.selected : shell.surface
                    border.width: root.selectedIndex === index ? 3 : 1
                    border.color: root.selectedIndex === index ? shell.selectedFocus : shell.outline
                    Text { font.family: shell.fontFamily; anchors.centerIn: parent; text: modelData; color: (root.selectedIndex === index) ? shell.selectedText : shell.text; font.pixelSize: 17 * shell.textScale; font.weight: Font.DemiBold }
                }
            }
        }

        Column {
            id: castPanel
            visible: root.cast !== null
            width: parent.width
            spacing: 8 * shell.gapScale
            Repeater {
                model: root.castActions
                delegate: Rectangle {
                    required property int index
                    required property var modelData
                    readonly property bool selected: root.selectedIndex === root.actions.length + index
                    width: castPanel.width; height: 54; radius: shell.radius
                    color: selected ? shell.selected : shell.surface
                    border.color: selected ? shell.selectedFocus : shell.outline
                    border.width: selected ? 3 : 1
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        x: 18; text: modelData.label; font.family: shell.fontFamily
                        color: parent.selected ? shell.selectedText : shell.text
                        font.pixelSize: 18 * shell.textScale
                    }
                    TapHandler {
                        onTapped: {
                            root.selectedIndex = root.actions.length + index
                            root.activateCastAction(index)
                        }
                    }
                }
            }
            Text {
                width: parent.width; wrapMode: Text.WordWrap
                color: shell.muted; font.family: shell.fontFamily; font.pixelSize: 16 * shell.textScale
                visible: root.tvCastActive
                text: root.tvCastActive
                      ? "TV: " + root.cast.address + "/tv/   |   Username: tv   |   Password: " + root.cast.tvPassword
                      : ""
            }
            Text {
                width: parent.width; wrapMode: Text.WordWrap
                visible: root.remoteCastActive
                color: shell.text; font.family: shell.fontFamily; font.pixelSize: 16 * shell.textScale
                text: visible ? "Phone: " + root.cast.address + "/remote/   |   Username: remote   |   Password: " + root.cast.remotePassword : ""
            }
            Text {
                width: parent.width; wrapMode: Text.Wrap
                visible: root.tvCastActive || root.remoteCastActive
                color: shell.muted; font.family: shell.fontFamily; font.pixelSize: 16 * shell.textScale
                text: visible ? (root.tvCastActive
                      ? "Verify the local certificate’s SHA-256 fingerprint. Leave Network settings to start viewing.\n"
                      : "Verify the local certificate’s SHA-256 fingerprint.\n") + root.cast.fingerprint : ""
            }
            Text {
                width: parent.width; wrapMode: Text.WordWrap
                visible: root.cast !== null && root.cast.error.length > 0
                color: shell.error; font.family: shell.fontFamily; font.pixelSize: 16 * shell.textScale
                text: visible ? root.cast.error : ""
            }
        }

        Text { visible: !root.setupMode; font.family: shell.fontFamily; text: "DEVICES"; color: shell.muted; font.pixelSize: 14 * shell.textScale; font.weight: Font.DemiBold; font.letterSpacing: 3 }
        Repeater {
            model: root.listedDevices
            delegate: Rectangle {
                required property int index
                required property var modelData
                width: parent.width; height: 58; radius: shell.radius
                color: root.selectedIndex === index + root.firstDeviceIndex ? shell.selected : shell.surface
                border.color: shell.outline
                Text { font.family: shell.fontFamily; anchors.left: parent.left; anchors.leftMargin: 18; anchors.verticalCenter: parent.verticalCenter; text: modelData.name + "  " + modelData.type; color: (root.selectedIndex === index + root.firstDeviceIndex) ? shell.selectedText : shell.text; font.pixelSize: 18 * shell.textScale; font.weight: Font.DemiBold }
                Text { font.family: shell.fontFamily; anchors.right: parent.right; anchors.rightMargin: 18; anchors.verticalCenter: parent.verticalCenter; text: modelData.state + (modelData.connection ? "  |  " + modelData.connection : ""); color: (root.selectedIndex === index + root.firstDeviceIndex) ? shell.selectedText : shell.muted; font.pixelSize: 16 * shell.textScale }
            }
        }

        Text { font.family: shell.fontFamily; visible: !root.setupMode && networkSettings.connectionDetails.length > 0; text: "CONNECTION DETAILS"; color: shell.muted; font.pixelSize: 14 * shell.textScale; font.weight: Font.DemiBold; font.letterSpacing: 3 }
        Repeater {
            model: root.setupMode ? [] : networkSettings.connectionDetails
            delegate: Row {
                required property var modelData
                width: parent.width
                height: 26
                spacing: 12 * shell.gapScale
                Text { font.family: shell.fontFamily; text: modelData.label; width: 110; color: shell.unavailable; font.pixelSize: 15 * shell.textScale; font.weight: Font.DemiBold }
                Text { font.family: shell.fontFamily; text: modelData.value; width: parent.width - 122; color: shell.text; font.pixelSize: 15 * shell.textScale; elide: Text.ElideRight }
            }
        }

        Text { font.family: shell.fontFamily; text: "WI-FI NETWORKS"; color: shell.muted; font.pixelSize: 14 * shell.textScale; font.weight: Font.DemiBold; font.letterSpacing: 3 }
        Repeater {
            model: networkSettings.wifiNetworks
            delegate: Rectangle {
                required property int index
                required property var modelData
                width: parent.width; height: 54; radius: shell.radius
                color: root.selectedIndex === index + root.firstNetworkIndex ? shell.selected : shell.surface
                border.color: shell.outline
                Text { font.family: shell.fontFamily; anchors.left: parent.left; anchors.leftMargin: 18; anchors.verticalCenter: parent.verticalCenter; text: (modelData.active ? "* " : "") + modelData.ssid; color: (root.selectedIndex === index + root.firstNetworkIndex) ? shell.selectedText : shell.text; font.pixelSize: 17 * shell.textScale; font.weight: Font.DemiBold }
                Text { visible: !root.setupMode || modelData.active; font.family: shell.fontFamily; anchors.right: parent.right; anchors.rightMargin: 18; anchors.verticalCenter: parent.verticalCenter; text: root.setupMode ? qsTr("Connected") : modelData.signal + "%  " + (modelData.security ? modelData.security : "open"); color: (root.selectedIndex === index + root.firstNetworkIndex) ? shell.selectedText : shell.muted; font.pixelSize: 15 * shell.textScale }
            }
        }

        Text { visible: !root.setupMode; font.family: shell.fontFamily; text: "SAVED NETWORKS"; color: shell.muted; font.pixelSize: 14 * shell.textScale; font.weight: Font.DemiBold; font.letterSpacing: 3 }
        Repeater {
            model: root.listedConnections
            delegate: Rectangle {
                required property int index
                required property var modelData
                width: parent.width; height: 54; radius: shell.radius
                color: root.selectedIndex === index + root.firstSavedIndex ? shell.selected : shell.surface
                border.width: root.selectedIndex === index + root.firstSavedIndex ? 2 : 1
                border.color: root.selectedIndex === index + root.firstSavedIndex ? shell.selectedFocus : shell.outline
                Text { font.family: shell.fontFamily; anchors.left: parent.left; anchors.leftMargin: 18; anchors.verticalCenter: parent.verticalCenter; text: modelData.name; color: (root.selectedIndex === index + root.firstSavedIndex) ? shell.selectedText : shell.text; font.pixelSize: 17 * shell.textScale; font.weight: Font.DemiBold }
                Text { font.family: shell.fontFamily; anchors.right: parent.right; anchors.rightMargin: 18; anchors.verticalCenter: parent.verticalCenter; text: modelData.type + (modelData.device && modelData.device !== "--" ? "  |  " + modelData.device : ""); color: (root.selectedIndex === index + root.firstSavedIndex) ? shell.selectedText : shell.muted; font.pixelSize: 15 * shell.textScale }
            }
        }

            Text { font.family: shell.fontFamily; visible: networkSettings.errorString.length > 0; text: networkSettings.errorString; color: shell.error; font.pixelSize: 16 * shell.textScale; wrapMode: Text.WordWrap; width: parent.width }
        }
    }
}
