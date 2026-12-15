import QtQuick
import "ComponentStates.js" as ComponentStates

// A placed panel reads page-local context. Only the owning shelf or shell performs actions.
Rectangle {
    id:panel
    required property var host
    required property var entry
    required property var style
    required property var context
    required property var childrenData
    required property real unit
    required property bool highlighted
    property int selected:0
    property string notice:""
    readonly property bool passive:host.editMode || host.previewOnly || host.freezeData
    readonly property bool engaged:host.activeMediaWidgetId===entry.id
    readonly property bool modal:["dialog","drawer"].includes(entry.family)
    readonly property bool expanded:modal && engaged
    readonly property bool filtering:entry.family==="filter-bar"
    readonly property bool indicator:entry.family==="status-indicator"
    readonly property bool mediaPanel:["featured-panel","details-panel"].includes(entry.family)
    readonly property var fixed:style.fixedMedia
    readonly property var item:fixed?{mediaType:fixed.movieId?"movie":"tvshow",mediaId:fixed.movieId || fixed.tvShowId,title:entry.name}:context.item || null
    readonly property var source:entry.bindings?.focusedItem || entry.bindings?.selectedItem || ""
    readonly property var audio:typeof audioSettings==="undefined"?null:audioSettings
    readonly property var capture:typeof captureController==="undefined"?null:captureController
    readonly property var inputs:links.includes("inputs") && capture && !passive?capture.inputs.filter(row=>row.available):[]
    property string requested:""
    property int requestedVolume:-1
    property bool requestedMute:false
    readonly property bool audioMatches:!!audio && (requested==="mute"?audio.muted===requestedMute:audio.volume===requestedVolume)
    readonly property bool inputRequest:requested.startsWith("input:")
    readonly property bool audioRequest:["volume-down","volume-up","mute"].includes(requested)
    readonly property bool pending:inputRequest?capture?.switchState==="sending" || capture?.state==="awaiting-frames":audioRequest && !!audio?.mixerBusy
    readonly property bool failed:inputRequest?capture?.switchState==="error" || ["error","no-signal","device-missing","format-missing","serial-missing"].includes(capture?.state):audioRequest && !pending && (!audio?.mixerAvailable || !audioMatches)
    readonly property bool confirmed:!failed && !pending && (audioRequest && !!audio?.mixerAvailable || inputRequest && capture?.state==="receiving-frames" && "input:"+capture.activeInput===requested)
    readonly property var filters:filtering?host.filterShelves(entry).map(row=>host.componentFilters[row.id] || {libraryView:"all"}):[]
    readonly property var links:style.panelControls || host.collectionDefaults?.[entry.family]?.presentation?.panelControls || []
    readonly property var options:links.reduce((all,id)=>all.concat(id==="inputs"?inputs.map(row=>"input:"+row.number):[id]),[]).concat(childrenData.filter(row=>!row.item.hidden && row.item.actions?.length)
        .map(row=>"button:"+row.item.id)).filter((id,index,all)=>all.indexOf(id)===index &&
        (!id.startsWith("button:") || host.headerPageButton(id)) &&
        (id!=="queue" || item?.mediaType==="song") &&
        (id!=="start" || item?.resume?.position>0) && (id!=="close" || modal))
    readonly property bool cycle:filtering && style.filterStyle==="cycle"
    readonly property var controls:cycle && options.length?[options[(options.indexOf(requested)+1)%options.length]]:options
    readonly property bool vertical:style.layout?.mode==="column"
    readonly property bool grid:style.layout?.mode==="grid"
    readonly property int columns:vertical?1:grid?Math.max(1,style.layout?.columns || 1):Math.max(1,controls.length)
    readonly property real inset:Math.min((style.layout?.padding ?? 10)*unit,height/6,width/6)
    readonly property real gap:(style.layout?.gap ?? 8)*unit
    readonly property real progress:item?.resume?.total>0?item.resume.position/item.resume.total:
        item?.playcount>0?1:item?.progress ?? -1
    readonly property var artwork:!passive && mediaPanel && item?.mediaType!=="game" && item?.mediaId && host.libraryProvider
        ? host.libraryProvider.artwork(item.mediaType,item.mediaId):null
    readonly property var metadata:style.hidePanelMetadata?[]:[item?.year,item?.artist,item?.album,item?.genre]
    readonly property string description:style.hidePanelSummary?"":item?.summary || item?.plot || item?.subtitle || ""
    readonly property string detailsText:(style.panelSummaryFirst?[description].concat(metadata):metadata.concat([description])).filter(Boolean).join(" · ")
    readonly property string title:item?.title || item?.label || item?.name || style.visibleLabel || entry.name || ""
    readonly property string feedback:notice || (cycle?options.filter(id=>checkState(id)).map(id=>labels[id]).join(" · "):inputRequest?[capture?.switchStatus,capture?.status].filter(Boolean).join(" · "):
        audioRequest && pending?qsTr("Updating volume…"):audioRequest && failed?audio?.backendStatus || qsTr("Could not confirm volume"):audioRequest?audio?.backendStatus || qsTr("Audio unavailable"):context.loading?qsTr("Loading…"):context.offline?context.status:
        context.empty?qsTr("No results"):entry.family==="quick-settings" && audio?audio.backendStatus:
        indicator?context.status || qsTr("Choose a source in Item bindings"):"")
    readonly property var searchTargets:entry.family==="action-bar" && entry.bindings?.appliedFilters
        ?host.filterShelves(entry).filter(row=>row.family==="search-results"):[]
    readonly property var searchWidget:searchTargets.length===1?host.pageWidget(searchTargets[0].id):null
    readonly property var labels:({"back":qsTr("Back"),"search":searchWidget?.searchQuery || qsTr("Search"),"settings":qsTr("Settings"),
        "sources":qsTr("Sources"),"profiles":qsTr("Profiles"),"volume-up":qsTr("Volume +"),"volume-down":qsTr("Volume −"),
        "mute":audio && audio.muted?qsTr("Unmute"):qsTr("Mute"),"all":qsTr("All"),"recent":qsTr("Recent"),
        "watched":qsTr("Watched"),"continue":qsTr("Continue"),"ascending":qsTr("A–Z"),"descending":qsTr("Z–A"),
        "play":item?.resume?.position>0?qsTr("Resume"):["show","tvshow","season","album","playlist","artist"].includes(item?.mediaType)?qsTr("Open"):qsTr("Play"),
        "start":qsTr("Play from start"),"queue":qsTr("Add to queue"),"close":qsTr("Cancel")})
    SurfacePalette {id:panelPalette;appearance:panel.host.appearance}
    objectName:"semantic-"+entry.family
    clip:true
    radius:(style.radius ?? panelPalette.radius)*unit
    readonly property color fill:style.surfaceColor || panelPalette.surface
    color:Qt.rgba(fill.r,fill.g,fill.b,style.surfaceOpacity ?? 1)
    border.width:(highlighted || expanded?Math.max(2,style.focusWidth ?? 3):style.borderWidth ?? 0)*unit
    border.color:highlighted || expanded?style.focusColor || panelPalette.focus:style.borderColor || panelPalette.surface
    Accessible.role:Accessible.Pane
    Accessible.name:title
    Accessible.description:feedback
    property string selectedControl:""
    onControlsChanged:{
        const retained=controls.indexOf(selectedControl)
        selected=retained>=0?retained:Math.min(selected,Math.max(0,controls.length-1))
    }
    onSelectedChanged:selectedControl=controls[selected] || ""
    onEngagedChanged:if(!engaged){notice="";if(modal)selected=0}
    // Send completion only when the adapter reports the resulting state.
    function publishStatus(){
        if(!host || !entry || passive || entry.family!=="quick-settings")return
        const active=inputs.find(row=>capture?.state==="receiving-frames" && capture.activeInput===row.number)
        host.updateComponentContext(entry.id,active || null,{status:feedback,current:!!active,pending:pending,error:failed,succeeded:confirmed})
    }
    Timer {id:statusTimer;interval:0;onTriggered:panel.publishStatus()}
    onFeedbackChanged:if(!passive && entry?.family==="quick-settings")statusTimer.restart()
    onConfirmedChanged:if(!passive && entry?.family==="quick-settings")statusTimer.restart()
    onInputsChanged:if(!passive && entry?.family==="quick-settings")statusTimer.restart()
    onItemChanged:notice=""
    // A filter can cover shelves currently showing different views.
    function checkState(id){
        if(id.startsWith("input:") && capture?.state==="receiving-frames" && id==="input:"+capture.activeInput)return "active"
        if(id==="mute")return audio?.muted?"checked":""
        if(!filtering || !filters.length)return ""
        const count=filters.filter(filter=>(filter.libraryView===id && !(id==="all" && filter.watchedOnly)) || filter.order===id || (id==="watched" && filter.watchedOnly)).length
        return count===filters.length?"checked":count?"indeterminate":""
    }
    // Enter without executing a dialog's first action.
    function engage(){
        if(!passive)host.engageMediaWidget(entry.id)
    }
    // Restore the invoking tile without issuing a second Back to the enclosing page.
    function closePanel(){host.releasePanel(entry.id)}
    // Delegate commands through validated page actions or the owning adapter.
    function invoke(index){
        if(passive)return
        if(modal && !engaged){engage();return}
        const id=controls[index]
        if(!id || pending)return
        selected=index;notice="";requested=id
        if(id.startsWith("input:")){
            const input=inputs.find(row=>"input:"+row.number===id)
            if(input)host.actionActivated({schemaVersion:1,type:"switch-input",input:input.number},entry.id)
            else notice=qsTr("Input unavailable")
            return
        }
        if(id==="search" && entry.family==="action-bar" && entry.bindings?.appliedFilters){
            if(!searchWidget?.client || searchWidget.client.busy){notice=qsTr("Choose an available Search results shelf in Item bindings.");return}
            host.restoreFocus(searchTargets[0].id)
            host.engageMediaWidget(searchTargets[0].id)
            searchWidget.searchOrigin=entry.id
            searchWidget.invoke(-1)
            return
        }
        if(id==="close"){closePanel();return}
        if(id==="back"){closePanel();host.pageBackRequested();return}
        if(id.startsWith("button:")){
            const button=host.headerPageButton(id)
            if(!button || host.unavailableReason(button)){notice=qsTr("This action is unavailable.");return}
            if(modal)closePanel()
            host.actionActivated({actions:button.actions},entry.id)
        }else if(["volume-up","volume-down","mute"].includes(id)){
            if(audio && !audio.mixerAvailable){requested="";audio.refreshBackend();notice=qsTr("Checking audio. Try the control again.");return}
            if(!audio || !audio.mixerAvailable){notice=audio?.backendStatus || qsTr("Audio unavailable");return}
            requestedMute=!audio.muted
            requestedVolume=Math.max(0,Math.min(100,audio.volume+(id==="volume-up"?1:-1)*audio.volumeStep))
            if(id==="mute")audio.toggleMute()
            else audio.adjustVolume((id==="volume-up"?1:-1)*audio.volumeStep)
        }else if(["play","start","queue"].includes(id)){
            if(fixed && id==="play"){host.actionActivated(fixed,entry.id);return}
            const widget=host.pageWidget(source)
            if(!widget || !widget.activateBound || !widget.activateBound(item,id,entry.id))
                notice=qsTr("Select an available item on the linked shelf.")
            else if(modal)closePanel()
        }else if(["all","recent","watched","continue","ascending","descending"].includes(id))
            notice=host.applyComponentFilter(entry,id)
        else host.activateHeaderControl(id)
    }
    // Non-modal strips yield at their edges. Modal navigation never escapes behind the overlay.
    function handleCommand(command){
        if(passive)return false
        if(command===inputManager.back){if(modal)closePanel();return false}
        if(command===inputManager.confirm){invoke(selected);return true}
        const step=command===inputManager.navigateLeft && !vertical?-1:command===inputManager.navigateRight && !vertical?1:
            command===inputManager.navigateUp && (vertical || grid)?-buttons.lanes:command===inputManager.navigateDown && (vertical || grid)?buttons.lanes:0
        if(!step || !controls.length)return modal
        let next=selected+step
        if(style.layout?.wrap)next=(next+controls.length)%controls.length
        if(next<0 || next>=controls.length)return modal
        selected=next
        return true
    }
    MouseArea {anchors.fill:parent;enabled:!panel.passive;onClicked:panel.engage()}
    ArtworkImage {
        id:art
        visible:!panel.style.hidePanelArt && !!panel.artwork?.source
        x:panel.style.panelArtRight?parent.width-width-panel.inset:panel.inset;y:panel.inset;height:parent.height-2*y
        width:visible?Math.min(parent.width*.36,height*.75):0
        radius:panel.radius;source:panel.artwork?.source || "";fit:panel.style.artFit || "cover"
        crop:panel.style.imageCrop || null;focalX:panel.style.artFocalX ?? .5;focalY:panel.style.artFocalY ?? .5
    }
    Item {
        readonly property real reserve:art.visible?art.width+panel.gap:0
        x:panel.inset+(panel.style.panelArtRight?0:reserve);y:panel.inset
        width:Math.max(0,parent.width-2*panel.inset-reserve);height:Math.max(0,parent.height-2*y)
        Text {
            id:heading;y:panel.style.panelActionsFirst?buttons.height:0;width:parent.width;textFormat:Text.PlainText;elide:Text.ElideRight
            visible:panel.mediaPanel?!panel.style.hidePanelTitle:panel.indicator || panel.modal || panel.style.showHeading || panel.entry.family==="quick-settings"
            height:visible?Math.min(implicitHeight,panel.modal && !panel.expanded?parent.height:parent.height*.4):0
            text:panel.title+(panel.entry.family==="quick-settings" && panel.audio?" · "+panel.audio.volume+"%":"")
            font.pixelSize:(panel.style.labelSize || 20)*panel.unit;font.bold:panel.style.labelBold ?? true
            color:panel.style.labelColor || panelPalette.text
        }
        Text {
            id:summary;y:heading.y+heading.height;width:parent.width;wrapMode:Text.Wrap;elide:Text.ElideRight;textFormat:Text.PlainText
            visible:!!text && (!panel.modal || panel.expanded)
            height:visible?Math.min(font.pixelSize*2.5,parent.height*(panel.indicator ? .42 : .34)):0
            font.pixelSize:(panel.style.bodySize || 16)*panel.unit;color:panel.style.bodyColor || panelPalette.muted
            text:panel.feedback || (panel.mediaPanel?panel.detailsText:"")
        }
        Rectangle {
            id:meter;y:summary.y+summary.height;width:parent.width;visible:panel.progress>=0;height:visible?5*panel.unit:0
            color:panelPalette.selected
            Rectangle {height:parent.height;width:parent.width*Math.min(1,Math.max(0,panel.progress));color:panel.style.focusColor || panelPalette.focus}
        }
        GridView {
            id:buttons;y:panel.style.panelActionsFirst?0:meter.y+meter.height;width:parent.width;height:Math.max(0,parent.height-heading.height-summary.height-meter.height)
            clip:true;visible:!panel.modal || panel.expanded;interactive:false
            model:panel.controls;currentIndex:panel.selected
            flow:panel.vertical || panel.grid?GridView.FlowLeftToRight:GridView.FlowTopToBottom
            readonly property int lanes:Math.max(1,Math.min(panel.columns,panel.style.layout?.visibleColumns || panel.columns,
                Math.max(1,Math.floor(width/(110*panel.unit)))))
            cellWidth:Math.max(1,width/lanes)
            cellHeight:panel.vertical || panel.grid?Math.max(40*panel.unit,height/Math.max(1,panel.style.layout?.rows || 1)):Math.max(1,height)
            onCurrentIndexChanged:if(currentIndex>=0)positionViewAtIndex(currentIndex,GridView.Contain)
            delegate:Rectangle {
                required property string modelData
                required property int index
                readonly property string mark:panel.checkState(modelData)
                readonly property bool cursor:(panel.highlighted || panel.engaged) && index===panel.selected
                readonly property var tokens:ComponentStates.resolve(panel.style,[cursor?"focused":"",mark,
                    pointerHover.hovered?"hovered":"",panel.requested===modelData?(panel.pending?"pending":panel.failed?"error":panel.confirmed?"succeeded":""):""])
                HoverHandler {id:pointerHover}
                width:Math.max(1,buttons.cellWidth-panel.gap);height:Math.max(1,buttons.cellHeight-panel.gap)
                radius:panel.filtering && panel.style.filterStyle==="tabs"?0:Math.min(height/2,panel.radius)
                color:tokens.surfaceColor && tokens.surfaceColor!==panel.style.surfaceColor?tokens.surfaceColor:cursor || mark?panelPalette.selected:panelPalette.surface
                border.width:cursor?Math.max(2,tokens.focusWidth || 2):pointerHover.hovered?1:0;border.color:tokens.focusColor || panelPalette.selectedFocus
                Accessible.role:Accessible.Button;Accessible.name:label.text
                Accessible.description:mark==="indeterminate"?qsTr("Mixed selection"):mark==="active"?qsTr("Current"):panel.feedback
                Accessible.checkable:panel.filtering || modelData==="mute";Accessible.checked:mark==="checked"
                Accessible.onPressAction:panel.invoke(index)
                Text {
                    id:label;anchors.centerIn:parent;width:parent.width-8;textFormat:Text.PlainText
                    horizontalAlignment:Text.AlignHCenter;elide:Text.ElideRight
                    text:(panel.cycle?qsTr("Next · "):"")+(parent.mark==="checked" || parent.mark==="active"?"✓ ":parent.mark?"− ":"")+(panel.labels[parent.modelData] || panel.inputs.find(row=>"input:"+row.number===parent.modelData)?.name || panel.host.headerPageButton(parent.modelData)?.name || "")
                    font.pixelSize:(panel.style.labelSize || 16)*panel.unit
                    color:parent.tokens.labelColor || (parent.cursor || parent.mark?panelPalette.selectedText:panelPalette.text)
                }
                MouseArea {anchors.fill:parent;enabled:!panel.passive;onClicked:{panel.engage();panel.invoke(index)}}
            }
        }
    }
}
