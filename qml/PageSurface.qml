import QtQuick

Item {
    id:root
    objectName:"pageSurface"
    required property var layoutModel
    required property var provider
    required property var availableApps
    required property var artwork
    required property var themes
    property string activeId:""
    readonly property bool open:activeId!==""
    readonly property var model:layoutModel.pages.some(p=>p.id===activeId)?layoutModel.pageModel(activeId):null
    readonly property var config:model?model.composition:({})
    readonly property var grid:model?model.grid:({})
    readonly property var placements:model?model.placements:([])
    property var history:[]
    // Runtime history is transient, with the same 64-page ceiling as authored
    // pages. Refuse growth explicitly rather than dropping the oldest origin.
    readonly property int historyLimit:64
    property string homeOrigin:""
    readonly property var pageEntries:layoutModel.studioPages
    property bool editing:false
    property var sourceWorkflow:({editing:editing})
    readonly property string focusedComponentId: content.focusedItemId
    property string editOrigin: ""
    property var editViewport: ({})
    property var editNavigationState: ({})
    property bool artworkMotionAllowed:true
    property bool internetAvailable:true
    property bool localNetworkAvailable:true
    signal closed(string origin)
    signal searchRequested()
    signal allAppsRequested(string originId)
    signal settingsRequested(int section)
    signal navigationRejected(string reason)
    function showPage(id,origin,replace){
        if(editing){navigationRejected("Finish or discard the Studio draft before opening another page.");return false}
        if(!layoutModel.pageAllowed(id)){settingsRequested(5);return}
        if(!layoutModel.pageModel(id))return
        if(activeId && !replace && id!==activeId && history.length>=historyLimit){navigationRejected("Page history is full. Use Back or Home before opening another page.");return false}
        if(!activeId)homeOrigin=origin || ""
        else if(!replace && id!==activeId)history=history.concat([{id:activeId,state:content.navigationState(origin)}])
        activeId=id;editing=false
        content.resetNavigationState()
        return true
    }
    function closeAll(){const origin=homeOrigin;content.resetNavigationState();activeId="";history=[];editing=false;closed(origin)}
    function restoreOrigin(origin,force){
        if(force || !content.widgetActive || Object.prototype.hasOwnProperty.call(content.appCollectionFocus,origin))content.restoreFocus(origin)
    }
    function allAppsOriginState(){
        return {pageId:activeId,history:history.slice(),homeOrigin:homeOrigin,navigation:content.navigationState()}
    }
    function restoreAllAppsOrigin(state,origin){
        if(!state || !layoutModel.pageAllowed(state.pageId) || !layoutModel.pageModel(state.pageId))return false
        const pageChanged=activeId!==state.pageId
        activeId=state.pageId
        history=state.history || []
        homeOrigin=state.homeOrigin || ""
        editing=false
        if(pageChanged)Qt.callLater(()=>{if(activeId===state.pageId){content.resetNavigationState(state.navigation || {});content.restoreFocus(origin)}})
        else {content.resetNavigationState(state.navigation || {});content.restoreFocus(origin)}
        return true
    }
    function beginEditing() {
        if (editing || !model) return
        editOrigin = content.focusedItemId
        editViewport = content.editorViewport()
        editNavigationState = content.navigationState()
        editing = true
    }
    function finishEditing() {
        editing = false
        if (!model) { closeAll(); return }
        // Restore the stable origin before restoring its scroll position;
        // HomeScreen chooses a reachable fallback if Apply removed that item.
        content.resetNavigationState(editNavigationState)
    }
    function back(){
        if(editing)return
        while(history.length){
            let stack=history.slice();const previous=stack.pop();history=stack
            // A page removed by Apply or restricted since navigation must not
            // strand Back or open an unrelated Settings page.
            const allowed=typeof layoutModel.pageAllowed!=="function" || layoutModel.pageAllowed(previous.id)
            if(!layoutModel.pageModel(previous.id) || !allowed)continue
            showPage(previous.id,"",true)
            content.resetNavigationState(previous.state)
            return
        }
        closeAll()
    }
    function handleCommand(command){
        if(editing){editor.handleCommand(command);return}
        if(content.pageActionsOpen || content.capturingInput){content.handleCommand(command);return}
        if(command===inputManager.home){closeAll();return}
        if(command===inputManager.back){if(content.widgetActive || content.groupActive)content.handleCommand(command);else back();return}
        if(command===inputManager.search){searchRequested();return}
        content.handleCommand(command)
    }
    // An atomic Apply may remove the page being edited. Keep Studio alive to
    // show its result, then use the normal designated-Home recovery on close.
    Connections { target:root.layoutModel;function onLayoutChanged(){if(root.activeId && !root.model && !root.editing)root.closeAll()} }
    Rectangle {anchors.fill:parent;color:root.model?root.model.backgroundEnd:"#101014"}
    PageBackdrop {id:wallpaper;anchors.fill:parent;source:root.model?root.model.wallpaperSource:"";config:root.config.background || {};startColor:root.model?root.model.backgroundStart:"transparent";endColor:root.model?root.model.backgroundEnd:"transparent"}
    function sourceRect(id, target) {
        const rect = content.editorRectFor(id)
        if (!rect) return null
        const point = content.mapToItem(target, rect.x, rect.y)
        return {x: point.x, y: point.y, width: rect.width, height: rect.height}
    }
    HomeScreen {
        id:content;objectName:"pageContent"
        artworkMotionAllowed:root.artworkMotionAllowed && !root.editing
        anchors.fill:parent
        items:root.model?root.model.items:[];sections:root.model?root.model.sections:[];composition:model?model.composition:({});grid:root.grid;placements:root.placements;pageKey:root.activeId;libraryProvider:root.provider
        sourceWorkflow:root.sourceWorkflow
        selectMode:model && model.selectMode || "single"; selectTrigger:model && model.selectTrigger || "click"; selectAction:model && model.selectAction || "navigate"; selectionColor:model && model.selectionColor || ""
        editLabel:"Edit page"
        showEditHeaderControl:false
        menuPages:root.pageEntries;menuActiveId:root.activeId
        appearance:root.model?root.model.appearance:({});brandVisible:root.model?root.model.brandVisible:false
        backgroundStart:root.model?root.model.backgroundStart:"#101014";backgroundEnd:root.model?root.model.backgroundEnd:"#101014";tileRoundness:root.model?root.model.tileRoundness:0.18
        wallpaperSource:root.model?root.model.wallpaperSource:"";wallpaperItem:wallpaper
        internetAvailable:root.internetAvailable;localNetworkAvailable:root.localNetworkAvailable;hasContextualSources:false
        onActionActivated:(action,origin)=>{if(!content.routePanelAction(action))actionDispatcher.dispatch(action,origin)}
        onSearchRequested:root.searchRequested()
        onAllAppsRequested:origin=>root.allAppsRequested(origin)
        onSettingsRequested:section=>{if(section===1)root.beginEditing();else root.settingsRequested(section)}
        onPageBackRequested:root.back()
    }
    CustomizeHomeView {
        id:editor;anchors.fill:parent;visible:root.editing;layoutModel:root.layoutModel;provider:root.provider;initialPageId:root.activeId
        initialComponentId:root.editOrigin
        availableApps:root.availableApps;artwork:root.artwork;themes:root.themes
        onPageRequested:id=>root.showPage(id,"",false)
        onClosed: root.finishEditing()
    }
}
