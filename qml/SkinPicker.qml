import QtQuick

Rectangle {
    id: root
    objectName: "skinPicker"
    required property var layoutModel
    property var ambientModel: null
    property var appearance: ({})
    property bool open: false
    property bool navigationActive: true
    property int selected: 0
    property int operation: 0
    property int deleteChoice: 0
    property int replacementChoice: 0
    property string replacementId: ""
    property bool replacementMenuOpen: false
    property int quickStarter: 0
    property int quickPalette: 0
    property string quickStep: "layout"
    property int quickAppliedChoice:0
    property string mode: "list"
    property string message: ""
    property var previewModel: null
    property var previewAmbient: null
    readonly property bool choosingReplacement: mode==="replace"
    readonly property bool confirmingDelete: mode==="delete" || choosingReplacement
    readonly property bool detailsVisible: mode==="actions" || confirmingDelete
    readonly property bool screensaverPreview: detailsVisible && actions[operation]?.id==="screensaver"
    readonly property var previewHome: previewModel
        ? (previewModel.homePageId ? previewModel.pageModel(previewModel.homePageId) || previewModel : previewModel)
        : null
    onVisibleChanged: if (!visible && (previewModel || previewAmbient)) {
        clearPreview()
        mode = "list"
        replacementMenuOpen = false
    }
    signal closed()
    signal navigationRequested()
    signal editSkin(string id)
    signal screensaverRequested(string id)
    signal duplicated(string sourceId, string copyId)

    SurfacePalette { id: skinTheme; appearance: root.appearance }
    color: skinTheme.elevated
    readonly property var entries: (layoutModel.skins || []).concat([
        {id:"__quick-setup",name:qsTr("Quick setup · choose layout and colors")},
        {id:"",name:qsTr("Add blank skin")}])
    readonly property var choice: entries[selected] || ({})
    readonly property var actions: (choice.id === layoutModel.activeSkinId ? [] : [{id:"activate",name:qsTr("Use this skin")}])
        .concat([{id:"edit",name:qsTr("Edit Home and pages")},{id:"screensaver",name:qsTr("Screensaver")},
            {id:"duplicate",name:qsTr("Duplicate skin")}], !choice.id
                ? [] : [{id:"delete",name:qsTr("Delete skin")}])
    readonly property var replacements: entries.filter(entry=>entry.id && entry.id!=="__quick-setup" && entry.id!==choice.id)
    readonly property var replacementSkin: replacements.find(entry=>entry.id===replacementId)
    readonly property var quickStarters: (layoutModel.pageStarterChoices ? layoutModel.pageStarterChoices() : []).slice(0,4)
    readonly property var quickSchemes: ((layoutModel.studioOptions.simpleStudio || {}).schemes || [])
    readonly property var quickScheme: quickSchemes[quickPalette] || ({colors:{}})
    readonly property var quickColors: Object.assign({}, quickScheme.colors || {},
        {highlight:(quickScheme.colors || {}).highlight || (quickScheme.colors || {}).accent})
    readonly property var displayedActions: [{name:qsTr("Cancel")}].concat(choosingReplacement
        ? (replacements.length ? [
            {name:replacementSkin?qsTr("Switch to: %1 ▾").arg(replacementSkin.name):qsTr("Switch to ▾")},
            {name:qsTr("Delete skin"),disabled:!replacementSkin}
        ] : []) : [{name:qsTr("Delete skin")}])

    // Open at a stable skin identity so returning from Studio restores focus.
    function begin(id) {
        clearPreview()
        selected=Math.max(0,entries.findIndex(entry=>entry.id===(id || layoutModel.activeSkinId)))
        replacementMenuOpen=false
        operation=0;mode="list";message="";open=true
    }
    // Keep layout and palette private until Apply publishes one transaction.
    function beginQuick() {
        clearPreview()
        quickStarter=Math.max(0,Math.min(quickStarters.length-1,quickStarter))
        quickPalette=Math.max(0,Math.min(quickSchemes.length-1,quickPalette))
        quickStep="layout";mode="quick";message=qsTr("Choose a layout. Nothing changes until Apply.")
        refreshQuickPreview()
    }
    // Rebuild the renderer draft when the starter or palette changes.
    function refreshQuickPreview() {
        const starter=quickStarters[quickStarter]
        if(!starter || !quickScheme || mode!=="quick")return
        previewModel=layoutModel.openQuickSetupPreview(starter.id,quickColors)
        if(!previewModel)message=layoutModel.errorString
    }
    // Publish layout and palette through one atomic setup operation.
    function applyQuick() {
        const starter=quickStarters[quickStarter]
        if(!starter)return
        if(layoutModel.applyQuickSetup(starter.id,quickColors)){
            clearPreview();mode="quickApplied";quickAppliedChoice=0
            message=qsTr("Layout and colors applied together. Undo restores the previous design.")
        } else message=layoutModel.errorString
    }
    // Select a skin or open the naming step for a new skin.
    function selectEntry() {
        message="";operation=0
        if(choice.id==="__quick-setup"){beginQuick()}
        else if(!choice.id){keyboard.value=qsTr("New skin");keyboard.selectedIndex=0;mode="create"}
        else {
            previewModel=layoutModel.openSkinPreview(choice.id)
            previewAmbient=ambientModel ? ambientModel.skinPreview(choice.id) : null
            mode="actions"
        }
    }
    // Release the preview before moving out of the selected skin.
    function clearPreview(){
        previewModel=null
        previewAmbient=null
        layoutModel.closeSkinPreview()
    }
    // Dispatch a chosen action only after selecting a skin from the list.
    function execute() {
        const action=actions[operation]
        if(!action)return
        message=""
        if(action.id==="activate") {
            if(layoutModel.activateSkin(choice.id)){clearPreview();mode="list";message=qsTr("Skin is active.")}
            else message=layoutModel.errorString
        } else if(action.id==="edit") editSkin(choice.id)
        else if(action.id==="screensaver") screensaverRequested(choice.id)
        else if(action.id==="duplicate"){keyboard.value=choice.name+qsTr(" copy");keyboard.selectedIndex=0;mode="duplicate"}
        else if(action.id==="delete"){
            deleteChoice=0
            replacementId=""
            replacementMenuOpen=false
            mode=choice.id===layoutModel.activeSkinId?"replace":"delete"
        }
    }
    // Switch away from an active custom skin before deleting its saved copy.
    function confirmDeletion() {
        if(replacementMenuOpen){
            replacementId=replacements[replacementChoice].id
            replacementMenuOpen=false
            deleteChoice=2
            return
        }
        if(deleteChoice===0){mode="actions";message="";return}
        if(choosingReplacement && deleteChoice===1){
            replacementChoice=Math.max(0,replacements.findIndex(entry=>entry.id===replacementId))
            replacementMenuOpen=true
            return
        }
        const id=choice.id
        const replacement=choosingReplacement?replacementSkin?.id:""
        if(choosingReplacement && (!replacement || !layoutModel.activateSkin(replacement))) {
            message=layoutModel.errorString
            return
        }
        if(layoutModel.deleteSkin(id))begin()
        else {
            const deletionError=layoutModel.errorString
            message=replacement && !layoutModel.activateSkin(id)
                ? qsTr("The skin could not be deleted or reactivated.") : deletionError
        }
    }
    // Add or copy a skin without activating it, then keep it selected.
    function finishName(name) {
        const creating=mode==="create", origin=choice.id
        const id=creating?layoutModel.createSkin(name):layoutModel.duplicateSkin(origin,name)
        if(!id){message=layoutModel.errorString;return}
        if(!creating)duplicated(origin,id)
        begin(id)
    }
    // Keep all list, detail and naming actions reachable from the remote.
    function handleCommand(command) {
        if(mode==="quickApplied"){
            if(command===inputManager.back || command===inputManager.navigateLeft){mode="list";message="";return}
            if(command===inputManager.navigateUp || command===inputManager.navigateDown)
                quickAppliedChoice=quickAppliedChoice===0?1:0
            else if(command===inputManager.confirm || command===inputManager.navigateRight){
                if(quickAppliedChoice===0 && layoutModel.undoQuickSetup()){mode="list";message=qsTr("Quick setup undone.")}
                else {mode="list";message=qsTr("Quick setup kept.")}
            }
            return
        }
        if(mode==="quick"){
            if(command===inputManager.back){
                if(quickStep==="preview" || quickStep==="palette"){quickStep=quickStep==="preview"?"palette":"layout";return}
                clearPreview();mode="list";message="";return
            }
            if(command===inputManager.navigateUp || command===inputManager.navigateDown){
                const delta=command===inputManager.navigateUp?-1:1
                if(quickStep==="layout")quickStarter=Math.max(0,Math.min(quickStarters.length-1,quickStarter+delta))
                else if(quickStep==="palette")quickPalette=Math.max(0,Math.min(quickSchemes.length-1,quickPalette+delta))
                refreshQuickPreview();return
            }
            if(command===inputManager.confirm || command===inputManager.navigateRight){
                if(quickStep==="layout"){quickStep="palette";return}
                if(quickStep==="palette"){quickStep="preview";return}
                applyQuick();return
            }
            return
        }
        if(mode==="create" || mode==="duplicate"){keyboard.handleCommand(command);return}
        if(command===inputManager.back || (command===inputManager.navigateLeft && (detailsVisible || mode==="list"))){
            if(replacementMenuOpen)replacementMenuOpen=false
            else if(mode==="list"){open=false;closed()}else if(confirmingDelete){mode="actions";message=""}else mode="list"
            if(mode==="list")clearPreview()
            return
        }
        if(command===inputManager.confirm || command===inputManager.navigateRight){
            if(mode==="list")selectEntry()
            else if(mode==="actions" && command===inputManager.confirm)execute()
            else if(confirmingDelete && command===inputManager.confirm)confirmDeletion()
            return
        }
        const change=command===inputManager.navigateUp?-1:command===inputManager.navigateDown?1:0
        if(mode==="list")selected=Math.max(0,Math.min(entries.length-1,selected+change))
        else if(mode==="actions")operation=Math.max(0,Math.min(actions.length-1,operation+change))
        else if(replacementMenuOpen)replacementChoice=Math.max(0,Math.min(replacements.length-1,replacementChoice+change))
        else if(confirmingDelete)deleteChoice=Math.max(0,Math.min(displayedActions.length-1-(choosingReplacement && replacements.length && !replacementSkin?1:0),deleteChoice+change))
    }

    MouseArea { anchors.fill:parent }
    Rectangle {
        objectName:"quickSetup"
        anchors.fill:parent;z:20;visible:root.mode==="quick";color:skinTheme.elevated
        Column {
            anchors.fill:parent;anchors.margins:24;spacing:12
            Text {text:qsTr("Quick setup");color:skinTheme.elevatedText;font.pixelSize:30*skinTheme.textScale;font.family:skinTheme.fontFamily}
            Text {width:parent.width;text:root.quickStep==="layout"?qsTr("1 · Choose layout · D-pad to compare"):root.quickStep==="palette"?qsTr("2 · Choose colors · four swatches with advanced Highlight in Studio") : qsTr("3 · Try it · Confirm applies layout and colors together");color:skinTheme.elevatedMuted;font.pixelSize:18*skinTheme.textScale;font.family:skinTheme.fontFamily;wrapMode:Text.WordWrap}
            Row {
                width:parent.width;height:Math.max(240,parent.height-y-92);spacing:18
                Column {
                    width:parent.width*0.32;height:parent.height;spacing:8
                    Repeater {
                        model:root.quickStep==="layout"?root.quickStarters:root.quickStep==="palette"?root.quickSchemes:[{name:qsTr("Apply this setup")},{name:qsTr("Back to colors")}]
                        delegate:Rectangle {
                            required property int index
                            required property var modelData
                            width:parent.width;height:48;radius:skinTheme.radius
                            property bool focused:(root.quickStep==="layout"?index===root.quickStarter:root.quickStep==="palette"?index===root.quickPalette:index===0)
                            color:focused?skinTheme.selected:skinTheme.surface
                            border.width:focused?2:0;border.color:skinTheme.selectedFocus
                            Text {anchors.fill:parent;anchors.margins:10;verticalAlignment:Text.AlignVCenter;text:modelData.name;color:parent.focused?skinTheme.selectedText:skinTheme.text;font.pixelSize:18*skinTheme.textScale;elide:Text.ElideRight}
                        }
                        Rectangle {
                            objectName:"quickSetupApplied"
                            anchors.centerIn:parent;width:Math.min(parent.width-80,640);height:220;z:21
                            visible:root.mode==="quickApplied";radius:skinTheme.radius;color:skinTheme.elevated
                            Column {
                                anchors.fill:parent;anchors.margins:24;spacing:12
                                Text {text:qsTr("Quick setup applied");color:skinTheme.elevatedText;font.pixelSize:26*skinTheme.textScale}
                                Text {width:parent.width;wrapMode:Text.WordWrap;text:root.message;color:skinTheme.elevatedMuted;font.pixelSize:17*skinTheme.textScale}
                                Repeater {
                                    model:[qsTr("Undo and restore the previous design"),qsTr("Keep this design")]
                                    delegate:Rectangle {
                                        required property int index
                                        required property string modelData
                                        width:parent.width;height:48;radius:8;color:index===root.quickAppliedChoice?skinTheme.selected:skinTheme.surface
                                        border.width:index===root.quickAppliedChoice?2:0;border.color:skinTheme.selectedFocus
                                        Text {anchors.fill:parent;anchors.margins:10;verticalAlignment:Text.AlignVCenter;text:modelData;color:parent.border.width?skinTheme.selectedText:skinTheme.text;font.pixelSize:18*skinTheme.textScale}
                                    }
                                }
                            }
                        }
                    }
                    Row {
                        visible:root.quickStep!=="layout";spacing:8
                        Repeater {
                            model:["background","cards","text","accent"]
                            delegate:Rectangle {required property var modelData;width:48;height:48;radius:8;color:root.quickColors[modelData] || "transparent";border.width:2;border.color:skinTheme.elevatedText}
                        }
                    }
                }
                Item {
                    width:Math.max(0,parent.width-parent.children[0].width-parent.spacing);height:parent.height;clip:true
                    Loader {
                        anchors.fill:parent;active:!!root.previewHome;sourceComponent:Screensaver {
                            pageModel:root.previewHome;artworkResolver:root.previewModel;reducedMotion:true
                        }
                    }
                    Rectangle {anchors.fill:parent;visible:!root.previewHome;color:skinTheme.surface;Text{anchors.centerIn:parent;width:parent.width-40;wrapMode:Text.WordWrap;text:qsTr("Preview unavailable");color:skinTheme.muted}}
                }
            }
            Text {text:root.message;visible:text.length>0;color:skinTheme.elevatedMuted;font.pixelSize:16*skinTheme.textScale;wrapMode:Text.WordWrap;width:parent.width}
        }
    }
    Row {
        anchors.fill:parent;spacing:18*skinTheme.gapScale
        Column {
        width:Math.min(parent.width*0.36,360*skinTheme.textScale);height:parent.height;spacing:14
        Text {text:qsTr("Skins");color:skinTheme.backgroundText;font.family:skinTheme.fontFamily;font.pixelSize:Math.round(34*skinTheme.textScale)}
        ListView {
            id:rows
            width:parent.width;height:Math.max(100,parent.height-y-42);spacing:8;clip:true
            visible:root.mode==="list" || root.detailsVisible
            model:root.entries
            currentIndex:root.selected
            highlightRangeMode:ListView.ApplyRange;highlightMoveDuration:0
            delegate:Rectangle {
                required property int index
                required property var modelData
                width:ListView.view.width;height:Math.max(54,64*skinTheme.textScale);radius:skinTheme.radius
                readonly property bool focused:index===rows.currentIndex
                color:focused && root.navigationActive?skinTheme.selected:skinTheme.surface
                border.width:focused && root.navigationActive && root.mode==="list"?2:0;border.color:skinTheme.selectedFocus
                Text {
                    anchors.left:parent.left;anchors.leftMargin:16;anchors.verticalCenter:parent.verticalCenter
                    width:parent.width-32;elide:Text.ElideRight;textFormat:Text.PlainText
                    text:modelData.name+(modelData.id===root.layoutModel.activeSkinId?qsTr(" · Active"):"")
                    color:parent.focused && root.navigationActive?skinTheme.selectedText:skinTheme.text;font.family:skinTheme.fontFamily;font.pixelSize:Math.round(22*skinTheme.textScale)
                }
                MouseArea {
                    anchors.fill:parent
                    enabled:!root.confirmingDelete
                    onClicked:{
                        if(!root.navigationActive)root.navigationRequested()
                        root.selected=index;root.selectEntry()
                    }
                }
            }
        }
        }
        Column {
            width:Math.max(0,parent.width-x);height:parent.height;spacing:10*skinTheme.gapScale
            visible:root.detailsVisible || root.message.length>0
            Text {
                id:skinTitle
                width:parent.width;visible:root.detailsVisible;elide:Text.ElideRight;textFormat:Text.PlainText
                text:root.choice.name || "";font.family:skinTheme.fontFamily;font.weight:Font.DemiBold
                color:skinTheme.backgroundText;font.pixelSize:28*skinTheme.textScale
            }
            Item {
                id:previewFrame
                objectName:"skinPreviewFrame"
                readonly property var viewport:root.layoutModel.studioOptions.referenceViewport || ({})
                readonly property real previewWidth:viewport.width || 1280
                readonly property real previewHeight:viewport.height || 720
                readonly property real availableHeight:Math.max(0,parent.height-skinTitle.height-previewLabel.height
                    -root.actions.length*actionRows.rowHeight-Math.max(0,root.actions.length-1)*actionRows.spacing
                    -3*parent.spacing-44*skinTheme.textScale)
                visible:root.mode==="actions" && !!root.previewHome
                width:Math.min(parent.width,Math.min(availableHeight,parent.height*0.46)*previewWidth/previewHeight)
                height:width*previewHeight/previewWidth;clip:true
                Item {
                    width:previewFrame.previewWidth;height:previewFrame.previewHeight
                    scale:previewFrame.width/width;transformOrigin:Item.TopLeft;enabled:false
                    Loader {
                        anchors.fill:parent;active:root.detailsVisible && !!root.previewHome
                        sourceComponent:root.screensaverPreview && root.previewAmbient?screensaverSample:homeSample
                    }
                    Component {
                        id:homeSample
                        Screensaver { pageModel:root.previewHome;artworkResolver:root.previewModel;reducedMotion:true }
                    }
                    Component {
                        id:screensaverSample
                        AmbientScreen {
                            settings:root.previewAmbient
                            layoutModel:root.previewModel
                            active:!!root.previewAmbient && !!root.previewModel
                            staticPreview:true
                        }
                    }
                }
            }
            Text {
                id:previewLabel
                visible:root.mode==="actions"
                text:!root.previewHome ? qsTr("Preview unavailable") : root.screensaverPreview ? qsTr("Screensaver preview") : qsTr("Home preview")
                color:skinTheme.backgroundMuted;font.family:skinTheme.fontFamily;font.pixelSize:16*skinTheme.textScale
            }
            ListView {
                id:actionRows
                objectName:"skinActions"
                readonly property real rowHeight:Math.max(42,46*skinTheme.textScale)
                visible:root.mode==="actions"
                width:parent.width;height:Math.max(0,parent.height-y-44*skinTheme.textScale)
                clip:true;spacing:4*skinTheme.gapScale;model:root.actions
                currentIndex:root.operation
                highlightRangeMode:ListView.ApplyRange;highlightMoveDuration:0
                onCurrentIndexChanged: if(currentIndex>=0)positionViewAtIndex(currentIndex,ListView.Contain)
                delegate:skinActionRow
            }
            Text {
                visible:!root.confirmingDelete && text.length>0;width:parent.width;wrapMode:Text.WordWrap;textFormat:Text.PlainText
                color:skinTheme.backgroundText;font.family:skinTheme.fontFamily;font.pixelSize:18*skinTheme.textScale
                text:root.message
            }
        }
    }
    Component {
        id:skinActionRow
        Rectangle {
            required property int index
            required property var modelData
            readonly property bool focused:index===ListView.view.currentIndex
            opacity:modelData.disabled?0.5:1
            width:ListView.view.width;height:actionRows.rowHeight
            radius:skinTheme.radius;color:focused?skinTheme.selected:skinTheme.surface
            border.width:focused?2:0;border.color:skinTheme.selectedFocus
            Text {
                anchors.fill:parent;anchors.margins:14;verticalAlignment:Text.AlignVCenter
                text:modelData.name;textFormat:Text.PlainText;elide:Text.ElideRight
                color:parent.focused?skinTheme.selectedText:skinTheme.text;font.family:skinTheme.fontFamily
                font.pixelSize:20*skinTheme.textScale
            }
            MouseArea {
                anchors.fill:parent;hoverEnabled:true
                enabled:!modelData.disabled
                onEntered:if(root.mode==="actions")root.operation=index
                onClicked:{
                    if(root.confirmingDelete){
                        if(root.replacementMenuOpen)root.replacementChoice=index
                        else root.deleteChoice=index
                        root.confirmDeletion()
                    }
                    else {root.operation=index;root.execute()}
                }
            }
        }
    }
    Rectangle {
        objectName:"skinDeleteDialog"
        anchors.fill:parent
        visible:root.confirmingDelete
        color:skinTheme.scrimBase
        MouseArea { anchors.fill:parent }
        Rectangle {
            anchors.centerIn:parent
            width:parent.width*0.88;height:parent.height*0.88
            radius:skinTheme.radius;color:skinTheme.elevated
            Column {
                anchors.fill:parent;anchors.margins:18*skinTheme.gapScale
                spacing:10*skinTheme.gapScale
                Text {
                    width:parent.width;wrapMode:Text.WordWrap
                    color:skinTheme.elevatedText;font.family:skinTheme.fontFamily;font.pixelSize:Math.round(20*skinTheme.textScale)
                    text:root.choosingReplacement
                        ? (root.replacements.length ? qsTr("Active skins cannot be deleted. Choose another skin to switch to before deleting.")
                            : qsTr("Active skins cannot be deleted. Add another skin first."))
                        : qsTr("Delete this saved skin and its pages?")
                }
                ListView {
                    objectName:"skinDeleteChoices"
                    width:parent.width;height:Math.max(0,parent.height-y-44*skinTheme.textScale)
                    clip:true;spacing:actionRows.spacing
                    model:!root.confirmingDelete?[]:root.replacementMenuOpen?root.replacements:root.displayedActions
                    currentIndex:root.replacementMenuOpen?root.replacementChoice:root.deleteChoice
                    onCurrentIndexChanged:if(currentIndex>=0)positionViewAtIndex(currentIndex,ListView.Contain)
                    delegate:skinActionRow
                }
                Text {
                    visible:text.length>0;width:parent.width;wrapMode:Text.WordWrap;textFormat:Text.PlainText
                    color:skinTheme.elevatedError;font.family:skinTheme.fontFamily;font.pixelSize:Math.round(18*skinTheme.textScale)
                    text:root.message
                }
            }
        }
    }
    OnScreenKeyboard {
        id:keyboard
        anchors.fill:parent;anchors.margins:40
        visible:root.mode==="create" || root.mode==="duplicate"
        onAccepted:text=>root.finishName(text)
        onCanceled:root.mode=root.mode==="create"?"list":"actions"
    }
}
