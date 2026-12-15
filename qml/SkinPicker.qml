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
    property int buildIndex:0
    property int previewPage:0
    property bool showEmpty:false
    property bool editingSwatch:false
    property var customColors:({})
    readonly property var roles:["background","cards","text","accent","highlight"]
    readonly property var roleNames:[qsTr("Background"),qsTr("Cards"),qsTr("Text"),qsTr("Accent"),qsTr("Advanced · Highlight")]
    readonly property var quickRows:quickStep==="layout"?quickStarters:quickStep==="palette"?quickSchemes:
        [{name:qsTr("Try with remote")}].concat(roleNames.map((name,i)=>({name:name,swatch:quickColors[roles[i]]})),[{name:qsTr("Apply design")}])
    readonly property int quickIndex:quickStep==="layout"?quickStarter:quickStep==="palette"?quickPalette:buildIndex
    readonly property var previewPageEntry:quickStep==="try" && previewModel?previewModel.studioPages[previewPage]:null
    property string mode: "list"
    property string message: ""
    property var previewModel: null
    property var previewAmbient: null
    readonly property bool choosingReplacement: mode==="replace"
    readonly property bool confirmingDelete: mode==="delete" || choosingReplacement
    readonly property bool detailsVisible: mode==="actions" || confirmingDelete
    readonly property bool screensaverPreview: detailsVisible && actions[operation]?.id==="screensaver"
    readonly property var previewHome: previewModel
        ? (previewPageEntry ? (previewPageEntry.id?previewModel.pageModel(previewPageEntry.id):previewModel) : previewModel.homePageId ? previewModel.pageModel(previewModel.homePageId) || previewModel : previewModel)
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
        {id:"__quick-setup",name:qsTr("Quick setup · choose a layout and theme")},
        {id:"",name:qsTr("Add blank skin")}])
    readonly property var choice: entries[selected] || ({})
    readonly property var actions: (choice.id === layoutModel.activeSkinId ? [] : [{id:"activate",name:qsTr("Use this skin")}])
        .concat([{id:"edit",name:qsTr("Edit Home and pages")},{id:"screensaver",name:qsTr("Screensaver")},
            {id:"duplicate",name:qsTr("Duplicate skin")}], !choice.id
                ? [] : [{id:"delete",name:qsTr("Delete skin")}])
    readonly property var replacements: entries.filter(entry=>entry.id && entry.id!=="__quick-setup" && entry.id!==choice.id)
    readonly property var replacementSkin: replacements.find(entry=>entry.id===replacementId)
    readonly property var quickStarters: layoutModel.skinLayoutChoices()
    readonly property var quickSchemes: layoutModel.skinThemeChoices()
    readonly property var quickScheme: quickSchemes[quickPalette] || ({colors:{}})
    readonly property var quickColors: Object.assign({}, quickScheme.colors || {},
        {highlight:customColors.accent || (quickScheme.colors || {}).highlight || (quickScheme.colors || {}).accent},customColors)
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
        customColors=({});editingSwatch=false;previewPage=0;showEmpty=false
        quickStep="layout";mode="quick";message=qsTr("Choose a layout. Nothing changes until Apply.")
        refreshQuickPreview()
    }
    // Rebuild the renderer draft when the starter or palette changes.
    function refreshQuickPreview() {
        const starter=quickStarters[quickStarter]
        if(!starter || !quickScheme || mode!=="quick")return
        previewModel=layoutModel.previewStudioPair(starter.id,quickScheme.id,Object.keys(customColors).length?quickColors:{})
        message=previewModel?(quickStep==="layout"?starter.description || "":""):layoutModel.errorString || qsTr("Choose another layout or palette.")
    }
    // Publish layout and palette through one atomic setup operation.
    function applyQuick() {
        const starter=quickStarters[quickStarter]
        if(!starter)return
        if(previewModel && layoutModel.applyStudioPair(starter.id,quickScheme.id,Object.keys(customColors).length?quickColors:{})){
            clearPreview();mode="quickApplied";quickAppliedChoice=0
            message=qsTr("Your new skin is active. You can switch back to the previous skin.")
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
                if(quickAppliedChoice===0){
                    if(!layoutModel.undoQuickSetup()){message=layoutModel.errorString;return}
                    mode="list";message=qsTr("Quick setup undone.")
                }
                else {mode="list";message=qsTr("Quick setup kept.")}
            }
            return
        }
        if(mode==="quick"){
            if(editingSwatch){palettePicker.handleCommand(command);return}
            if(quickStep==="try"){
                if(previewLoader.item?.handleTrial(command))return
                if(command===inputManager.back){quickStep="build";message="";return}
                if(command===inputManager.menu){
                    const pages=previewModel.studioPages || []
                    if(pages.length)previewPage=(previewPage+1)%pages.length
                }else if(command===inputManager.search)showEmpty=!showEmpty
                else if(previewLoader.item)previewLoader.item.navigatePreview(command)
                return
            }
            if(command===inputManager.back){
                if(quickStep==="build" || quickStep==="palette"){quickStep=quickStep==="build"?"palette":"layout";return}
                clearPreview();mode="list";message="";return
            }
            const delta=command===inputManager.navigateUp?-1:command===inputManager.navigateDown?1:0
            if(delta){
                const index=Math.max(0,Math.min(quickRows.length-1,quickIndex+delta))
                if(quickStep==="build"){buildIndex=index;return}
                if(quickStep==="layout")quickStarter=index
                else {quickPalette=index;customColors=({})}
                refreshQuickPreview();return
            }
            if(command!==inputManager.confirm && command!==inputManager.navigateRight)return
            if(quickStep==="layout"){quickStep="palette";message="";return}
            if(quickStep==="palette"){quickStep="build";buildIndex=0;message="";return}
            if(buildIndex===0){
                if(!previewModel)return
                quickStep="try";previewPage=0;showEmpty=false
                message=qsTr("D-pad moves focus · Menu changes page · OK previews · Search toggles samples · Back returns")
            }else if(buildIndex===quickRows.length-1)applyQuick()
            else {editingSwatch=true;palettePicker.begin(quickColors[roles[buildIndex-1]])}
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

    StudioColorPicker {
        id:palettePicker;anchors.fill:parent;z:30;visible:root.editingSwatch && root.mode==="quick";allowExact:false
        appearance:skinTheme.tokens;settings:root.layoutModel.studioOptions.colorPicker || ({})
        roleName:root.roleNames[root.buildIndex-1] || ""
        themeColors:root.roles.map((key,i)=>({name:root.roleNames[i],value:root.quickColors[key]}))
        resetLabel:qsTr("Use theme color")
        onCanceled:root.editingSwatch=false
        onAccepted:(value,reset)=>{
            const draft=Object.assign({},root.customColors),key=root.roles[root.buildIndex-1]
            if(reset)delete draft[key];else draft[key]=value
            root.customColors=draft;root.editingSwatch=false;root.refreshQuickPreview()
        }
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

    MouseArea { anchors.fill:parent }
    Rectangle {
        objectName:"quickSetup"
        anchors.fill:parent;z:20;visible:root.mode==="quick";color:skinTheme.elevated
        Column {
            anchors.fill:parent;anchors.margins:24;spacing:12
            Text {text:qsTr("Quick setup");color:skinTheme.elevatedText;font.pixelSize:30*skinTheme.textScale;font.family:skinTheme.fontFamily}
            Text {width:parent.width;text:root.quickStep==="layout"?qsTr("Choose a layout"):root.quickStep==="palette"?qsTr("Choose a theme"):qsTr("Preview your skin");color:skinTheme.elevatedMuted;font.pixelSize:18*skinTheme.textScale;font.family:skinTheme.fontFamily;wrapMode:Text.WordWrap}
            Row {
                width:parent.width;height:Math.max(240,parent.height-y-92);spacing:18
                ListView {
                    width:root.quickStep==="try"?0:parent.width*0.32;height:parent.height;spacing:8;clip:true
                    model:root.quickRows;currentIndex:root.quickIndex
                    delegate:Rectangle {
                        required property int index
                        required property var modelData
                        width:ListView.view.width;height:52*skinTheme.textScale;radius:skinTheme.radius
                        property bool focused:index===root.quickIndex
                        color:focused?skinTheme.selected:skinTheme.surface
                        border.width:focused?2:0;border.color:skinTheme.selectedFocus
                        MouseArea {
                            anchors.fill:parent;hoverEnabled:true
                            onClicked:{
                                if(root.quickStep==="build")root.buildIndex=parent.index
                                else {
                                    if(root.quickStep==="layout")root.quickStarter=parent.index
                                    else {root.quickPalette=parent.index;root.customColors=({})}
                                    root.refreshQuickPreview()
                                }
                                root.handleCommand(inputManager.confirm)
                            }
                        }
                        Rectangle {id:chip;visible:!!modelData.swatch;color:modelData.swatch || "transparent";width:visible?28:0;height:width;radius:width/2;anchors.left:parent.left;anchors.leftMargin:10;anchors.verticalCenter:parent.verticalCenter;border.width:1;border.color:skinTheme.text}
                        Text {anchors.left:chip.right;anchors.right:parent.right;anchors.margins:10;anchors.verticalCenter:parent.verticalCenter;text:modelData.name;color:parent.focused?skinTheme.selectedText:skinTheme.text;font.pixelSize:18*skinTheme.textScale;elide:Text.ElideRight}
                    }
                }
                Item {
                    width:Math.max(0,parent.width-parent.children[0].width-parent.spacing);height:parent.height;clip:true
                    Loader {
                        id:previewLoader;anchors.fill:parent;active:!!root.previewHome;sourceComponent:Screensaver {
                            hideSamples:root.quickStep==="try" && root.showEmpty
                            pageModel:root.previewHome;artworkResolver:root.previewModel;reducedMotion:true;samplePreview:true
                        }
                    }
                    MouseArea {anchors.fill:parent;enabled:root.quickStep==="try";onClicked:root.handleCommand(inputManager.back)}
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
