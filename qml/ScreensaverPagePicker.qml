import QtQuick

Item {
    id: root
    objectName: "screensaverPagePicker"
    required property var layoutModel
    required property var settingsModel
    property var appearance: ({})
    property int selected: 0
    property int confirmation: 0
    property string pendingPageId: ""
    readonly property var pages: layoutModel.pages
    readonly property string linkedPageId: (settingsModel.pageIds || [])[0] || ""
    readonly property var rows: pendingPageId
        ? [qsTr("Cancel"), qsTr("Use this page")]
        : pages.map(page=>page.name+(linkedPageId===page.id?qsTr(" · Selected"):""))
            .concat([qsTr("Create or edit pages in Studio")])
    signal closed()
    signal editPagesRequested()

    SurfacePalette { id: pickerTheme; appearance: root.appearance }

    // Only the authored page's component types determine whether assignment needs review.
    function choose(index) {
        if (pendingPageId) {
            if (index===0) pendingPageId=""
            else if (settingsModel.setPageIds([pendingPageId],true)) pendingPageId=""
            return
        }
        const page=pages[index]
        if (!page) { editPagesRequested(); return }
        const model=layoutModel.pageModel(page.id)
        if (!model) return
        const safe=layoutModel.studioOptions.ambientSafeComponents || []
        if (model.items.some(item=>!safe.includes(item.family || item.componentType) || (item.actions || []).length)) {
            pendingPageId=page.id
            confirmation=0
        } else settingsModel.setPageIds([page.id],true)
    }

    // Keep confirmation reversible with the same remote controls as the picker.
    function handleCommand(command) {
        if (command===inputManager.back || command===inputManager.navigateLeft) {
            if (pendingPageId) pendingPageId=""
            else closed()
        } else if (command===inputManager.confirm) choose(pendingPageId?confirmation:selected)
        else {
            const move=command===inputManager.navigateUp?-1:command===inputManager.navigateDown?1:0
            if(pendingPageId)confirmation=Math.max(0,Math.min(1,confirmation+move))
            else selected=Math.max(0,Math.min(rows.length-1,selected+move))
        }
    }

    Column {
        anchors.fill: parent
        spacing: 12 * pickerTheme.gapScale
        Text {
            width: parent.width; text: root.pendingPageId?qsTr("Use this page as a screensaver?"):qsTr("Screensaver page")
            wrapMode: Text.WordWrap; color: pickerTheme.elevatedText; font.pixelSize: 30 * pickerTheme.textScale
        }
        Text {
            width: parent.width
            text: root.pendingPageId
                ? qsTr("This page contains interactive components. Any remote input wakes the screensaver.")
                : qsTr("Choose a page from this skin. Edit its components in Skin Studio.")
            wrapMode: Text.WordWrap; color: pickerTheme.elevatedMuted; font.pixelSize: 18 * pickerTheme.textScale
        }
        ListView {
            id: list
            objectName: "screensaverPageChoices"
            width: parent.width; height: Math.max(0,parent.height-y-status.height-parent.spacing)
            clip: true; spacing: 6 * pickerTheme.gapScale; model: root.rows
            currentIndex: root.pendingPageId?root.confirmation:root.selected
            onCurrentIndexChanged: if(currentIndex>=0)positionViewAtIndex(currentIndex,ListView.Contain)
            delegate: Rectangle {
                required property int index
                required property string modelData
                readonly property bool focused: index===list.currentIndex
                width:list.width; height:56*pickerTheme.textScale; radius:pickerTheme.radius
                color:focused?pickerTheme.selected:pickerTheme.surface
                border.width:focused?2:0; border.color:pickerTheme.selectedFocus
                Accessible.role:Accessible.Button
                Accessible.name:modelData
                Accessible.focused:focused
                Accessible.onPressAction:root.choose(index)
                Text {
                    anchors.fill:parent; anchors.margins:12;verticalAlignment:Text.AlignVCenter
                    text:modelData;textFormat:Text.PlainText;elide:Text.ElideRight
                    color:parent.focused?pickerTheme.selectedText:pickerTheme.text
                    font.family:pickerTheme.fontFamily;font.pixelSize: Math.round(20*pickerTheme.textScale)
                }
                MouseArea {anchors.fill:parent;onClicked:root.choose(index)}
            }
        }
        Text {id:status;width:parent.width;text:root.settingsModel.errorString;wrapMode:Text.WordWrap;color:pickerTheme.elevatedError}
    }
}
