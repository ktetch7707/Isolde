import QtQuick

Item {
    id:root
    required property var controller
    required property var dispatcher
    required property var options
    property string originId:""
    property var style:({})
    property var appearance:({})
    SurfacePalette {id:widgetTheme;appearance:root.appearance}
    property var provider:null
    property bool engaged:false
    property bool readOnly:false
    property int selectedIndex:-1
    property string selectedChannelId:""
    readonly property string variant:style.guideVariant || "mini"
    readonly property bool timelineVariant:variant==="timeline"
    readonly property bool timelineOpen:timeline.item !== null && timeline.item.open
    readonly property bool horizontal:variant==="on-now" || style.libraryLayout==="row"
    readonly property var rows:buildRows()
    readonly property real labelSize:(style.labelSize || options.labelSize)*(appearance.typographyScale || 1)
    readonly property real roundness:style.radius===undefined?options.radius:style.radius
    readonly property bool sourceBadges:style.guideSourceBadges===undefined?options.sourceBadges:style.guideSourceBadges
    signal engage()
    function buildRows(){
        if(!controller)return []
        const ids=(style.guideChannels || "").split(",").map(s=>s.trim()).filter(s=>s)
        let result=controller.compactRows.filter(c=>(!ids.length || ids.indexOf(c.id)>=0) && (!style.guideGroup || (c.groups || []).indexOf(style.guideGroup)>=0)
            && (style.guideFilter!=="favorites" && variant!=="favorites" || c.favorite) && (style.guideFilter!=="local" || !c.owner) && (style.guideFilter!=="connected" || !!c.owner))
        if(variant==="upcoming")result=result.filter(c=>(c.upcoming || []).length).map(c=>Object.assign({},c,{current:c.upcoming[0],future:true}))
        if(variant==="now-playing" || variant==="on-now")result=result.filter(c=>!!c.current.title)
        return result.slice(0,variant==="preview"?1:Math.min(5,style.libraryLimit || 5))
    }
    function activate(index){if(readOnly || !dispatcher)return;select(index);if(rows[index].future)openGuide();else dispatcher.dispatch({type:"tune-channel",channelId:rows[index].id},originId)}
    onRowsChanged:if(selectedChannelId){const at=rows.findIndex(c=>c.id===selectedChannelId);selectedIndex=at>=0?at:-1;if(at<0)selectedChannelId=""}
    function select(index){selectedIndex=index;selectedChannelId=rows[index]?rows[index].id:""}
    function progressFor(current){const duration=current.endUtc-current.startUtc;const elapsed=current.clockUtc===undefined?current.offsetSeconds:current.clockUtc-current.startUtc;return Number.isFinite(duration) && duration>0 && Number.isFinite(elapsed)?Math.max(0,Math.min(1,elapsed/duration)):0}
    function programLabel(current){return current.title?(current.title+(current.status==="unavailable"?" · Unavailable":"")):((current.launchKind==="kodi_pvr" || current.launchKind==="guide_stream")?"No listings · Watch live":"No available scheduled program")}
    // Enter the authored schedule in place so the page retains its layout and focus origin.
    function openGuide(surface){
        if(readOnly || !dispatcher)return
        if(timelineVariant && !surface){
            if(timeline.item)timeline.item.showFocused(originId,style,selectedChannelId)
            return
        }
        const action={type:"open-guide",presentation:Object.assign({},style,surface?{guideSurface:surface}:{})}
        if(selectedChannelId)action.focusChannelId=selectedChannelId
        dispatcher.dispatch(action,originId)
    }
    function handleCommand(command){
        if(readOnly)return false
        if(timelineOpen){
            timeline.item.handleCommand(command)
            return timeline.item.open
        }
        if(command===inputManager.back)return false
        if(command===inputManager.menu){openGuide("overlay");return true}
        if(command===inputManager.navigateUp){if(selectedIndex<0)return false;select(selectedIndex-1);return true}
        if(command===inputManager.navigateDown){if(selectedIndex+1<rows.length)select(selectedIndex+1);return true}
        if(horizontal && (command===inputManager.navigateLeft || command===inputManager.navigateRight)){const index=selectedIndex+(command===inputManager.navigateLeft?-1:1);if(index<0 || index>=rows.length)return false;select(index);return true}
        if(command===inputManager.confirm){if(selectedIndex<0)openGuide();else activate(selectedIndex);return true}
        return false
    }
    Rectangle {anchors.fill:parent;color:root.style.surfaceColor || widgetTheme.surface;opacity:root.style.surfaceOpacity===undefined?1:root.style.surfaceOpacity;radius:root.roundness}
    Flow {
        visible:!root.timelineOpen
        anchors.fill:parent;anchors.margins:root.labelSize/2;spacing:root.labelSize/3
        Rectangle {
            objectName:"guideWidgetHeader"
            width:parent.width;height:root.labelSize*2.4;color:widgetTheme.selected;radius:root.roundness
            Accessible.role:Accessible.Button
            Accessible.name:root.style.label || "TV Guide"
            Accessible.description:"Confirm opens the configured guide view. Menu opens the expanded overlay."
            Accessible.focusable:!root.readOnly
            Accessible.focused:root.visible && root.engaged && root.selectedIndex<0
            Accessible.onPressAction:{root.engage();root.select(-1);root.openGuide()}
            border.width:root.engaged && root.selectedIndex<0?(root.style.focusWidth || 2):0;border.color:widgetTheme.focus
            Text {anchors.fill:parent;anchors.margins:root.labelSize/3;verticalAlignment:Text.AlignVCenter;textFormat:Text.PlainText;text:root.style.label || "TV Guide";font.pixelSize:root.labelSize;color:widgetTheme.selectedText;elide:Text.ElideRight}
            MouseArea {anchors.fill:parent;onClicked:{root.engage();root.select(-1);root.openGuide()}}
        }
        Repeater {
            model:root.rows
            delegate:Rectangle {
                required property var modelData;required property int index
                readonly property var station:modelData.presentation || ({})
                readonly property var cardStyle:Object.assign({},root.style,station)
                readonly property real stationText:cardStyle.labelSize || root.labelSize
                objectName:"guideWidgetChannel-"+modelData.id
                width:root.horizontal?(parent.width-root.labelSize/3*(root.rows.length-1))/Math.max(1,root.rows.length):parent.width;height:Math.max(root.labelSize*2.2,(root.height-root.labelSize*3.5)/Math.max(1,root.horizontal?1:root.rows.length)-root.labelSize/3)
                Accessible.role:Accessible.Button
                Accessible.name:modelData.number+" · "+modelData.name
                Accessible.description:(modelData.sourceName || "")+" · "+root.programLabel(modelData.current)
                Accessible.focusable:!root.readOnly
                Accessible.focused:root.visible && root.engaged && root.selectedIndex===index
                Accessible.onPressAction:{root.engage();root.activate(index)}
                color:"transparent";radius:cardStyle.radius===undefined?root.roundness:cardStyle.radius;border.color:cardStyle.focusColor || widgetTheme.focus;border.width:root.engaged && root.selectedIndex===index?(cardStyle.focusWidth || 2):0
                Rectangle {z:-1;anchors.fill:parent;color:parent.cardStyle.surfaceColor || widgetTheme.surface;opacity:parent.cardStyle.surfaceOpacity===undefined?1:parent.cardStyle.surfaceOpacity;radius:parent.radius}
                readonly property var art:root.style.guideArtSource==="station" && modelData.logo?{source:root.controller.stationLogo(modelData.logo)}:root.style.guideArtSource!=="none" && root.style.guideArtSource!=="station" && root.provider && !root.readOnly && root.style.artHeight!==0 && (root.variant==="preview" || root.horizontal) && ["movie","episode","musicvideo","song"].indexOf(modelData.current.mediaType)>=0?root.provider.artwork(modelData.current.mediaType,modelData.current.mediaId):null
                Image {objectName:"guideWidgetArt-"+modelData.id;anchors.fill:parent;source:parent.art?parent.art.source:"";fillMode:parent.cardStyle.artFit==="contain"?Image.PreserveAspectFit:Image.PreserveAspectCrop;opacity:parent.cardStyle.surfaceOpacity===undefined?1:parent.cardStyle.surfaceOpacity;asynchronous:true}
                Rectangle {anchors.bottom:parent.bottom;width:parent.width;height:Math.min(parent.height,channelLabel.height+channelLabel.anchors.margins*2);visible:!!parent.art;color:root.style.labelSurfaceColor || widgetTheme.surface;opacity:root.style.panelOpacity===undefined?1:root.style.panelOpacity;radius:root.roundness}
                Item {
                    id:channelLabel;objectName:"guideWidgetLabel-"+modelData.id
                    readonly property var lines:[modelData.number+" · "+modelData.name+(root.sourceBadges && modelData.sourceName?" · "+modelData.sourceName:""),root.programLabel(modelData.current)].concat(root.variant==="guide" && (modelData.upcoming || []).length?["Next: "+modelData.upcoming[0].title]:[])
                    readonly property string text:lines.join("\n")
                    anchors.bottom:parent.bottom;anchors.left:parent.left;anchors.margins:parent.cardStyle.cardGap===undefined?root.labelSize/3:parent.cardStyle.cardGap
                    width:Math.max(0,parent.width-anchors.margins*2);height:Math.max(0,Math.min(parent.height-anchors.margins*2,labelLines.implicitHeight));clip:true;visible:parent.cardStyle.labelPosition!=="hidden"
                    Column {id:labelLines;width:parent.width
                        Repeater {model:channelLabel.lines
                            Text {required property string modelData;required property int index;objectName:"guideWidgetLabelLine-"+channelLabel.parent.modelData.id+"-"+index;width:labelLines.width;textFormat:Text.PlainText;color:channelLabel.parent.cardStyle.labelColor || root.appearance.labelColor || widgetTheme.text;font.pixelSize:channelLabel.parent.stationText;elide:Text.ElideRight;text:modelData}
                        }
                    }
                }
                Rectangle {anchors.left:parent.left;anchors.bottom:parent.bottom;height:Math.max(2,root.labelSize/7);width:parent.width*root.progressFor(modelData.current);color:widgetTheme.focus}
                Rectangle {objectName:"guideWidgetFocus-"+modelData.id;z:2;anchors.fill:parent;color:"transparent";radius:parent.radius;border.color:parent.border.color;border.width:parent.border.width}
                MouseArea {anchors.fill:parent;onClicked:{root.engage();root.activate(index)}}
            }
        }
        Text {visible:!root.rows.length;width:parent.width;wrapMode:Text.WordWrap;textFormat:Text.PlainText;text:root.controller && root.controller.errorString?root.controller.errorString:"Open TV Guide to add a channel or source.";color:widgetTheme.muted;font.pixelSize:root.labelSize}
    }
    Loader {
        id:timeline
        anchors.fill:parent
        active:root.timelineVariant && !root.readOnly
        sourceComponent:GuideView {
            objectName:"embeddedGuideView"
            embedded:true
            controller:root.controller
            dispatcher:root.dispatcher
            options:root.options
            appearance:root.appearance
            groupMedia:typeof kodiMedia!=="undefined"?kodiMedia:null
            colorSettings:typeof homeLayout!=="undefined"?homeLayout.studioOptions.colorPicker:({})
        }
    }
    // Stop the shared guide-window queries when navigation leaves this component.
    onEngagedChanged:if(!engaged && timeline.item && timeline.item.open)timeline.item.close()
    onVisibleChanged:if(!visible && timeline.item && timeline.item.open)timeline.item.close()
}
