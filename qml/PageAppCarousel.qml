import QtQuick
import QtQuick.Controls

Item {
    id:root;objectName:"pageAppCarousel"
    property var registry:null
    property var buttonItems:null
    readonly property bool buttons:buttonItems!==null
    property var collection:({mode:"all",ids:[]})
    property var style:({})
    property var appearance:({})
    property var galleryAppearance:appearance
    SurfacePalette {id:galleryTheme;appearance:root.galleryAppearance}
    property real unit:1
    property bool readOnly:false
    property bool quietPreview:false
    property bool engaged:false
    property bool highlighted:false
    property string selectedId:""
    property string galleryId:""
    property string originId:""
    property string folderName:""
    property bool globalGalleryRoute:false
    property bool pendingGalleryRestore:false
    property string message:""
    property int previousCardIndex:0
    property int previousGalleryIndex:0
    onSelectedIdChanged:{const index=cards.findIndex(a=>a.id===selectedId);if(index>=0)previousCardIndex=index}
    onGalleryIdChanged:{const index=galleryApps.findIndex(a=>a.id===galleryId);if(index>=0)previousGalleryIndex=index}
    readonly property var allApps:(registry?registry.apps:[]).filter(a=>(a.type==="web" || a.type==="desktop" || a.type==="android") && (!collection.section || a.section===collection.section))
    readonly property bool collectionTooLarge:collection.mode==="all" && allApps.length>128
    readonly property var eligible:{
        const all=allApps
        return buttons?buttonItems:collection.mode==="selected"?(collection.ids || []).map(id=>all.find(a=>a.id===id) || {id:id,name:"Unavailable app",symbol:"?",unavailableReason:"This app is no longer available in this collection. Choose apps in Edit component to repair it."}):collectionTooLarge?[]:all
    }
    readonly property bool multipleRows:buttons && (style.layout || {}).mode==="grid"
    readonly property bool folderOnly:!buttons && style.folderOnly===true
    readonly property int capacity:Math.max(1,multipleRows?(style.layout.columns*style.layout.rows):(style.layout || {}).visibleColumns || 4)
    readonly property int cardColumns:multipleRows?style.layout.columns:Math.max(1,Math.min(capacity,cards.length))
    readonly property int cardRows:multipleRows?Math.max(1,Math.ceil(cards.length/cardColumns)):1
    readonly property bool overflow:eligible.length>capacity
    readonly property var storeApp:buttons || collection.showStore===false?null:(registry?registry.apps:[]).find(a=>a.type==="store") || null
    readonly property var galleryApps:eligible.concat(storeApp?[storeApp]:[])
    // Preview the first visible members in the folder's saved order.
    readonly property var previewApps: {
        if(!folderOnly)return []
        const view=style.appGallery || {}, hidden=view.hiddenIds || []
        const ids=(collection.ids || []).concat(view.addedIds || [])
        const order=view.orderIds || ids
        const positions=new Map(order.map((id,index)=>[id,index]))
        return allApps.filter(app=>!hidden.includes(app.id) && (collection.mode!=="selected" || ids.includes(app.id)))
            .sort((a,b)=>(positions.get(a.id) ?? order.length)-(positions.get(b.id) ?? order.length)
                || a.name.localeCompare(b.name) || a.id.localeCompare(b.id)).slice(0,9)
    }
    readonly property var cards:folderOnly?[{id:"__more__",name:style.moreLabel || (style.appGallery || {}).title || style.galleryTitle || folderName || "Folder"}]
        :eligible.slice(0,overflow?capacity-1:capacity).concat(overflow?[{id:"__more__",name:style.moreLabel || "More"}]:[])
    onCardsChanged:if(!cards.some(a=>a.id===selectedId))selectedId=cards.length?cards[Math.min(previousCardIndex,cards.length-1)].id:""
    onGalleryAppsChanged:if(!galleryApps.some(a=>a.id===galleryId))galleryId=galleryApps.length?galleryApps[Math.min(previousGalleryIndex,galleryApps.length-1)].id:""
    signal engage()
    signal launch(var action)
    signal allAppsRequested(string originId)
    // Use the first assigned action for artwork and preserve the complete sequence when activated.
    function buttonActions(button) {return button.actions && button.actions.length?button.actions:button.action && button.action.type?[button.action]:[]}
    // Borrow installed app artwork when a shortcut uses that app and has no custom image.
    function buttonArtwork(button) {
        const action=buttonActions(button)[0]
        const app=action && action.type==="launch-app" && registry?(registry.apps || []).find(entry=>entry.id===action.appId):null
        if(!app || button.logoSource)return button
        return Object.assign({},app,button,{logoSource:app.logoSource,cutoutLogoSource:app.cutoutLogoSource,inkLogoSource:app.inkLogoSource,symbol:button.symbol || app.symbol})
    }
    function logoSource(app){const mode=(app.presentation || {}).logoMode || style.logoMode || "cutout";return mode==="monochrome"?app.inkLogoSource || app.cutoutLogoSource || app.logoSource || "":mode==="cutout"?app.cutoutLogoSource || app.logoSource || "":app.logoSource || ""}
    function cardStyle(gallery){const options=typeof homeLayout!=="undefined"?homeLayout.studioOptions:{};const preset=(options.appIconStyles || {})[style.appIconStyle] || {};const result=Object.assign({},preset,style);delete result.visibleLabel;delete result.showHeading;delete result.headingSize;if(result.cardGap===undefined)result.cardGap=(style.layout || {}).gap || 0;if(gallery){if(result.labelSurfaceColor===undefined)result.labelSurfaceColor=galleryTheme.surface;if(result.labelColor===undefined)result.labelColor=galleryTheme.text;}return Object.assign(result,gallery?{variant:"orb",diameter:result.diameter || 78}:{},{icon:style.icon || "grid",logoMode:style.logoMode || "cutout",artFit:style.artFit || "contain"})}
    function artworkItem(item,gallery){const app=buttons?buttonArtwork(item):item;const mode=(app.presentation || {}).logoMode || style.logoMode || "cutout";return {name:app.name+(mode==="monochrome" && !app.inkLogoSource && app.logoSource?" · Brand":""),actions:buttons?buttonActions(item):[],appId:buttons?"":app.id,unavailableReason:app.unavailableReason || "",logoSource:logoSource(app),inkAvailable:!!app.inkLogoSource,iconOpticalScale:app.iconOpticalScale || 1,iconContrastBackdrop:app.iconContrastBackdrop || "",appSymbol:app.id==="__more__" || buttons && (app.presentation || {}).icon?"":app.symbol || (app.name || "").slice(0,1),presentation:Object.assign({},cardStyle(gallery),app.presentation || {})}}
    function focusState(){return {selectedId:selectedId,galleryId:galleryId,galleryOpen:gallery.opened || pendingGalleryRestore}}
    function restoreFocusState(state){
        if(!state)return
        if(cards.some(a=>a.id===state.selectedId))selectedId=state.selectedId
        pendingGalleryRestore=false
        if(galleryApps.some(a=>a.id===state.galleryId))galleryId=state.galleryId
        if(state.galleryOpen && overflow)gallery.open()
    }
    function activate(id){
        if(readOnly)return
        message=""
        if(id==="__more__"){
            if(globalGalleryRoute && !buttons){pendingGalleryRestore=false;allAppsRequested(originId);return}
            pendingGalleryRestore=false;galleryId=galleryApps.length?galleryApps[0].id:"";gallery.open();return
        }
        const app=galleryApps.find(a=>a.id===id)
        if(app && app.unavailableReason){message=app.unavailableReason;return}
        if(app){
            const actions=buttons?buttonActions(app):[]
            if(buttons && !actions.length){message="This button has no link. Choose a link in Edit component.";return}
            pendingGalleryRestore=gallery.opened
            if(gallery.opened)gallery.close()
            if(buttons)launch(actions.length===1?actions[0]:{actions:actions})
            else launch({type:"launch-app",appId:id})
        }
    }
    function handleCommand(command){
        if(readOnly)return false
        if(gallery.opened){
            if(command===inputManager.back){pendingGalleryRestore=false;gallery.close();return true}
            const index=galleryApps.findIndex(a=>a.id===galleryId)
            const delta=command===inputManager.navigateLeft?-1:command===inputManager.navigateRight?1:command===inputManager.navigateUp?-4:command===inputManager.navigateDown?4:0
            if(delta){const next=galleryApps[Math.max(0,Math.min(galleryApps.length-1,index+delta))];if(next)galleryId=next.id;return true}
            if(command===inputManager.confirm)activate(galleryId)
            return true
        }
        if(command===inputManager.back)return false
        const index=cards.findIndex(a=>a.id===selectedId)
        if(command===inputManager.navigateUp || command===inputManager.navigateDown){if(!multipleRows)return false;const target=index+(command===inputManager.navigateUp?-cardColumns:cardColumns);if(target<0 || target>=cards.length)return false;selectedId=cards[target].id;return true}
        if(command===inputManager.navigateLeft || command===inputManager.navigateRight){const next=cards[index+(command===inputManager.navigateRight?1:-1)];if(next)selectedId=next.id;return true}
        if(command===inputManager.confirm){activate(selectedId);return true}
        return false
    }
    Grid {
        visible:!root.folderOnly
        columns:root.cardColumns
        anchors.fill:parent;spacing:(root.style.cardGap===undefined?(root.style.layout || {}).gap || 0:root.style.cardGap)*root.unit
        Repeater {
            model:root.cards
            delegate:HomeCard {
                required property var modelData
                objectName:"appCarouselCard-"+modelData.id
                width:(root.width-(root.cardColumns-1)*parent.spacing)/root.cardColumns;height:(root.height-(root.cardRows-1)*parent.spacing)/root.cardRows
                item:root.artworkItem(modelData,false)
                appearance:root.appearance;unit:root.unit
                selected:(root.engaged || root.highlighted) && root.selectedId===modelData.id
                onActivated:{root.engage();root.selectedId=modelData.id;root.activate(modelData.id)}
            }
        }
    }
    Item {
        id:folderCover
        anchors.fill:parent
        visible:root.folderOnly
        readonly property bool focused:(root.engaged || root.highlighted) && root.selectedId==="__more__"
        readonly property real inset:Math.min(6*root.unit,height*.08)
        Accessible.role:Accessible.Button
        Accessible.name:folderTitle.text
        Accessible.onPressAction:if(!root.readOnly){root.engage();root.activate("__more__")}
        Rectangle {
            id:folderPanel
            objectName:"appFolderIconPanel"
            anchors.horizontalCenter:parent.horizontalCenter
            y:folderCover.inset
            width:Math.max(0,Math.min(parent.width-2*folderCover.inset,folderTitle.y-y-folderCover.inset))
            height:width
            radius:Math.min(width*.22,(root.style.radius ?? 16)*root.unit)
            readonly property color fill:root.style.surfaceColor || galleryTheme.surface
            color:Qt.rgba(fill.r,fill.g,fill.b,fill.a*(root.style.surfaceOpacity ?? 1))
            border.width:folderCover.focused?(root.style.focusWidth ?? 3)*root.unit:(root.style.borderWidth ?? 0)*root.unit
            border.color:folderCover.focused?(root.style.focusColor || galleryTheme.focus):(root.style.borderColor || galleryTheme.outline)

            Grid {
                anchors.centerIn:parent
                columns:3
                spacing:folderPanel.width*.045
                Repeater {
                    model:root.previewApps
                    delegate:Rectangle {
                        required property var modelData
                        width:folderPanel.width*.24;height:width
                        radius:width*.23
                        color:galleryTheme.selected
                        ArtworkImage {
                            id:miniature
                            objectName:"folderPreviewIcon-"+modelData.id
                            anchors.fill:parent;anchors.margins:parent.width*.08
                            radius:parent.radius;fit:"contain"
                            source:modelData.logoSource || root.logoSource(modelData)
                        }
                        Text {
                            anchors.centerIn:parent
                            visible:miniature.status!==Image.Ready
                            text:modelData.symbol || modelData.name.slice(0,1)
                            textFormat:Text.PlainText;color:galleryTheme.selectedText
                            font.pixelSize:Math.max(1,parent.width*.62);font.bold:true
                        }
                    }
                }
            }
            LineIcon {
                visible:!root.previewApps.length
                anchors.centerIn:parent
                width:parent.width*.38;height:width
                name:root.style.icon || "grid";ink:galleryTheme.text
            }
        }
        Text {
            id:folderTitle
            anchors.left:parent.left;anchors.right:parent.right;anchors.bottom:parent.bottom
            anchors.bottomMargin:folderCover.inset
            text:root.cards.length && root.folderOnly?root.cards[0].name:""
            textFormat:Text.PlainText;elide:Text.ElideRight;horizontalAlignment:Text.AlignHCenter
            font.family:galleryTheme.fontFamily;font.weight:Font.DemiBold
            font.pixelSize:Math.max(1,Math.min((root.style.labelSize || 18)*root.unit,parent.height*.25))
            color:root.style.labelColor || root.appearance.textColor || galleryTheme.text
        }
        MouseArea {
            anchors.fill:parent;enabled:folderCover.visible && !root.readOnly
            onClicked:{root.engage();root.selectedId="__more__";root.activate("__more__")}
        }
    }
    Text {anchors.centerIn:parent;width:parent.width;wrapMode:Text.WordWrap;horizontalAlignment:Text.AlignHCenter;visible:!root.quietPreview && !root.cards.length;text:root.collectionTooLarge?"Choose up to 128 apps":root.style.subtitle || (root.buttons?"Add buttons in Edit contents":root.collection.mode==="selected"?"Choose apps":"No installed apps");color:root.appearance.textColor || galleryTheme.text;font.pixelSize:18*root.unit}
    Text {anchors.left:parent.left;anchors.right:parent.right;anchors.bottom:parent.bottom;text:root.message;visible:!!text;wrapMode:Text.Wrap;color:root.appearance.textColor || galleryTheme.text;font.pixelSize:(root.style.labelSize || 18)*root.unit}
    Popup {
        id:gallery;objectName:"appCarouselGallery";parent:Overlay.overlay
        width:Math.min(parent?parent.width-48:900,900);height:Math.min(parent?parent.height-48:500,500)
        x:parent?(parent.width-width)/2:0;y:parent?(parent.height-height)/2:0
        closePolicy:Popup.NoAutoClose;padding:24
        background:Rectangle {color:galleryTheme.surface;radius:galleryTheme.radius;border.width:2;border.color:galleryTheme.focus}
        Column {
            anchors.fill:parent;spacing:16
            Text {width:parent.width;text:root.message || root.style.galleryTitle || "Apps";wrapMode:Text.Wrap;color:galleryTheme.text;font.family:galleryTheme.fontFamily;font.pixelSize:(root.message?18:28)*galleryTheme.textScale}
            GridView {
                id:galleryGrid;objectName:"appCarouselGalleryGrid";width:parent.width;height:parent.height-50;clip:true
                cellWidth:width/4;cellHeight:130;model:root.galleryApps;currentIndex:root.galleryApps.findIndex(a=>a.id===root.galleryId)
                highlightMoveDuration:0;highlightRangeMode:GridView.ApplyRange
                delegate:HomeCard {
                    required property var modelData
                    width:galleryGrid.cellWidth;height:galleryGrid.cellHeight
                    item:root.artworkItem(modelData,true)
                    appearance:root.galleryAppearance;selected:root.galleryId===modelData.id
                    onActivated:{root.galleryId=modelData.id;root.activate(modelData.id)}
                }
            }
        }
    }
}
