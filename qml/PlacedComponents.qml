import QtQuick

Item {
    id:surface
    property bool sectionLabel:false
    required property var items
    required property var metrics
    required property var host
    property real unit:1
    property var catalog:host.authoredItems || host.items || []
    // Proposal replicas render real components without becoming live focus,
    // geometry or provider clients in the underlying page.
    property bool previewOverlay:false
    property bool runtimeFocusEnabled:true
    property string runtimeFocusId:host.focusedItemId || ""
    property var shelfStyle:null
    property string editorSelectionId:host.editSelection || ""
    signal activated(var item)
    signal focused(var card)
    Repeater {
        model:surface.metrics.valid===false ? []:surface.items
        delegate:Item {
            id:node
            required property var modelData
            Accessible.ignored:!node.group && !node.library && !node.semantic
            Accessible.role:Accessible.Button
            Accessible.name:(modelData.item.accessibility || {}).name || modelData.item.name || "Component"
            Accessible.description:(modelData.item.accessibility || {}).hint || modelData.item.unavailableReason || ""
            readonly property bool apps:!!modelData.item.appCollection
            readonly property bool buttons:modelData.item.family==="carousel" && !surface.host.editMode
            readonly property bool pageMenu:modelData.item.family==="page-menu"
            readonly property bool pagePanel:modelData.item.family==="page-panel"
            readonly property bool sources:modelData.item.family==="detected-sources" || modelData.item.family==="source-notice"
            readonly property bool semantic:["action-bar","filter-bar","featured-panel","details-panel","dialog","drawer",
                "search-results","quick-settings","device-controls","adaptive-container","status-indicator"].includes(modelData.item.family)
            readonly property bool group:modelData.item.componentType==="container" && !apps && !pageMenu && !pagePanel && !sources && !semantic
            readonly property bool library:modelData.item.componentType==="library"
            readonly property bool ambientMedia:["slideshow","looping-video"].includes(modelData.item.family)
            readonly property bool selected:surface.host.editMode ? surface.editorSelectionId===modelData.item.id : surface.runtimeFocusEnabled && !surface.host.recoveryFocused && surface.runtimeFocusId===modelData.item.id
            // A focus stop must stay visible when authors allow overlapping placements.
            z: selected && !surface.host.editMode ? 1 : 0
            readonly property var baseStyle:surface.shelfStyle?Object.assign({},surface.shelfStyle,modelData.item.presentation || {}):modelData.item.presentation || ({})
            readonly property var stateTokens:["normal",node.selected?"focused":"",
                surface.host.activeMediaWidgetId===modelData.item.id && ["dialog","drawer"].includes(modelData.item.family)?"open":"",
                modelData.item.designState || (modelData.item.unavailableReason?"unavailable":"")].filter(Boolean)
            readonly property var style:{
                const result=Object.assign({},baseStyle,(baseStyle.states || {}).normal || {})
                for(const token of stateTokens)Object.assign(result,(baseStyle.states || {})[token] || {})
                const composed=stateTokens.slice(1).join("+")
                if(composed)Object.assign(result,(baseStyle.states || {})[composed] || {})
                return result
            }
            readonly property var bound:surface.host.boundContext?surface.host.boundContext(modelData.item):({})
            readonly property var boundItem:(bound.focusedItem || bound.selectedItem || {}).item || null
            readonly property var boundData:bound.focusedItem || bound.selectedItem || ({})
            // Resolve the selected media or the component action through the shared dispatcher.
            function activateSemantic(){
                if(modelData.item.family==="filter-bar"){
                    const target=(modelData.item.bindings || {}).appliedFilters || ""
                    const first=Array.isArray(target)?target[0]:target
                    const current=first && surface.host.componentFilters?surface.host.componentFilters[first] || {}:{}
                    const views=["all","recent","favorites"],index=Math.max(0,views.indexOf(current.libraryView || "all"))
                    if(surface.host.applyComponentFilter)surface.host.applyComponentFilter(modelData.item,views[(index+1)%views.length])
                    return
                }
                if(node.boundItem && node.boundItem.mediaType && node.boundItem.mediaId){
                    const mediaKind=node.boundItem.mediaType
                    const action={schemaVersion:1,type:node.boundItem.resume && node.boundItem.resume.position>0?"media.resume":"media.play",
                        mediaKind:mediaKind==="song"?"song":mediaKind,mediaId:node.boundItem.mediaId,
                        viewGeneration:node.boundData.viewGeneration || ""}
                    surface.host.actionActivated(action,node.modelData.item.id)
                    return
                }
                surface.activated(node.modelData.item)
            }
            // Dialogs and drawers consume D-pad input until Back releases their focus scope.
            function handleCommand(command){
                if(["dialog","drawer"].includes(modelData.item.family)){
                    if(command===inputManager.back)return false
                    if(command===inputManager.confirm){activateSemantic();return true}
                    return true
                }
                return false
            }
            // Report whether this surface owns a nested remote interaction scope.
            function canEngage(){return ["dialog","drawer"].includes(modelData.item.family)}
            // Registration itself is the engagement step for overlays.
            function engage(){}
            readonly property var layout:{
                const base=style.layout || ({}),rule=style.responsive
                if(!rule || modelData.item.family!=="adaptive-container")return base
                const narrow=width<(rule.minimumWidth || 180)*surface.unit ||
                    height<(rule.minimumHeight || 72)*surface.unit ||
                    width/Math.max(1,height)<(rule.aspect || 1)
                if(!narrow)return base
                if(rule.policy==="stack")return Object.assign({},base,{mode:"column",columns:1,rows:Math.max(1,node.childEntries.length),visibleColumns:1})
                if(rule.policy==="wrap")return Object.assign({},base,{mode:"grid",columns:Math.max(1,Math.min(base.columns || 3,2)),rows:Math.max(1,Math.ceil(node.childEntries.length/2))})
                if(rule.policy==="scroll")return Object.assign({},base,{mode:"row",columns:Math.max(1,node.childEntries.length),rows:1,visibleColumns:1})
                return Object.assign({},base,{mode:"grid",columns:Math.max(1,base.columns || 3),rows:Math.max(1,base.rows || 2),padding:Math.min(base.padding || 8,4)})
            }
            readonly property real padding:(layout.padding || 0)*surface.unit
            readonly property real headingHeight:style.showHeading?(style.headingSize || 24)*surface.unit*(modelData.item.unavailableReason?2.6:1.5):0
            readonly property var localMetrics: {
                const columns=layout.columns || 1,rows=layout.rows || 1,gap=(layout.gap || 0)*surface.unit
                const w=width-2*padding,h=height-2*padding-headingHeight,visibleColumns=layout.visibleColumns || columns
                const valid=w>(visibleColumns-1)*gap && h>(rows-1)*gap
                return {columns:columns,rows:rows,gap:gap,margin:0,cellW:valid?(w-(visibleColumns-1)*gap)/visibleColumns:0,cellH:valid?(h-(rows-1)*gap)/rows:0,valid:valid}
            }
            readonly property var childEntries:surface.catalog.filter(i=>(i.parentId || "")===modelData.item.id && !!i.placement).map(i=>({item:i,placement:i.placement}))
            visible:surface.previewOverlay || !surface.host.editMode || (surface.host.suppressedComponentIds || []).indexOf(modelData.item.id)<0
            objectName:"placed-"+modelData.item.id
            x:surface.metrics.margin+modelData.placement.x*(surface.metrics.cellW+surface.metrics.gap)
            y:surface.metrics.margin+modelData.placement.y*(surface.metrics.cellH+surface.metrics.gap)
            width:surface.metrics.cellW*modelData.placement.width+surface.metrics.gap*(modelData.placement.width-1)
            height:surface.metrics.cellH*modelData.placement.height+surface.metrics.gap*(modelData.placement.height-1)
            Item {
            anchors.fill:parent
            opacity:node.modelData.item.opacity===undefined?1:node.modelData.item.opacity
            HomeCard {
                id:card
                objectName:"placedCard-"+node.modelData.item.id
                visible:!node.ambientMedia && !node.group && !node.library && !node.apps && !node.pageMenu && !node.pagePanel && !node.sources && !node.semantic
                anchors.fill:parent;item:modelData.item;appearance:surface.host.appearance;unit:surface.unit
                artworkResolver:surface.host.artworkResolver;artworkMotionAllowed:surface.host.artworkMotionAllowed!==false && !surface.host.editMode && !surface.host.freezeData
                selectMode:surface.host.selectMode;selectTrigger:surface.host.selectTrigger
                selectAction:surface.host.selectAction;selectionColor:surface.host.selectionColor
                selected:node.selected
                outsideColor:surface.host.backgroundEnd
                onSelectedChanged:if(selected && !surface.host.editMode)surface.focused(node)
                onActivated:surface.activated(modelData.item)
            }
            Component.onCompleted:if(node.semantic && ["dialog","drawer"].includes(modelData.item.family) && surface.host.registerMediaWidget)
                surface.host.registerMediaWidget(modelData.item.id,node,false)
            Component.onDestruction:if(node.semantic && ["dialog","drawer"].includes(modelData.item.family) && surface.host.registerMediaWidget)
                surface.host.registerMediaWidget(modelData.item.id,node,true)
            Loader {
                anchors.fill:parent;active:node.ambientMedia
                sourceComponent:AmbientMediaWidget {
                    family:node.modelData.item.family
                    style:node.style
                    artworkResolver:surface.host.artworkResolver
                    appearance:surface.host.appearance
                    editing:surface.host.editMode
                    playbackAllowed:surface.host.artworkMotionAllowed && !surface.host.editMode && !surface.host.freezeData
                }
            }
            Rectangle {
                id:groupSurface
                anchors.fill:parent;visible:node.group;radius:node.style.shape==="rectangle"?0:node.style.shape==="pill"?Math.min(width,height)/2:Math.min((node.style.radius || 0)*surface.unit,width/2,height/2)
                readonly property color ink:node.style.surfaceColor || surface.host.appearance.surfaceColor || surface.host.backgroundEnd
                color:Qt.rgba(ink.r,ink.g,ink.b,node.style.surfaceOpacity===undefined?1:node.style.surfaceOpacity)
                gradient:node.style.fillMode==="gradient"?groupGradient:null
                Gradient {id:groupGradient;orientation:node.style.fillDirection==="horizontal"?Gradient.Horizontal:Gradient.Vertical
                    GradientStop {position:0;color:groupSurface.color}
                    GradientStop {position:1;color:{const ink=Qt.darker(node.style.fillEndColor || groupSurface.ink,1);return Qt.rgba(ink.r,ink.g,ink.b,node.style.surfaceOpacity===undefined?1:node.style.surfaceOpacity)}}
                }
                ArtworkImage {anchors.fill:parent;source:node.modelData.item.logoSource || "";crop:node.style.imageCrop || null;radius:parent.radius;fit:node.style.artFit || "cover";focalX:node.style.artFocalX===undefined?.5:node.style.artFocalX;focalY:node.style.artFocalY===undefined?.5:node.style.artFocalY;zoom:node.style.artZoom || 1}
                readonly property bool selected:node.selected
                border.width:(selected?Math.max(2,node.style.focusWidth===undefined?3:node.style.focusWidth):node.style.borderWidth || 0)*surface.unit
                border.color:selected?node.style.focusColor || surface.host.appearance.focusColor || surface.host.appearance.textColor || "transparent":node.style.borderColor || surface.host.appearance.borderColor || "transparent"
            }
            Text {
                visible:(node.group || node.apps) && !!node.style.showHeading;x:node.padding;y:node.padding;width:parent.width-2*node.padding;height:node.headingHeight
                text:(node.style.visibleLabel===undefined?node.modelData.item.name || "":node.style.visibleLabel)+(node.modelData.item.unavailableReason?"\n"+node.modelData.item.unavailableReason:"");textFormat:Text.PlainText;elide:Text.ElideRight;maximumLineCount:2;wrapMode:Text.Wrap
                color:node.style.headingColor || node.style.labelColor || surface.host.appearance.headingColor || surface.host.appearance.textColor || "transparent";font.pixelSize:(node.style.headingSize || 24)*surface.unit
                font.bold:!!node.style.headingBold; font.family:surface.host.appearance.fontFamily || "DejaVu Sans"
            }
            MouseArea {anchors.fill:parent;enabled:node.group;onClicked:surface.activated(node.modelData.item)}
            Rectangle {
                objectName:"semantic-"+modelData.item.family
                anchors.fill:parent;visible:node.semantic;radius:node.style.radius || 12
                color:node.style.surfaceColor || surface.host.appearance.surfaceColor || "#202126"
                border.width:node.selected?3:(node.style.borderWidth || 1)
                border.color:node.selected?(node.style.focusColor || surface.host.appearance.focusColor):node.style.borderColor || "#665b6d"
                Column {
                    anchors.fill:parent;anchors.margins:14*surface.unit;spacing:8*surface.unit
                    Text {
                        width:parent.width;elide:Text.ElideRight;textFormat:Text.PlainText
                        text:node.modelData.item.name || node.modelData.item.family
                        color:node.style.labelColor || surface.host.appearance.textColor;font.pixelSize:Math.round((node.style.labelSize || 22)*surface.unit);font.weight:Font.DemiBold
                    }
                    Text {
                        width:parent.width;wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight;textFormat:Text.PlainText
                        text:node.boundItem?(node.boundItem.title || node.boundItem.label || node.boundItem.name || qsTr("Selected item")):
                            node.modelData.item.family==="status-indicator"?qsTr("Status available from the connected adapter"):
                            node.modelData.item.family==="filter-bar"?qsTr("All · Recent · Favorites"):node.modelData.item.name
                        color:node.style.bodyColor || surface.host.appearance.mutedColor || surface.host.appearance.textColor
                        font.pixelSize:Math.round((node.style.bodySize || 16)*surface.unit)
                    }
                    Repeater {
                        model:node.childEntries
                        delegate:Rectangle {
                            required property var modelData
                            width:parent.width;height:38*surface.unit;radius:8*surface.unit
                            color:surface.host.appearance.selectedColor || "#494050"
                            Text {
                                anchors.fill:parent;anchors.margins:8*surface.unit;verticalAlignment:Text.AlignVCenter
                                text:modelData.item.name || "Action";elide:Text.ElideRight;color:surface.host.appearance.selectedText || surface.host.appearance.textColor
                                font.pixelSize:15*surface.unit
                            }
                            MouseArea {anchors.fill:parent;onClicked:surface.activated(modelData.item)}
                        }
                    }
                    Rectangle {
                        visible:!!node.boundData.loading || node.modelData.item.family==="status-indicator"
                        width:parent.width;height:6*surface.unit;radius:height/2;color:surface.host.appearance.selectedColor
                        Rectangle {
                            width:Math.max(parent.radius*2,parent.width*Math.max(0,Math.min(1,node.modelData.item.presentation.progress || node.boundItem && node.boundItem.progress || 0)))
                            height:parent.height;radius:parent.radius;color:surface.host.appearance.focusColor
                            opacity:node.boundData.loading && !(node.modelData.item.presentation || {}).progress?0.35:1
                        }
                    }
                    Text {
                        width:parent.width;wrapMode:Text.WordWrap;visible:!!node.boundItem
                        text:node.boundItem?(node.boundItem.summary || node.boundItem.subtitle || node.boundItem.description || ""):""
                        color:surface.host.appearance.mutedColor || surface.host.appearance.textColor
                        font.pixelSize:Math.round(14*surface.unit);maximumLineCount:3;elide:Text.ElideRight
                    }
                }
                MouseArea {anchors.fill:parent;onClicked:node.activateSemantic()}
            }
            Text {
                anchors.centerIn:parent;width:Math.max(0,parent.width-2*node.padding);visible:node.group && !node.localMetrics.valid
                text:"Internal grid has no room. Increase the group size or reduce its spacing.";textFormat:Text.PlainText;wrapMode:Text.Wrap
                color:surface.host.appearance.textColor || "transparent";font.pixelSize:18*surface.unit
            }
            Flickable {
                id:viewport;x:node.padding;y:node.padding+node.headingHeight;width:parent.width-2*node.padding;height:parent.height-2*node.padding-node.headingHeight
                contentWidth:node.localMetrics.valid?node.localMetrics.columns*node.localMetrics.cellW+(node.localMetrics.columns-1)*node.localMetrics.gap:width
                contentHeight:height;visible:!node.buttons;clip:true;interactive:node.group && !surface.host.editMode;boundsBehavior:Flickable.StopAtBounds
                Loader {
                id:contents;width:viewport.contentWidth;height:viewport.height;active:!node.buttons
                function viewportRect(){const point=viewport.mapToItem(surface.host,0,0);return {x:point.x,y:point.y,width:viewport.width,height:viewport.height}}
                function revealPlacement(p){const start=p.x*(node.localMetrics.cellW+node.localMetrics.gap),end=start+p.width*node.localMetrics.cellW+(p.width-1)*node.localMetrics.gap;if(start<viewport.contentX)viewport.contentX=start;else if(end>viewport.contentX+viewport.width)viewport.contentX=Math.min(viewport.contentWidth-viewport.width,end-viewport.width)}
                function editorViewport(){return {x:viewport.contentX,y:viewport.contentY}}
                function restoreEditorViewport(state){viewport.cancelFlick();viewport.contentX=state.x;viewport.contentY=state.y}
                Component.onCompleted:if(node.group)setSource(Qt.resolvedUrl("PlacedComponents.qml"),{
                    items:Qt.binding(()=>node.childEntries),metrics:Qt.binding(()=>node.localMetrics),host:surface.host,
                    unit:Qt.binding(()=>surface.unit),catalog:Qt.binding(()=>surface.catalog),previewOverlay:surface.previewOverlay,
                    shelfStyle:Qt.binding(()=>node.modelData.item.family==="carousel"?node.style:null),
                    editorSelectionId:Qt.binding(()=>surface.editorSelectionId),runtimeFocusEnabled:Qt.binding(()=>surface.runtimeFocusEnabled),
                    runtimeFocusId:Qt.binding(()=>surface.runtimeFocusId)
                })
                onLoaded:if(!surface.previewOverlay && surface.host.registerGroupSurface)surface.host.registerGroupSurface(node.modelData.item.id,contents,false)
                Component.onDestruction:if(!surface.previewOverlay && node.group && surface.host.registerGroupSurface)surface.host.registerGroupSurface(node.modelData.item.id,contents,true)
                }
            }
            Connections {
                target:contents.item
                function onActivated(item){surface.activated(item)}
                function onFocused(card){if(card && card.modelData)contents.revealPlacement(card.modelData.placement);surface.focused(card)}
            }
            Loader {
                id:appsLoader;x:node.padding;y:node.padding+node.headingHeight;width:parent.width-2*node.padding;height:parent.height-2*node.padding-node.headingHeight;active:node.apps || node.buttons
                sourceComponent:PageAppCarousel {
                    folderName:node.modelData.item.name || ""
                    buttonItems:node.buttons?node.childEntries.filter(e=>!e.item.hidden).sort((a,b)=>a.placement.y-b.placement.y || a.placement.x-b.placement.x).map(e=>e.item):null
                    registry:surface.host.appProvider;collection:node.modelData.item.appCollection || ({mode:"selected",ids:[]});originId:node.modelData.item.id;globalGalleryRoute:!node.buttons;style:node.buttons?Object.assign({moreLabel:qsTr("More buttons"),galleryTitle:node.modelData.item.name},node.style):node.style;appearance:surface.host.appearance;unit:surface.unit
                    galleryAppearance:surface.host.shellAppsAppearance || surface.host.appearance
                    readOnly:surface.host.editMode || (surface.host.previewOnly && !node.buttons)
                    quietPreview:surface.host.setupPreview
                    engaged:surface.host.activeMediaWidgetId===node.modelData.item.id;highlighted:node.selected
                    onEngage:if(!readOnly)surface.host.engageMediaWidget(node.modelData.item.id)
                    onLaunch:action=>{if(surface.host.rememberAppFocus)surface.host.rememberAppFocus(node.modelData.item.id,focusState());surface.host.actionActivated(action,node.modelData.item.id)}
                    onAllAppsRequested:origin=>{if(surface.host.rememberAppFocus)surface.host.rememberAppFocus(node.modelData.item.id,focusState());surface.host.allAppsRequested(origin)}
                }
                onLoaded:if(!surface.previewOverlay)surface.host.registerMediaWidget(node.modelData.item.id,item,false)
                Component.onDestruction:if(!surface.previewOverlay && (node.apps || node.buttons) && surface.host)surface.host.registerMediaWidget(node.modelData.item.id,item,true)
            }
            Loader {
                id:menuLoader;anchors.fill:parent;active:node.pageMenu
                sourceComponent:PageMenuWidget {
                    pages:surface.host.menuPages;activeId:surface.host.menuActiveId
                    style:node.style
                    appearance:surface.host.appearance;unit:surface.unit
                    readOnly:surface.host.editMode || surface.host.previewOnly
                    engaged:surface.host.activeMediaWidgetId===node.modelData.item.id;highlighted:node.selected
                    onEngage:if(!readOnly)surface.host.engageMediaWidget(node.modelData.item.id)
                    onLaunch:action=>surface.host.actionActivated(action,node.modelData.item.id)
                }
                onLoaded:if(!surface.previewOverlay)surface.host.registerMediaWidget(node.modelData.item.id,item,false)
                Component.onDestruction:if(!surface.previewOverlay && node.pageMenu && surface.host)surface.host.registerMediaWidget(node.modelData.item.id,item,true)
            }
            Loader {
                id:panelLoader
                anchors.fill:parent
                active:node.pagePanel && !surface.previewOverlay && !surface.host.embeddedPage
                sourceComponent:Item {
                    id:panel
                    clip:true
                    property string overridePageId:""
                    readonly property string selectedPage:overridePageId || node.style.panelPageId || ""
                    readonly property var resolver:surface.host.artworkResolver
                    readonly property var model:selectedPage && selectedPage!==surface.host.menuActiveId &&
                        resolver && resolver.pageAllowed(selectedPage) ? resolver.pageModel(selectedPage) : null
                    // Only a permitted page on the active profile can be shown in this panel.
                    function showPage(id) {
                        if(!id || id===surface.host.menuActiveId || !resolver || !resolver.pageAllowed(id)
                                || !resolver.pageModel(id))return false
                        overridePageId=id
                        return true
                    }
                    // A blank panel only offers its Studio placeholder.
                    function canEngage(){return !!content.item && !surface.host.editMode}
                    // The host owns entry and exit focus; the embedded renderer owns focus within the panel.
                    function engage(){}
                    function handleCommand(command){
                        if(!content.item)return false
                        if(command===inputManager.back && !content.item.widgetActive && !content.item.groupActive)return false
                        content.item.handleCommand(command)
                        return true
                    }
                    // Preserve the exact embedded focus when the shell opens a detail or app surface.
                    function restoreFocusState(state){if(content.item)content.item.restoreFocus(state)}
                    Loader {
                        id:content
                        anchors.fill:parent
                        active:!!panel.model
                        Component.onCompleted:setSource(Qt.resolvedUrl("HomeScreen.qml"),{
                            objectName:"embeddedPage-"+node.modelData.item.id,
                            embeddedPage:true,
                            items:Qt.binding(()=>panel.model?panel.model.items:[]),
                            sections:Qt.binding(()=>panel.model?panel.model.sections:[]),
                            composition:Qt.binding(()=>panel.model?panel.model.composition:({})),
                            grid:Qt.binding(()=>panel.model?panel.model.grid:({})),
                            placements:Qt.binding(()=>panel.model?panel.model.placements:[]),
                            appearance:Qt.binding(()=>panel.model?panel.model.appearance:({})),
                            brandVisible:Qt.binding(()=>panel.model?panel.model.brandVisible:false),
                            hasContextualSources:false,
                            backgroundStart:Qt.binding(()=>panel.model?panel.model.backgroundStart:surface.host.backgroundStart),
                            backgroundEnd:Qt.binding(()=>panel.model?panel.model.backgroundEnd:surface.host.backgroundEnd),
                            tileRoundness:Qt.binding(()=>panel.model?panel.model.tileRoundness:surface.host.tileRoundness),
                            artworkMotionAllowed:Qt.binding(()=>surface.host.artworkMotionAllowed),
                            wallpaperSource:Qt.binding(()=>panel.model?panel.model.wallpaperSource:""),
                            artworkResolver:Qt.binding(()=>panel.resolver),
                            libraryProvider:Qt.binding(()=>surface.host.libraryProvider),
                            internetAvailable:Qt.binding(()=>surface.host.internetAvailable),
                            localNetworkAvailable:Qt.binding(()=>surface.host.localNetworkAvailable),
                            previewOnly:Qt.binding(()=>surface.host.editMode || surface.host.previewOnly),
                            pageKey:Qt.binding(()=>surface.host.pageKey+"."+node.modelData.item.id+"."+panel.selectedPage)
                        })
                    }
                    Connections {
                        target:content.item
                        // Forward the real action using the panel as the shell's return destination.
                        function onActionActivated(action, origin){
                            if(surface.host.editMode)return
                            surface.host.rememberAppFocus(node.modelData.item.id,origin)
                            surface.host.actionActivated(action,node.modelData.item.id)
                        }
                        function onAllAppsRequested(origin){
                            if(surface.host.editMode)return
                            surface.host.rememberAppFocus(node.modelData.item.id,origin)
                            surface.host.allAppsRequested(node.modelData.item.id)
                        }
                        function onSearchRequested(){
                            if(surface.host.editMode)return
                            surface.host.engageMediaWidget(node.modelData.item.id)
                            surface.host.searchRequested()
                        }
                        function onSettingsRequested(section){
                            if(surface.host.editMode)return
                            surface.host.engageMediaWidget(node.modelData.item.id)
                            surface.host.settingsRequested(section)
                        }
                    }
                    Text {
                        visible:!content.item;anchors.centerIn:parent;width:parent.width
                        text:qsTr("Choose a starting page in Edit component")
                        textFormat:Text.PlainText;wrapMode:Text.Wrap;horizontalAlignment:Text.AlignHCenter
                        color:surface.host.appearance.textColor;font.pixelSize:18*surface.unit
                    }
                    Rectangle {
                        anchors.fill:parent;color:"transparent";radius:node.style.radius || 0
                        border.width:node.selected?(node.style.focusWidth || 3)*surface.unit:0
                        border.color:surface.host.appearance.focusColor || "transparent"
                    }
                    MouseArea {anchors.fill:parent;enabled:surface.host.editMode || !content.item;onClicked:surface.activated(node.modelData.item)}
                }
                onLoaded:surface.host.registerMediaWidget(node.modelData.item.id,item,false)
                Component.onDestruction:if(node.pagePanel && item && surface.host)surface.host.registerMediaWidget(node.modelData.item.id,item,true)
            }
            Loader {
                id:sourcesLoader;anchors.fill:parent;active:node.sources
                sourceComponent:PageSourcesWidget {
                    provider:surface.previewOverlay?null:surface.host.sourceProvider
                    artworkSource:node.modelData.item.logoSource || ""
                    style:node.style;appearance:surface.host.appearance;unit:surface.unit
                    pageId:surface.host.menuActiveId;slotId:node.modelData.item.id;notice:node.modelData.item.family==="source-notice"
                    workflow:surface.host.sourceWorkflow || ({editing:surface.host.editMode})
                    readOnly:surface.host.editMode || surface.host.previewOnly
                    engaged:surface.host.activeMediaWidgetId===node.modelData.item.id;highlighted:node.selected
                    onEngage:if(!readOnly)surface.host.engageMediaWidget(node.modelData.item.id)
                    onLaunch:action=>{if(surface.host.rememberAppFocus)surface.host.rememberAppFocus(node.modelData.item.id,focusState());surface.host.actionActivated(action,node.modelData.item.id)}
                }
                onLoaded:if(!surface.previewOverlay)surface.host.registerMediaWidget(node.modelData.item.id,item,false)
                Component.onDestruction:if(!surface.previewOverlay && node.sources && surface.host)surface.host.registerMediaWidget(node.modelData.item.id,item,true)
            }
            Loader {
                id:media;anchors.fill:parent;active:node.library
                sourceComponent:PageLibraryWidget {
                    onAddMediaRequested:surface.host.addMediaFromShelf(originId)
                    provider:surface.previewOverlay?null:surface.host.libraryProvider;widgetKey:surface.host.pageKey+"."+node.modelData.item.id
                    originId:node.modelData.item.id
                    style:node.style;appearance:surface.host.appearance;unit:surface.unit
                    shelfName:node.modelData.item.name || "";sectionLabel:surface.sectionLabel
                    readOnly:surface.host.editMode || surface.host.previewOnly;frozen:surface.host.freezeData
                    samplePreview:surface.host.samplePreview;sampleItems:surface.host.sampleItems
                    setupPreview:surface.host.setupPreview
                    optionsInHeader:surface.host.visibleHeaderControls(surface.host.composition.headerControls || [])
                        .some(control=>surface.host.headerWidgetControls[control]?.libraryKind===node.style.libraryKind)
                highlighted:node.selected
                    engaged:surface.host.activeMediaWidgetId===node.modelData.item.id
                    onEngage:if(!readOnly)surface.host.engageMediaWidget(node.modelData.item.id)
                }
                onLoaded:if(!surface.previewOverlay)surface.host.registerMediaWidget(node.modelData.item.id,item,false)
                Component.onDestruction:{
                    if(!surface.previewOverlay && node.library && surface.host)surface.host.registerMediaWidget(node.modelData.item.id,item,true)
                    if(surface.host && surface.host.clearComponentContext)surface.host.clearComponentContext(node.modelData.item.id)
                }
            }
            Connections {
                target:media.item
                ignoreUnknownSignals:true
                function onContextChanged(item,context){
                    const hasConsumer=(surface.host.items || []).some(entry=>Object.values(entry.bindings || {}).includes(node.modelData.item.id))
                    if(hasConsumer && surface.host.updateComponentContext)
                        surface.host.updateComponentContext(node.modelData.item.id,item,context)
                }
            }
            }
            Rectangle {
                id:recoveryFocus
                objectName:"studioRecoveryFocus-"+node.modelData.item.id
                // Selection is editor state; never brighten the user's artwork.
                visible:surface.host.editMode && node.selected && ((node.modelData.item.opacity===undefined?1:node.modelData.item.opacity)<.35 || node.style.focusEnabled===false)
                readonly property var frame:!node.group && !node.library && !node.apps ? card.focusFrame : ({x:0,y:0,width:node.width,height:node.height,radius:groupSurface.radius,color:node.style.focusColor || surface.host.appearance.focusColor || surface.host.appearance.textColor || "transparent",lineWidth:Math.max(2,node.style.focusWidth===undefined?3:node.style.focusWidth)*surface.unit})
                x:frame.x;y:frame.y;width:frame.ellipse?Math.max(frame.width,frame.height):frame.width;height:frame.ellipse?width:frame.height;radius:frame.radius
                transform:Scale {xScale:recoveryFocus.frame.ellipse && recoveryFocus.width?recoveryFocus.frame.width/recoveryFocus.width:1;yScale:recoveryFocus.frame.ellipse && recoveryFocus.height?recoveryFocus.frame.height/recoveryFocus.height:1}
                color:"transparent";border.color:frame.color;border.width:frame.lineWidth
            }
        }
    }
}
