import QtQuick

Item {
    id: root
    // Resume/restart confirmation dialog shown when a movie or episode has a
    // saved Kodi resume point. Offers Resume at the saved position or Restart
    // from the beginning. Back dismisses the prompt without starting playback.
    property int resumePosition: 0
    property string mediaTitle: ""
    property string mediaKind: ""
    property int mediaId: 0
    property int selectedIndex: 0 // 0=Resume, 1=Restart
    signal closed(bool resume) // true=resume at saved point, false=restart from beginning
    signal cancelled()

    readonly property bool hasResume: resumePosition > 0
    readonly property var options: hasResume ? [
        {label: qsTr("Resume"), subtitle: qsTr("at %1").arg(stamp(resumePosition)), action: true},
        {label: qsTr("Restart"), subtitle: qsTr("from the beginning"), action: false}
    ] : [
        {label: qsTr("Play from beginning"), subtitle: qsTr("No saved resume point"), action: false}
    ]

    // Show the exact saved position even for recordings longer than an hour.
    function stamp(seconds) {
        const hours = Math.floor(seconds / 3600)
        const minutes = Math.floor(seconds / 60) % 60
        const secs = String(seconds % 60).padStart(2, "0")
        return hours ? hours + ":" + String(minutes).padStart(2, "0") + ":" + secs : minutes + ":" + secs
    }

    // Focus Resume when a new prompt opens so Confirm continues the saved title.
    function show(){visible=true;selectedIndex=0}
    // Clear the old selection before the next title can open this prompt.
    function hide(){visible=false;selectedIndex=0}
    // Leave playback untouched if the viewer backs out of the prompt.
    function back(){hide();cancelled()}
    // Preserve the focused action before hiding and resetting the selection.
    function confirm(){
        const choice = options[selectedIndex]
        hide();closed(choice.action)
    }
    // Consume remote input within the prompt while it owns focus.
    function handleCommand(command){
        if(!visible)return
        if(command===inputManager.back){back();return}
        if(command===inputManager.navigateUp || command===inputManager.navigateDown){
            selectedIndex = Math.max(0, Math.min(options.length-1, selectedIndex + (command===inputManager.navigateUp?-1:1)))
            return
        }
        if(command===inputManager.confirm){confirm();return}
    }

    visible: false
    anchors.fill: parent
    z: 100

    SurfacePalette { id:shell; appearance: root.appearance || ({}) }
    property var appearance: ({})

    MouseArea {
        anchors.fill: parent
        onPressed: {} // Keep clicks outside the dialog from reaching the underlying library.
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width-96, 640)
        height: Math.min(parent.height - 48, dialogContent.implicitHeight + 56)
        radius: 18
        color: shell.surface
        border.width: 2
        border.color: shell.focus
        Column {
            id: dialogContent
            anchors.fill: parent
            anchors.margins: 28
            spacing: 20
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: hasResume ? qsTr("Resume “%1”?").arg(mediaTitle) : qsTr("Play “%1”?").arg(mediaTitle)
                font.family: shell.fontFamily
                font.pixelSize: 24 * shell.textScale
                color: shell.text
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: hasResume ? qsTr("Resume at %1 or restart from the beginning.").arg(stamp(resumePosition))
                                : qsTr("No saved resume point. Starting from the beginning.")
                font.family: shell.fontFamily
                font.pixelSize: 17 * shell.textScale
                color: shell.muted
            }
            ListView {
                id: list
                width: parent.width
                height: options.length * 52 + Math.max(0, options.length - 1) * spacing
                clip: true
                model: options
                currentIndex: root.selectedIndex
                spacing: 8
                delegate: Rectangle {
                    required property int index
                    required property var modelData
                    width: list.width
                    height: 52
                    radius: 10
                    color: index === root.selectedIndex ? shell.selected : "transparent"
                    border.width: index === root.selectedIndex ? 2 : 0
                    border.color: shell.selectedFocus
                    Item {
                        anchors.fill: parent
                        anchors.margins: 14

                        Text {
                            text: modelData.label
                            color: index === root.selectedIndex ? shell.selectedText : shell.text
                            font.family: shell.fontFamily
                            font.pixelSize: 20 * shell.textScale
                            font.bold: true
                            width: Math.max(0, subtitleText.x - 12)
                            anchors.verticalCenter: parent.verticalCenter
                            elide: Text.ElideRight
                        }
                        Text {
                            id: subtitleText
                            text: modelData.subtitle
                            width: Math.min(implicitWidth, parent.width * 0.42)
                            anchors.verticalCenter: parent.verticalCenter
                            color: index === root.selectedIndex ? shell.selectedText : shell.muted
                            font.family: shell.fontFamily
                            font.pixelSize: 15 * shell.textScale
                            anchors.right: parent.right
                            elide: Text.ElideRight
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: { root.selectedIndex = index; root.confirm() }
                    }
                }
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("OK chooses · Back cancels")
                font.family: shell.fontFamily
                font.pixelSize: 14 * shell.textScale
                color: shell.muted
            }
        }
    }
}
