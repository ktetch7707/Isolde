import QtQuick
import QtQuick.Layouts
import "FocusNavigation.js" as FocusNavigation

Item {
    id: root
    required property var items
    property bool embeddedPage: false
    property string overlayOrigin:""
    readonly property var openOverlay:composed.widgets[composed.activeWidget]?.modal?composed.widgets[composed.activeWidget]:null
    // Eat pointer input outside a modal while the same panel owns remote focus.
    Rectangle {
        anchors.fill:parent;z:900;visible:!!root.openOverlay
        color:root.backgroundStart;opacity:0.76
        MouseArea {anchors.fill:parent;onClicked:if(root.openOverlay)root.openOverlay.closePanel()}
    }
    // Panel actions are local to the current host page and never navigate the shell.
    function routePanelAction(action) {
        const link = action && action.actions ? (action.actions.length === 1 ? action.actions[0] : null) : action
        if(link?.type==="open-overlay"){
            const target=composed.widgets[link.panelId]
            if(!editMode && !previewOnly && !freezeData && target?.modal && !openOverlay){
                overlayOrigin=focusedItemId
                composed.navigationFocused=false;recoveryFocused=false
                composed.activeWidget=link.panelId
            }
            return true
        }
        if (!link || link.type !== "show-page-in-panel") return false
        const panel = composed.widgets[link.panelId]
        if (!embeddedPage && panel && panel.showPage) panel.showPage(link.pageId)
        return true
    }
    // Profile-authored components are distinct from transient provider notices.
    property var authoredItems: items
    property var authoredSections: sections
    property bool editMode:false
    property bool artworkMotionAllowed:true
    property var artworkResolver:typeof homeLayout!=="undefined"?homeLayout:null
    property var headerDefaults:typeof homeLayout!=="undefined" && homeLayout?homeLayout.studioOptions.headerDefaults || {}:({})
    readonly property var referenceViewport:typeof homeLayout!=="undefined" && homeLayout?homeLayout.studioOptions.referenceViewport || {}:({})
    property string editHeaderSelection:""
    signal editHeaderSelected(string part)
    property var suppressedComponentIds:[]
    property string editSelection:""
    property var editTargets:({})
    property var groupSurfaces:({})
    function registerGroupSurface(id,surface,remove) {
        let groups=Object.assign({},groupSurfaces),entries=(groups[id] || []).filter(item=>item!==surface)
        if(!remove)entries.push(surface)
        if(entries.length)groups[id]=entries;else delete groups[id]
        groupSurfaces=groups
    }
    function groupSurface(id){return (groupSurfaces[id || ""] || []).find(surface=>surface && editorVisible(surface) && surface.item) || null}
    function scopeViewport(id){const surface=groupSurface(id);return surface && surface.viewportRect?surface.viewportRect():null}
    function clippedPlacement(p,scope,parentId){
        const r=placementRectFor(p,scope,parentId),viewport=scopeViewport(parentId)
        if(!viewport)return r
        const x=Math.max(r.x,viewport.x),y=Math.max(r.y,viewport.y),right=Math.min(r.x+r.width,viewport.x+viewport.width),bottom=Math.min(r.y+r.height,viewport.y+viewport.height)
        return {x:x,y:y,width:Math.max(0,right-x),height:Math.max(0,bottom-y)}
    }
    signal editSelected(string componentId)
    function registerEditTarget(id,target,remove) {
        let targets=Object.assign({},editTargets),entries=(targets[id] || []).filter(t=>t!==target)
        if(!remove)entries.push(target)
        if(entries.length)targets[id]=entries;else delete targets[id]
        editTargets=targets
    }
    function editorVisible(target) {
        while(target && target!==root){if(!target.visible)return false;target=target.parent}
        return target===root
    }
    readonly property var editTarget:(editTargets[editSelection] || []).find(t=>t && editorVisible(t) && t.width>0 && t.height>0) || null
    readonly property var editRect: editorRectFor(editSelection)
    function editorRectFor(id) {
        const target=(editTargets[id] || []).find(t=>t && editorVisible(t) && t.width>0 && t.height>0),scroll=sectionFlick.contentY+composed.scrollOffset
        if(!target)return null
        const geometry=target.x+target.y+target.width+target.height+scroll
        // mapToItem alone does not subscribe to ancestor layout changes.
        let ancestor=target
        while(ancestor && ancestor!==root){const transform=ancestor.x+ancestor.y+ancestor.width+ancestor.height+ancestor.scale+ancestor.rotation;ancestor=ancestor.parent}
        const point=target.mapToItem(root,0,0)
        return {x:point.x,y:point.y,width:target.width,height:target.height}
    }
    function revealEditorSelection() {
        if(!editMode || !editTarget)return
        if(composition.enabled)composed.revealCard(editTarget,true)
        else reveal(editTarget)
    }
    onEditSelectionChanged:Qt.callLater(()=>{if(editMode){restoreFocus(editSelection);revealEditorSelection()}})
    onEditTargetChanged:if(editMode)Qt.callLater(revealEditorSelection)
    property bool scopeView:false
    property string editScopeId:""
    required property var sections
    required property bool brandVisible
    required property color backgroundStart
    required property color backgroundEnd
    required property real tileRoundness
    property var appearance: ({})
    property var componentContexts: ({})
    property var componentFilters: ({})
    // Filters owned by a bound group apply only to its descendant shelves.
    function componentFilterFor(item) {
        let id=item && item.id || "", parent=item && item.parentId || ""
        if(componentFilters[id])return componentFilters[id]
        for(let depth=0;parent && depth<8;++depth){
            if(componentFilters[parent])return componentFilters[parent]
            const ancestor=(items || []).find(entry=>entry.id===parent)
            parent=ancestor?ancestor.parentId || "":""
        }
        return {}
    }
    onPageKeyChanged:{componentFilters=({});componentContexts=({})}
    // Resolve groups to their live shelves before touching any provider. Unsupported groups stay unchanged.
    function filterShelves(owner){
        const binding=(owner.bindings || {}).appliedFilters
        const ids=Array.isArray(binding)?binding:[binding]
        return items.filter(item=>{
            if(item.componentType!=="library" || !["movies","shows","songs"].includes(item.presentation?.libraryKind))return false
            let node=item
            for(let depth=0;node && depth<9;depth++){
                if(ids.includes(node.id))return true
                node=node.parentId?items.find(parent=>parent.id===node.parentId):null
            }
            return false
        })
    }
    // A shared sort can combine with a view. Clear resets both and retains focus on the filter.
    function applyComponentFilter(owner,value) {
        if(editMode || previewOnly || freezeData)return qsTr("Leave preview to apply filters.")
        const shelves=filterShelves(owner)
        if(!shelves.length)return qsTr("Choose a shelf in Item bindings.")
        const next=Object.assign({},componentFilters)
        for(const item of shelves){
            const widget=pageWidget(item.id)
            if(!widget || !widget.client || widget.client.busy)return qsTr("Wait for the shelves to load and retry.")
            if(value==="continue" && item.presentation.libraryKind==="songs")return qsTr("Continue is unavailable for songs.")
            const filter=Object.assign({libraryView:"all",order:""},next[item.id] || {})
            if(value==="ascending" || value==="descending")filter.order=filter.order===value?"":value
            else if(value==="watched" && item.presentation.libraryKind==="movies" && owner.presentation?.combineWatched){
                filter.watchedOnly=!filter.watchedOnly
            }else {
                filter.libraryView=value
                if(value==="all"){filter.order="";filter.watchedOnly=false}
            }
            next[item.id]=filter
        }
        for(const item of shelves){
            const widget=pageWidget(item.id),filter=next[item.id]
            widget.rememberSelection()
            widget.client.setWatchFilter(!!filter.watchedOnly)
            widget.client.setSort(filter.order?"title":"",filter.order)
            widget.client.openView(item.presentation.libraryKind,filter.libraryView,"")
        }
        componentFilters=next
        return ""
    }
    // Reflect local recovery in any linked strip without changing its other shelves.
    function clearShelfFilter(id){
        const next=Object.assign({},componentFilters)
        next[id]={libraryView:"all",order:"",watchedOnly:false}
        componentFilters=next
    }
    // Publish provider-confirmed selection state for independently placed consumers.
    function updateComponentContext(id,item,context) {
        if(!id || !context)return
        const value=Object.assign({},context,{item:item || null})
        // Ignore identical reports so a consumer changing appearance cannot retrigger its source.
        if(componentContexts[id] && JSON.stringify(componentContexts[id])===JSON.stringify(value))return
        const next=Object.assign({},componentContexts)
        next[id]=value
        componentContexts=next
    }
    // Drop stale bound state when the source component unmounts.
    function clearComponentContext(id) {
        if(!componentContexts[id])return
        const next=Object.assign({},componentContexts);delete next[id];componentContexts=next
    }
    // Resolve stable authored identities while keeping broken bindings visibly empty.
    function boundContext(item) {
        const bindings=(item && item.bindings) || {}
        const result={}
        for(const key of ["focusedItem","selectedItem","activeDestination","appliedFilters"])
            result[key]=Array.isArray(bindings[key])
                ? bindings[key].map(id=>componentContexts[id] || null)
                : bindings[key]?(componentContexts[bindings[key]] || null):null
        if(result.selectedItem)result.selectedItem=Object.assign({},result.selectedItem,{item:result.selectedItem.selected || result.selectedItem.item})
        return result
    }
    property var composition: ({})
    property var grid: ({})
    property var placements: []
    property int previewExtentRows:0
    readonly property int firstVisibleGridRow:composed.firstVisibleGridRow
    property var pageViewport:({x:0,y:0,width:0,height:0})
    readonly property bool editorGeometryReady:composed.editorGeometryReady
    readonly property var gridMetrics: composed.placementCell
    readonly property real componentUnit:composed.unit
    readonly property string layoutError: {
        if(composed.layoutError)return composed.layoutError
        for(const id of Object.keys(groupSurfaces)){const surface=groupSurface(id);if(surface && surface.item.metrics.valid===false)return "A group's spacing leaves no room for its children. Edit its internal layout or increase its size."}
        return ""
    }
    function placementRect(p) { return composed.placementRect(p,"") }
    function placementRectFor(p,scope,parentId) {
        const surface=groupSurface(parentId)
        if(!surface || !surface.item)return composed.placementRect(p,scope)
        const c=surface.item.metrics
        let ancestor=surface;while(ancestor && ancestor!==root){const geometry=ancestor.x+ancestor.y+ancestor.width+ancestor.height+ancestor.scale;ancestor=ancestor.parent}
        const x=p.x*(c.cellW+c.gap),y=p.y*(c.cellH+c.gap)
        const width=p.width*c.cellW+(p.width-1)*c.gap,height=p.height*c.cellH+(p.height-1)*c.gap
        const topLeft=surface.mapToItem(root,x,y),bottomRight=surface.mapToItem(root,x+width,y+height)
        return {x:topLeft.x,y:topLeft.y,width:bottomRight.x-topLeft.x,height:bottomRight.y-topLeft.y}
    }
    function gridMetricsFor(scope,parentId) { const surface=groupSurface(parentId);return surface && surface.item?surface.item.metrics:composed.gridMetricsFor(scope) }
    function revealScope(scope) { composed.revealScope(scope) }
    function revealPlacement(p,scope,parentId) {
        const surface=groupSurface(parentId)
        if(surface && surface.revealPlacement)surface.revealPlacement(p)
        else if(composition.verticalScrolling && grid.mode==="screen"){
            // Candidate growth changes contentHeight in the same input event.
            // Reveal after that binding settles, including the final step.
            const placement=Object.assign({},p)
            Qt.callLater(()=>composed.revealPlacement(placement,scope))
        }else composed.revealPlacement(p,scope)
    }
    function editorViewport() {
        const groups={}
        for(const id of Object.keys(groupSurfaces)){const surface=groupSurface(id);if(surface && surface.editorViewport)groups[id]=surface.editorViewport()}
        return {legacyY:sectionFlick.contentY,composed:composed.editorViewport(),groups:groups}
    }
    property int navigationGeneration: 0
    // Snapshot the visible target independently of the remembered content row.
    function navigationState(origin) {
        const controls=composition.enabled?composed.headerControls:legacyHeaderControls
        const collections=Object.assign({},appCollectionFocus)
        for(const id of Object.keys(composed.widgets)){
            const widget=composed.widgets[id]
            if(widget && widget.focusState)collections[id]=widget.focusState()
        }
        return {focus:origin || composed.navigationOrigin() || focusedItemId, viewport:editorViewport(),
            collections:JSON.parse(JSON.stringify(collections)),
            recoveryFocused:recoveryFocused, recoveryIndex:recoveryIndex,
            recoveryControl:controls[recoveryIndex] || "",
            legacyMenuFocused:legacyMenuFocused || origin==="legacy-page-menu",
            legacyPageId:menuPages[legacyMenu.selectedPage]?menuPages[legacyMenu.selectedPage].id:"",
            composition:composed.navigationState()}
    }
    // Restore by stable target identity after rebuilding the page's collection bindings.
    function resetNavigationState(state) {
        const saved=state || {}, generation=++navigationGeneration
        appCollectionFocus=saved.collections || ({})
        composed.resetNavigationState(saved.composition)
        sectionFlick.cancelFlick();sectionFlick.contentY=0
        recoveryFocused=false
        focusedIndex=0;focusedItemId=items[0]?items[0].id:""
        repairFocus()
        if(saved.focus || focusedItemId)restoreFocus(saved.focus || focusedItemId)
        if(saved.recoveryFocused)recoveryFocused=true
        const controls=composition.enabled?composed.headerControls:legacyHeaderControls
        const count=controls.length
        recoveryIndex=Number.isInteger(saved.recoveryIndex) && saved.recoveryIndex>=0 && saved.recoveryIndex<count?saved.recoveryIndex:0
        const controlIndex=controls.indexOf(saved.recoveryControl)
        if (controlIndex >= 0) recoveryIndex=controlIndex
        legacyMenuFocused=!!saved.legacyMenuFocused && legacyMenuEnabled
        if(legacyMenuFocused){legacyMenu.selectedPage=Math.max(0,menuPages.findIndex(page=>page.id===saved.legacyPageId));composed.navigationFocused=true;recoveryFocused=false}
        // Focus restoration can queue its own reveal. Restore authored scroll
        // last, without letting an old page's callback affect a newer route.
        const originAvailable=!saved.focus || saved.recoveryFocused || legacyMenuFocused || items.some(item=>item.id===saved.focus && focusable(item)) || saved.focus.startsWith("tab-") || saved.focus.startsWith("section-")
        if(saved.viewport && originAvailable)Qt.callLater(()=>Qt.callLater(()=>{
            if(root && generation===root.navigationGeneration)root.restoreEditorViewport(saved.viewport)
        }))
    }
    function updatePageViewport(){pageViewport=composed.viewportRect()}
    function restoreEditorViewport(state) {
        if(!state || state.legacyY===undefined)return
        sectionFlick.cancelFlick();sectionFlick.contentY=state.legacyY
        composed.restoreEditorViewport(state.composed)
        for(const id of Object.keys(state.groups || {})){const surface=groupSurface(id);if(surface && surface.restoreEditorViewport)surface.restoreEditorViewport(state.groups[id])}
    }
    function registerMediaWidget(id,widget,remove){composed.registerWidget(id,widget,remove)}
    property var appCollectionFocus:({})
    function rememberAppFocus(id,state){let saved=Object.assign({},appCollectionFocus);saved[id]=state;appCollectionFocus=saved}
    function engageMediaWidget(id){focusedIndex=itemIndex(id);recoveryFocused=false;composed.activeWidget=id}
    property var setItemPlacement: null
    property var gridCollisions: null
    property var libraryProvider: null
    property var sourceProvider:typeof sourceManager!=="undefined"?sourceManager:null
    property var sourceWorkflow:({editing:editMode})
    readonly property var headerControlLabels:typeof homeLayout!=="undefined" && homeLayout?(homeLayout.studioOptions.headerLabels || {}):({})
    readonly property var headerControlIcons:typeof homeLayout!=="undefined" && homeLayout?(homeLayout.studioOptions.headerIcons || {}):({})
    readonly property var headerControlActions:typeof homeLayout!=="undefined" && homeLayout?(homeLayout.studioOptions.headerActions || {}):({})
    readonly property var headerWidgetControls:typeof homeLayout!=="undefined" && homeLayout?(homeLayout.studioOptions.headerWidgetControls || {}):({})
    readonly property var legacyHeaderControls:visibleHeaderControls(composition.headerControls || ["settings","edit"])
    readonly property int headerSourceCount:{const revision=sourceProvider?sourceProvider.revision:0;return sourceProvider?sourceProvider.projected(menuActiveId,"header-sources",true,sourceWorkflow).length:0}
    // Use the packaged label for authored shortcuts and keep the Sources count live.
    function headerControlLabel(control){
        const button=headerPageButton(control)
        if(button)return (button.presentation || {}).visibleLabel || button.name
        if(control==="sources")return (headerControlLabels.sources || "Sources")+(headerSourceCount?" · "+headerSourceCount:"")
        return headerControlLabels[control] || (control==="edit"?editLabel:control==="search"?"Search":"Settings")
    }
    // Resolve shortcuts against live page items so edits and removals take effect everywhere.
    function headerPageButton(control){
        if(!control.startsWith("button:"))return null
        return items.find(item=>item.id===control.slice(7) && item.componentType==="button" && item.actions && item.actions.length) || null
    }
    // Keep header icons in sync with their source button.
    function headerControlIcon(control){
        const button=headerPageButton(control)
        return button?(button.presentation || {}).icon || "arrow-right":headerControlIcons[control] || ""
    }
    // Send configured shortcuts through the same action boundary as page buttons.
    function activateHeaderControl(control){
        const button=headerPageButton(control)
        if(button){
            if(unavailableReason(button))settingsRequested(1)
            else actionActivated({actions:button.actions},"header-"+control)
            return
        }
        if(control==="sources" && sourceProvider)sourceProvider.requestSource("")
        const action=headerControlActions[control]
        if(action)actionActivated(action,"header-"+control)
        else if(control==="search")searchRequested()
        else if(control==="settings" || control==="edit")settingsRequested(control==="edit"?1:-1)
    }
    property var appProvider:typeof appRegistry!=="undefined"?appRegistry:null
    property var collectionDefaults:typeof homeLayout!=="undefined"?homeLayout.studioOptions.componentPresets || ({}):({})
    property bool previewOnly:false
    property bool ambientPlayback:false
    property bool freezeData:false
    property bool samplePreview:false
    property bool setupPreview:false
    property var sampleItems:[]
    property string pageKey: "home"
    property var menuPages:typeof homeLayout!=="undefined"?homeLayout.studioPages:[]
    property string menuActiveId:""
    readonly property var shellAppsAppearance: {
        const model = artworkResolver
        const revision = appearance
        const inherited = model ? model.homeAppearance : null
        return model && typeof model.surfaceAppearance === "function" ? model.surfaceAppearance("apps", menuActiveId) : appearance
    }
    property bool legacyMenuFocused:false
    readonly property bool legacyMenuEnabled:!!composition.enabled && !!menuActiveId && ["left","top"].indexOf(composition.pageNavigation)>=0 && !items.some(item=>item.family==="page-menu")
    onLegacyMenuEnabledChanged:if(!legacyMenuEnabled)legacyMenuFocused=false
    function activateLegacyPage(index) {
        const page=menuPages[index];if(!page || editMode)return
        legacyMenuFocused=false;composed.navigationFocused=false
        actionActivated(page.id?{type:"open-page",pageId:page.id}:{type:"root-page"},"legacy-page-menu")
    }
    property string editLabel: "Edit Home"
    property bool pageActionsOpen:false
    property int pageActionIndex:0
    readonly property var pageActions:(contextualMenuAvailable?[{id:"options",name:qsTr("Item options")}]:[])
        .concat(typeof profileManager==="undefined" || profileManager.editingAllowed?
            [{id:"edit",name:qsTr("Edit this page")}]:[],[{id:"search",name:qsTr("Search")}])
    // Preserve the focused component while the author chooses between page and item operations.
    function choosePageAction(index){
        const row=pageActions[index]
        pageActionsOpen=false
        if(!row)return
        if(row.id==="edit")settingsRequested(1)
        else if(row.id==="options")composed.handleCommand(inputManager.menu)
        else searchRequested()
    }
    onVisibleChanged:if(!visible)pageActionsOpen=false
    Rectangle {
        visible:root.pageActionsOpen;anchors.fill:parent;z:920
        color:Qt.rgba(root.backgroundStart.r,root.backgroundStart.g,root.backgroundStart.b,.78)
        SurfacePalette {id:menuPalette;appearance:root.appearance}
        MouseArea {anchors.fill:parent;onClicked:root.pageActionsOpen=false}
        Column {
            width:Math.min(parent.width*.8,480*menuPalette.textScale)
            anchors.centerIn:parent;spacing:8*menuPalette.gapScale
            Repeater {
                model:root.pageActions
                delegate:Rectangle {
                    required property int index
                    required property var modelData
                    width:parent.width;height:60*menuPalette.textScale;radius:menuPalette.radius
                    readonly property bool chosen:index===root.pageActionIndex
                    color:chosen?menuPalette.selected:menuPalette.surface
                    border.color:menuPalette.selectedFocus;border.width:chosen?3:0
                    Accessible.role:Accessible.Button;Accessible.name:modelData.name;Accessible.focused:chosen
                    Accessible.onPressAction:root.choosePageAction(index)
                    Text {anchors.centerIn:parent;text:modelData.name;color:parent.chosen?menuPalette.selectedText:menuPalette.text;font.pixelSize:20*menuPalette.textScale}
                    MouseArea {anchors.fill:parent;onClicked:root.choosePageAction(index)}
                }
            }
        }
    }
    property bool showEditHeaderControl: true
    function visibleHeaderControls(controls){return (controls || []).filter(control=>(showEditHeaderControl || control!=="edit")
        && (!control.startsWith("button:") || headerPageButton(control))
        && (editMode || !headerWidgetControls[control] || items.some(item=>
            (item.presentation || {}).libraryKind===headerWidgetControls[control].libraryKind)))}
    function focusRecoveryHeader(){
        const controls=composition.enabled?composed.headerControls:legacyHeaderControls
        recoveryIndex=Math.max(0,controls.indexOf("settings"))
        recoveryFocused=true
    }
    property string selectMode: "single"
    property string selectTrigger: "click"
    property string selectAction: "navigate"
    property string selectionColor: ""
    readonly property bool capturingInput:!!openOverlay || !!composed.widgets[composed.activeWidget]?.enteringSearch
    readonly property bool widgetActive: composed.activeWidget !== ""
    readonly property string activeMediaWidgetId:composed.activeWidget
    readonly property bool groupActive: composed.activeGroup !== ""
    readonly property bool contextualMenuAvailable:!!composition.enabled && !editMode && !recoveryFocused &&
        (!!pageWidget(activeMediaWidgetId || focusedItemId)?.ownsItemOptions ||
         ["detected-sources","source-notice"].includes((items[focusedIndex] || {}).family))
    property string wallpaperSource: ""
    property var wallpaperItem: null
    readonly property var backdropItem: wallpaperItem || localWallpaper
    readonly property bool hasWallpaper: wallpaperItem ? wallpaperItem.status === Image.Ready : localWallpaper.status === Image.Ready
    readonly property bool customImageBackground:(composition.background || {}).mode==="image"
    readonly property real textScale: appearance.typographyScale || 1
    required property bool internetAvailable
    required property bool localNetworkAvailable
    required property bool hasContextualSources
    signal actionActivated(var action, string originId)
    signal settingsRequested(int section)
    signal pageBackRequested()
    // Let page menus focus a visible section without invoking its trailing action.
    function focusShelfSection(id){
        const entry=composed.focusEntries().find(row=>row.sectionId===id || items[itemIndex(row.id)]?.categoryId===id)
        if(!entry)return false
        composed.activeWidget="";composed.navigationFocused=false;recoveryFocused=false
        composed.focusEntry(entry);composed.revealFocusedPlacement()
        return true
    }
    // Use the widget registered on this page so bound actions cannot cross page or profile boundaries.
    function pageWidget(id){return composed.widgets[id] || null}
    // Keep the originating tile selected when an inline dialog releases its remote scope.
    function releasePanel(id){
        if(composed.activeWidget!==id)return
        const origin=overlayOrigin
        overlayOrigin="";composed.activeWidget=""
        if(origin)restoreFocus(origin)
    }
    // Dispatch through the existing media folder route with the shelf as the return target.
    function addMediaFromShelf(origin) {
        actionActivated({type:"settings",section:9},origin)
    }
    signal searchRequested()
    signal allAppsRequested(string originId)
    signal keepSourceRequested(var source)
    signal hideSourceRequested(string sourceId)
    property int focusedIndex: 0
    property string focusedItemId: ""
    property bool recoveryFocused: false
    property int recoveryIndex: 0
    onFocusedIndexChanged: if (items[focusedIndex]) focusedItemId = items[focusedIndex].id
    onItemsChanged: {
        const retained = itemIndex(focusedItemId)
        focusedIndex = retained >= 0 ? retained : Math.max(0, Math.min(focusedIndex, items.length - 1))
        focusedItemId = items[focusedIndex] ? items[focusedIndex].id : ""
        repairFocus()
    }
    Component.onCompleted:{if (items[focusedIndex])focusedItemId=items[focusedIndex].id;repairFocus();viewportUpdate.restart()}
    onEditModeChanged:repairFocus()
    readonly property int columns: Math.min(appearance.homeColumns || 3, (width < 1000 ? 2 : Math.floor(width / 200)))
    readonly property int gridUnits: columns * 2

    function spanFor(item) {
        if (item.size === "compact")
            return 1
        if (item.size === "wide")
            return 4
        return 2
    }

    function unavailableReason(item) {
        if (item && item.unavailableReason) return item.unavailableReason
        if (!item || (item.kind !== "app" && item.kind !== "action"))
            return ""
        if (item.networkRequirement === "internet" && !internetAvailable)
            return "Internet needed"
        if (item.networkRequirement === "local-network" && !localNetworkAvailable)
            return "Network needed"
        return ""
    }
    // Older Home models can expose a single validated action instead of an action list.
    function hasAction(item) { return !!((item.actions && item.actions.length > 0) || (item.action && item.action.type)) }
    function focusable(item){return editMode || item && item.componentType!=="shape" && item.componentType!=="text" && !(item.componentType==="image" && !hasAction(item))}
    function repairFocus(){if(editMode)return;if(composition.enabled && (sections || []).some(s=>(s.presentation || {}).variant==="library"))return;if(items[focusedIndex] && focusable(items[focusedIndex]))return;const first=items.findIndex(i=>focusable(i));if(first<0){if(!recoveryFocused)focusRecoveryHeader();return}focusedIndex=first;focusedItemId=items[first].id;recoveryFocused=false}

    function visualEntries() {
        let result = []
        let row = 0
        for (let s = 0; s < sections.length; ++s) {
            let col = 0
            const sectionItems = sections[s].items || []
            for (let i = 0; i < sectionItems.length; ++i) {
                const item = sectionItems[i]
                const span = Math.min(gridUnits, spanFor(item))
                if (col + span > gridUnits) {
                    row++
                    col = 0
                }
                if(focusable(item))result.push({ index: itemIndex(item.id), row: row, col: col, span: span, center: col + span / 2 })
                col += span
                if (col >= gridUnits) {
                    row++
                    col = 0
                }
            }
            if (sectionItems.length > 0 && col > 0)
                row++
        }
        return result
    }

    function nearestInRow(entries, row, center) {
        let best = -1
        let bestDistance = 99999
        for (let i = 0; i < entries.length; ++i) {
            if (entries[i].row !== row)
                continue
            const distance = Math.abs(entries[i].center - center)
            if (distance < bestDistance) {
                best = entries[i].index
                bestDistance = distance
            }
        }
        return best
    }

    function moveVertical(direction) {
        const entries = visualEntries()
        const current = entries.find(e => e.index === focusedIndex)
        if (!current)
            return focusedIndex
        let row = current.row + direction
        while (row >= 0 && row <= entries[entries.length - 1].row) {
            const next = nearestInRow(entries, row, current.center)
            if (next >= 0)
                return next
            row += direction
        }
        return focusedIndex
    }

    function moveHorizontal(direction) {
        const entries = visualEntries()
        const current = entries.find(e => e.index === focusedIndex)
        if (!current)
            return focusedIndex
        const rowEntries = entries.filter(e => e.row === current.row).sort((a, b) => a.col - b.col)
        const rowIndex = rowEntries.findIndex(e => e.index === focusedIndex)
        const next = rowEntries[rowIndex + direction]
        return next ? next.index : focusedIndex
    }

    // Use the same edge policy for classic Home layouts and configured compositions.
    function legacyWrap(direction, fromHeader) {
        if (composition.navigationWrap !== true) return focusedIndex
        const entries = visualEntries().map(entry => ({id:items[entry.index].id,index:entry.index,row:entry.row,x:entry.center}))
        const current = fromHeader ? null : entries.find(entry => entry.index === focusedIndex)
        const target = FocusNavigation.wrapTarget(entries, current, direction)
        return target ? target.index : focusedIndex
    }

    // Route classic Home keys through its rendered rows and the configured edge policy.
    function handleCommand(command) {
        if(capturingInput){composed.handleCommand(command);return}
        if(pageActionsOpen){
            if(command===inputManager.navigateUp)pageActionIndex=Math.max(0,pageActionIndex-1)
            else if(command===inputManager.navigateDown)pageActionIndex=Math.min(pageActions.length-1,pageActionIndex+1)
            else if(command===inputManager.confirm)choosePageAction(pageActionIndex)
            else if(command===inputManager.back || command===inputManager.menu)pageActionsOpen=false
            return
        }
        if(command===inputManager.menu && !editMode && !previewOnly && !openOverlay && !embeddedPage){
            const widget=pageWidget(activeMediaWidgetId)
            if(!widget?.ownsMenu){
                pageActionIndex=0
                pageActionsOpen=true
                return
            }
        }
        if(legacyMenuEnabled && !editMode) {
            if(legacyMenuFocused) {
                const horizontal=composition.pageNavigation==="top"
                if(command===inputManager.back || command===(horizontal?inputManager.navigateDown:inputManager.navigateRight)) {
                    legacyMenuFocused=false;composed.navigationFocused=false;return
                }
                if(command===inputManager.confirm){activateLegacyPage(legacyMenu.selectedPage);return}
                const delta=command===(horizontal?inputManager.navigateLeft:inputManager.navigateUp)?-1:command===(horizontal?inputManager.navigateRight:inputManager.navigateDown)?1:0
                legacyMenu.selectedPage=Math.max(0,Math.min(menuPages.length-1,legacyMenu.selectedPage+delta));return
            }
            if(recoveryFocused && (composition.pageNavigation==="top" || recoveryIndex===0) && command===(composition.pageNavigation==="top"?inputManager.navigateUp:inputManager.navigateLeft)) {
                recoveryFocused=false;composed.navigationFocused=true;legacyMenuFocused=true;return
            }
        }
        if (composition.enabled) { composed.handleCommand(command); return }
        if (recoveryFocused || !items.length) {
            recoveryFocused = true
            if (command === inputManager.navigateLeft) recoveryIndex = Math.max(0,recoveryIndex-1)
            else if (command === inputManager.navigateRight) recoveryIndex = Math.min(legacyHeaderControls.length-1,recoveryIndex+1)
            else if (command === inputManager.navigateDown && items.some(i=>focusable(i))) recoveryFocused = false
            else if (command === inputManager.navigateUp && composition.navigationWrap === true && items.some(i=>focusable(i))) {
                focusedIndex = legacyWrap("up", true)
                recoveryFocused = false
            }
            else if (command === inputManager.confirm) activateHeaderControl(legacyHeaderControls[recoveryIndex])
            return
        }
        let next = focusedIndex
        if (command === inputManager.navigateLeft) {
            next = moveHorizontal(-1)
            if (next === focusedIndex) next = legacyWrap("left", false)
        } else if (command === inputManager.navigateRight) {
            next = moveHorizontal(1)
            if (next === focusedIndex) next = legacyWrap("right", false)
        } else if (command === inputManager.navigateUp) {
            next = moveVertical(-1)
            if (next === focusedIndex) focusRecoveryHeader()
        }
        else if (command === inputManager.navigateDown) {
            next = moveVertical(1)
            if (next === focusedIndex) next = legacyWrap("down", false)
        } else if (command === inputManager.confirm) {
            const item = items[focusedIndex]
            if (item.unavailableReason) settingsRequested(1)
            else if (hasAction(item) && unavailableReason(item) === "") actionActivated(item.actions && item.actions.length>0 ? {actions:item.actions} : item.action, item.id)
        }
        focusedIndex = next
    }

    function restoreFocus(originId) {
        const controls=composition.enabled?composed.headerControls:legacyHeaderControls
        const controlIndex=originId && originId.startsWith("header-")?controls.indexOf(originId.slice(7)):-1
        if(controlIndex>=0){
            if(composition.enabled)composed.selectHeaderTarget(false,controlIndex)
            else { recoveryIndex=controlIndex; recoveryFocused=true }
            return
        }
        if (composition.enabled && originId) composed.restoreFocus(originId)
        if (!originId) return
        if (composition.enabled && composed.navigationOrigin() === originId) {
            recoveryFocused = false
            return
        }
        const exact = itemIndex(originId)
        if (exact >= 0 && !focusable(items[exact])) { repairFocus(); return }
        if (exact >= 0) { focusedIndex = exact; focusedItemId = originId; recoveryFocused = false; return }
        for (let i = 0; i < items.length; ++i) {
            if (items[i].appId === originId) {
                focusedIndex = i
                recoveryFocused = false
                return
            }
        }
        focusedIndex = Math.max(0, Math.min(focusedIndex, items.length - 1))
        focusedItemId = items[focusedIndex] ? items[focusedIndex].id : ""
        recoveryFocused = !items.length
    }

    function itemIndex(itemId) {
        for (let i = 0; i < items.length; ++i)
            if (items[i].id === itemId) return i
        return -1
    }

    function focusedItem() {
        return items.length ? items[Math.max(0, Math.min(focusedIndex, items.length - 1))] : null
    }

    function keepFocusedSource() {
        const item = focusedItem()
        if (item && item.contextual === true)
            keepSourceRequested(item)
    }

    function hideFocusedSource() {
        const item = focusedItem()
        if (item && item.contextual === true)
            hideSourceRequested(item.id)
    }

    function reveal(item) {
        const point = item.mapToItem(sectionContent, 0, 0)
        if (point.y < sectionFlick.contentY) sectionFlick.contentY = Math.max(0, point.y - 10)
        else if (point.y + item.height > sectionFlick.contentY + sectionFlick.height)
            sectionFlick.contentY = Math.min(sectionFlick.contentHeight - sectionFlick.height, point.y + item.height - sectionFlick.height + 10)
    }

    Rectangle {
        visible: root.customImageBackground?!root.hasWallpaper:!root.composition.enabled || !root.hasWallpaper
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: root.backgroundStart }
            GradientStop { position: 1.0; color: (root.composition.background || {}).mode==="solid"?root.backgroundStart:root.backgroundEnd }
        }
    }
    PageBackdrop {id:localWallpaper;anchors.fill:parent;source:root.wallpaperItem?"":root.wallpaperSource;config:root.composition.background || {};startColor:root.backgroundStart;endColor:root.backgroundEnd;visible:(!!root.composition.enabled || !!root.composition.background) && !root.wallpaperItem}

    Column {
        visible: !root.composition.enabled
        anchors.fill: parent
        anchors.margins: Math.max(48, root.width * 0.055)
        spacing: root.brandVisible ? 28 : 16

        Row {
            width: parent.width; height: 42; spacing: 12
            Repeater {
                model: root.legacyHeaderControls
                delegate: Rectangle {
                    required property int index; required property string modelData
                    width: 150; height: 42; radius: 12; color: root.appearance.surfaceColor || "#202126"
                    border.width: !root.editMode && (root.recoveryFocused || !root.items.length) && root.recoveryIndex === index ? 3 : 0
                    border.color: root.appearance.focusColor || "#C994A5"
                    Text { anchors.centerIn: parent; width:parent.width-12;text:root.headerControlLabel(modelData);elide:Text.ElideRight;horizontalAlignment:Text.AlignHCenter;color: root.appearance.textColor || "#F5F1F3"; font.pixelSize: 19 * root.textScale }
                    SettingsUpdateBadge { anchors.top: parent.top; anchors.right: parent.right; z: 5; settingsTarget: modelData === "settings" }
                    MouseArea { anchors.fill: parent; onClicked: { root.recoveryFocused = true; root.recoveryIndex = index; root.activateHeaderControl(modelData) } }
                }
            }
            Text { anchors.verticalCenter: parent.verticalCenter; text: root.items.length ? "↑ Settings · Menu Search" : "Home is empty · OK opens Settings"; color: root.appearance.mutedColor || "#AAA5AF"; font.pixelSize: 16 * root.textScale }
        }

        Row {
            width: parent.width
            height: root.brandVisible ? 92 : 0
            visible: root.brandVisible
            spacing: 18
            Text {
                text: "ISOLDE"
                color: root.appearance.textColor || "#F5F1F3"
                font.pixelSize: 46 * root.textScale
                font.weight: Font.DemiBold
                font.letterSpacing: 6
            }
            Text {
                anchors.baseline: parent.children[0].baseline
                text: isoldeVersion
                color: "#71809F"
                font.pixelSize: 17 * root.textScale
            }
        }

        Flickable {
            id: sectionFlick
            objectName: "homeContent"
            width: parent.width
            height: Math.max(0, parent.height - y)
            contentHeight: sectionContent.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: sectionContent
                width: parent.width
                spacing: 28
                Repeater {
                    model: root.sections
                    delegate: Column {
                        required property var modelData
                        width: sectionContent.width
                        spacing: 12
                        Text { text: modelData.name.toUpperCase(); color: root.appearance.mutedColor || "#AAA5AF"; font.pixelSize: 15 * root.textScale; font.weight: Font.DemiBold; font.letterSpacing: 3 }
                        GridLayout {
                            width: parent.width
                            columns: root.columns * 2
                            columnSpacing: root.appearance.spacing || 20; rowSpacing: root.appearance.spacing || 20
                            Repeater {
                                model: modelData.items
                                delegate: Item {
                                    id: tileHost
                                    required property var modelData
                                    Component.onCompleted:root.registerEditTarget(modelData.id,tileHost,false)
                                    Component.onDestruction:root.registerEditTarget(modelData.id,tileHost,true)
                                    readonly property int globalIndex: root.itemIndex(modelData.id)
                                    readonly property bool selected: root.editMode ? root.editSelection===modelData.id : !root.recoveryFocused && globalIndex === root.focusedIndex
                                    Layout.columnSpan: Math.min(root.gridUnits, modelData.size === "compact" ? 1 : modelData.size === "wide" ? 4 : 2)
                                    Layout.fillWidth: true
                                    height: 150
                                    onSelectedChanged: if (selected && !root.editMode) root.reveal(tileHost)
                                    Loader {
                                        anchors.fill: parent
                                        opacity: (modelData.opacity === undefined ? 1.0 : modelData.opacity) * (root.unavailableReason(modelData) === "" ? 1.0 : 0.42)
                                        sourceComponent: modelData.widgetType === "clock" ? clockComponent : modelData.widgetType === "text" ? textComponent : appComponent
                                    }
                                    Rectangle {
                                        visible: root.unavailableReason(modelData) !== ""
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 12
                                        width: Math.min(parent.width - 24, reasonLabel.implicitWidth + 22)
                                        height: 30
                                        radius: 15
                                        color: "#CC111827"
                                        border.width: tileHost.selected ? 1 : 0
                                        border.color: root.appearance.focusColor || "#C994A5"
                                        Text {
                                            id: reasonLabel
                                            anchors.centerIn: parent
                                            text: root.unavailableReason(modelData).toUpperCase()
                                            width: parent.width - 22; elide: Text.ElideRight
                                            color: "#FCA5A5"
                                            font.pixelSize: 11 * root.textScale
                                            font.weight: Font.DemiBold
                                            font.letterSpacing: 1.2
                                        }
                                    }
                                    Rectangle {
                                        visible: modelData.contextual === true
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.margins: 12
                                        width: sourceLabel.implicitWidth + 22
                                        height: 30
                                        radius: 15
                                        color: "#CC064E3B"
                                        border.width: tileHost.selected ? 1 : 0
                                        border.color: "#D1FAE5"
                                        Text {
                                            id: sourceLabel
                                            anchors.centerIn: parent
                                            text: "NEW SOURCE"
                                            color: "#A7F3D0"
                                            font.pixelSize: 11 * root.textScale
                                            font.weight: Font.DemiBold
                                            font.letterSpacing: 1.2
                                        }
                                    }
                                    Rectangle {
                                        anchors.fill: parent; color: "transparent"
                                        radius: Math.min(width, height) * 0.5 * root.tileRoundness
                                        border.width: tileHost.selected ? 4 : 0; border.color: root.appearance.focusColor || "#C994A5"
                                        visible: tileHost.selected && (modelData.opacity !== undefined && modelData.opacity < 0.35)
                                    }
                                    Component {
                                        id: appComponent
                                        AppTile {
                                            app: modelData
                                            selected: tileHost.selected
                                            roundness: root.tileRoundness
                                            appearance: root.appearance
                                            onActivated: {
                                                root.focusedIndex = tileHost.globalIndex
                                                root.recoveryFocused = false
                                                if (modelData.unavailableReason) { root.settingsRequested(1); return }
                                                if (root.unavailableReason(modelData) !== "")
                                                    return
                                                if (modelData.actions && modelData.actions.length)
                                                    root.actionActivated({actions: modelData.actions}, modelData.id)
                                                else if (modelData.action) root.actionActivated(modelData.action, modelData.id)
                                            }
                                        }
                                    }
                                    Component { id: clockComponent; ClockWidget { selected: tileHost.selected; roundness: root.tileRoundness; appearance: root.appearance } }
                                    Component { id:textComponent; HomeCard { objectName:"legacyTextWidget-"+modelData.id; item:modelData; appearance:root.appearance; selected:tileHost.selected; onActivated:{root.focusedIndex=tileHost.globalIndex;root.recoveryFocused=false} } }
                                    MouseArea {anchors.fill:parent;enabled:root.editMode;onClicked:root.editSelected(tileHost.modelData.id)}
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Timer {id:viewportUpdate;interval:0;onTriggered:root.updatePageViewport()}
    Connections {
        target:composed
        function onViewportGeometryChanged(){viewportUpdate.restart()}
    }
    PageNavigation {
        id:legacyMenu;objectName:"legacyPageNavigation"
        unit:Math.min(root.width/(root.referenceViewport.width || 1280),root.height/(root.referenceViewport.height || 720))
        anchors.fill:parent;enabledNavigation:root.legacyMenuEnabled
        composition:root.composition;appearance:root.appearance;pages:root.menuPages;activeId:root.menuActiveId
        navigationFocused:root.legacyMenuFocused;enabled:!root.editMode
        onChosen:index=>root.activateLegacyPage(index)
    }
    ComposedHome {
        id:composed;anchors.fill:parent
        anchors.leftMargin:legacyMenu.contentLeft;anchors.topMargin:legacyMenu.contentTop
        host:root;visible:!!root.composition.enabled
    }
}
