import QtQuick
import "ComponentStates.js" as ComponentStates

Item {
    id:root
    objectName:"pageLibraryWidget"
    required property var provider
    required property string widgetKey
    property string originId:widgetKey
    property string shelfName:""
    property bool sectionLabel:false
    property real unit:1
    property var style: ({})
    property var appearance: ({})
    property bool engaged:false
    property bool highlighted:false
    property bool readOnly:false
    property bool frozen:false
    property bool samplePreview:false
    property bool setupPreview:false
    property bool optionsInHeader:false
    property var sampleItems:[]
    SurfacePalette {id:emptyPalette;appearance:root.appearance}
    property int sampleIndex:0
    readonly property int displayIndex:usingSamples?Math.min(sampleIndex,displayedItems.length-1):retained?refreshIndex:frozen?frozenIndex:client?client.selectedIndex:-1
    readonly property bool games:!samplePreview && style.libraryKind==="games"
    readonly property bool nowPlaying:style.libraryKind==="nowplaying"
    readonly property bool audioQueue:style.libraryKind==="audioqueue"
    readonly property bool unifiedGuide:!samplePreview && style.libraryKind==="channels" && typeof guideController!=="undefined" && !!guideController
    readonly property bool retainEngagedFocus:unifiedGuide && guideLoader.item && guideLoader.item.timelineOpen
    readonly property bool ownsMenu:!!details || shelfMenuOpen || enteringSearch || !!playlistEdit || !!historyPrompt ||
        !!(gamesLoader.item && gamesLoader.item.mode!=="browse") || retainEngagedFocus
    readonly property bool ownsItemOptions:games || unifiedGuide || !nowPlaying && (menuActions || !!selectedContextItem)
    property var heldClient:null
    property var frozenItems:[]
    property int frozenIndex:-1
    readonly property var client:games || unifiedGuide || nowPlaying || samplePreview?null:frozen?heldClient:provider ? provider.client(widgetKey,style) : null
    onClientChanged:{refreshSnapshot=[];chosenItem=null;if(!frozen)heldClient=client}
    onFrozenChanged:{if(frozen){frozenItems=heldClient?heldClient.items.slice():[];frozenIndex=heldClient?heldClient.selectedIndex:-1}else frozenItems=[]}
    readonly property var liveItems:frozen?frozenItems:client?client.items:[]
    readonly property bool usingSamples:readOnly && samplePreview
    property var refreshSnapshot:[]
    property int refreshIndex:-1
    readonly property bool retained:!usingSamples && !frozen && !!client && !!provider && provider.profileActive!==false
        && !liveItems.length && refreshSnapshot.length>0 && (client.busy || client.connected===false)
    readonly property var displayedItems:usingSamples?sampleItems:retained?refreshSnapshot:liveItems.slice(0,style.libraryLimit || 50)
    readonly property bool canRetry:!readOnly && !frozen && !!client && !client.busy && client.connected===false && !needsMediaSetup
    readonly property var runtimeStates:[client?.busy?"loading":"",retained && !client?.busy?"stale":"",
        !displayedItems.length && !client?.busy?"empty":"",canRetry?"error":"",canRetry && !retained?"offline":"",
        details || shelfMenuOpen?"open":"",highlighted || engaged?"focused":""].filter(Boolean)
    readonly property var runtimeStyle:ComponentStates.resolve(style,runtimeStates)
    onProviderChanged:{refreshSnapshot=[];chosenItem=null;pendingViewport=null;searchQuery="";searchOrigin="";enteringSearch=false}
    onWidgetKeyChanged:{refreshSnapshot=[];chosenItem=null;pendingViewport=null;searchQuery="";searchOrigin="";enteringSearch=false}
    // Cache only the current bounded page during an explicit refresh, never during a different query.
    function refreshVisible(){
        if(!client || !provider || client.busy || readOnly || frozen || provider.profileActive===false)return
        if(!retained){
            rememberSelection()
            refreshSnapshot=liveItems.slice(0,style.libraryLimit || 50)
            refreshIndex=client.selectedIndex
        }
        provider.refresh(client)
    }
    // Empty queues, filters and playback history have their own recovery actions.
    readonly property bool needsMediaSetup: !searchSurface && !readOnly && !frozen && !samplePreview && !setupPreview
        && !displayedItems.length && ["movies","shows","albums","songs","artists","musicgenres"].includes(style.libraryKind)
        && (!client || (!client.busy && (String(client.status || "").includes("Kodi's local bridge is not set up for this profile")
            || (client.connected && client.totalMovies===0 && client.viewKind==="all" && !client.watchFilter() && !style.libraryValue))))
    readonly property bool emptyFilter:!readOnly && !frozen && !searchSurface && !needsMediaSetup && !displayedItems.length
        && !!client && client.connected && !client.busy && ["movies","shows","songs"].includes(client.mediaKind)
        && (["recent","continue","watched","genre","tag","search"].includes(client.viewKind) || client.watchFilter())
    signal filtersCleared()
    // Recover an empty filtered shelf without sending the user into source setup.
    function recoverShelf(){
        if(needsMediaSetup){addMediaRequested();return}
        if(!emptyFilter)return
        client.setWatchFilter(false)
        client.setSort("","")
        client.openView(client.mediaKind,"all","")
        filtersCleared()
    }
    signal addMediaRequested()
    // Expose the current poster to the page's shared presentation without moving playback ownership.
    readonly property var featuredItem:style.libraryHero && displayedItems.length
        ? displayedItems[Math.max(0, Math.min(displayedItems.length-1, displayIndex))] : null
    readonly property var gameEntry:gamesLoader.item?.items[Math.max(0,gamesLoader.item?.selected ?? 0)] || null
    readonly property var selectedContextItem:hasSong?{mediaType:"song",mediaId:audioPlayer.playbackMediaId,
        title:songTimeline.title,playbackState:songTimeline.state,current:true,
        progress:songTimeline.duration>0?songTimeline.position/songTimeline.duration:-1}:games && gameEntry?Object.assign({},gameEntry,{mediaType:"game",mediaId:gameEntry.id}):displayedItems.length
        ? displayedItems[Math.max(0,Math.min(displayedItems.length-1,displayIndex))] : null
    signal contextChanged(var item, var context)
    property Item keyboardHost:null
    property bool searchSurface:false
    property string searchKind:style.libraryKind==="shows"?"shows":"movies"
    property string searchQuery:""
    property bool enteringSearch:false
    property string searchOrigin:""
    signal searchCanceled(string origin)
    // Cancel back to the separate search box. Accepted queries keep focus in results.
    function cancelSearch(){
        enteringSearch=false
        if(searchOrigin)searchCanceled(searchOrigin)
        searchOrigin=""
    }
    property var chosenItem:null
    readonly property var selectedBinding:chosenItem && displayedItems.find(item=>mediaKey(item)===mediaKey(chosenItem)) || selectedContextItem
    // A refresh changes provider status even if focus stays on the same title.
    readonly property var itemContext:({
        selected:selectedBinding,status:games?gamesLoader.item?.message || "":client?client.status || "":"",
        offline:!!client && !client.busy && client.connected===false,
        detailsOpen:!!details,
        loading:!!(client && client.busy),empty:nowPlaying?!hasSong:games?!gameEntry:displayedItems.length===0,stale:retained,error:canRetry,
        current:hasSong || audioQueue && !!(selectedContextItem?.current || selectedContextItem?.queueCurrent),
        playing:selectedContextItem && selectedContextItem.playbackState==="playing",
        paused:selectedContextItem && selectedContextItem.playbackState==="paused",
        viewGeneration:client?client.viewGeneration || "":"",
        filters:{libraryKind:client?.mediaKind || style.libraryKind,libraryView:client?.viewKind || style.libraryView,libraryValue:style.libraryValue || ""}
    })
    onItemContextChanged:contextChanged(selectedContextItem,itemContext)
    onSelectedContextItemChanged:contextChanged(selectedContextItem,itemContext)
    // Resolve by identity in the live source before forwarding playback or a queue edit.
    function activateBound(item,operation,origin){
        if(games && gamesLoader.item && !readOnly && !frozen && item?.mediaType==="game"){
            const catalog=gamesLoader.item
            const index=catalog.items.findIndex(row=>row.id===item.mediaId)
            if(index<0 || !catalog.library || catalog.mode!=="browse")return false
            engage();catalog.selected=index;catalog.openDetails()
            if(catalog.detail)catalog.activateChoice()
            return true
        }
        if(!item || !client || !client.connected || retained || client.busy || readOnly || frozen || !provider)return false
        const index=displayedItems.findIndex(row=>mediaKey(row)===mediaKey(item) && !row.unavailable)
        if(index<0)return false
        client.selectIndex(index)
        rememberSelection()
        if(operation==="queue")return canEditMusic && item.mediaType==="song" && client.appendCurrentQueue("song",item.mediaId,false,false,false,false)
        provider.activate(client,index,operation!=="start",origin || originId)
        return true
    }
    // Keep the query in this shelf and let Kodi own all results.
    function runSearch(value){
        if(readOnly || frozen || !client || client.busy)return
        searchOrigin=""
        searchQuery=value.trim()
        enteringSearch=false
        chosenItem=null;returnMediaKey="";toolbarIndex=0
        client.openView(searchKind,searchQuery?"search":"all",searchQuery)
    }
    onDisplayedItemsChanged:if(!readOnly && !frozen && client)selectionTimer.restart()
    Timer {id:selectionTimer;interval:0;onTriggered:{
        if(!root.frozen && root.client && !root.client.busy && root.displayedItems.length>0
            && (root.client.selectedIndex>=root.displayedItems.length || !root.chrome && root.client.selectedIndex<0))
            root.client.selectIndex(root.client.selectedIndex<0?0:root.displayedItems.length-1)
    }}
    property int toolbarIndex:0
    property var details:null
    property int trackActionIndex:0
    property string trackNotice:""
    property string playlistEdit:""
    property bool pickingPlaylist:false
    property var playlistPicker:null
    property var playlistDraft:[]
    property bool loadingPlaylistTracks:false
    property bool movingPlaylistTrack:false
    property string historyPrompt:""
    property bool shelfMenuOpen:false
    property int shelfMenuIndex:0
    property int transportIndex:0
    property int pendingQueueIndex:-1
    property bool queueMoveConfirmed:false
    readonly property var audioPlayer:(nowPlaying || audioQueue) && provider && provider.audioPlayer && !usingSamples?provider.audioPlayer():null
    readonly property bool hasSong:nowPlaying && !!audioPlayer && audioPlayer.playbackActive && audioPlayer.playbackMediaType==="song"
    readonly property var songTimeline:hasSong?audioPlayer.playbackTimeline:({})
    readonly property var songArtwork:hasSong && !frozen?provider.artwork("song",audioPlayer.playbackMediaId):null
    readonly property var transportActions:hasSong && songTimeline?[
        {text:qsTr("Previous"),enabled:audioPlayer.playbackCanPrevious,action:"previous"},
        {text:songTimeline.state==="paused"?qsTr("Resume"):qsTr("Pause"),enabled:audioPlayer.playbackCanPause,action:"pause"},
        {text:qsTr("Next"),enabled:audioPlayer.playbackCanNext,action:"next"},
        {text:qsTr("Full screen"),enabled:true,action:"presentation"},
        {text:qsTr("Stop"),enabled:true,action:"stop"}].concat(typeof audioPlayer.shuffleEnabled==="function" && typeof audioPlayer.repeatMode==="function"?[
            {text:audioPlayer.shuffleEnabled()?qsTr("Shuffle on"):qsTr("Shuffle off"),enabled:true,action:"shuffle"},
            {text:qsTr("Repeat %1").arg(audioPlayer.repeatMode()),enabled:true,action:"repeat"}]:[]):[]
    // Return to the page at the edge of the controls and keep unavailable actions out of focus.
    function handleTransport(command){
        if(command===inputManager.back || command===inputManager.navigateUp || command===inputManager.navigateDown || !transportActions.length)return false
        if(command===inputManager.navigateLeft || command===inputManager.navigateRight){
            const direction=command===inputManager.navigateLeft?-1:1
            for(let slot=transportIndex+direction;slot>=0 && slot<transportActions.length;slot+=direction)
                if(transportActions[slot].enabled){transportIndex=slot;return true}
            return false
        }
        if(command===inputManager.confirm)invokeTransport(transportIndex)
        return true
    }
    // Use the shared transport owner so this shelf never starts a separate audio player.
    function invokeTransport(index){
        const row=transportActions[index]
        if(readOnly || frozen || !row || !row.enabled || audioPlayer.busy)return
        if(row.action==="previous" || row.action==="next")audioPlayer.playAdjacent(row.action==="next"?1:-1)
        else if(row.action==="presentation")audioPlayer.requestVideoPresentation()
        else if(row.action==="shuffle")audioPlayer.setShuffle(!audioPlayer.shuffleEnabled())
        else if(row.action==="repeat"){
            const modes=["off","all","one"]
            audioPlayer.setRepeatMode(modes[(modes.indexOf(audioPlayer.repeatMode())+1)%modes.length])
        }else audioPlayer.playbackControl(row.action)
    }
    onTransportActionsChanged:if(!transportActions[transportIndex] || !transportActions[transportIndex].enabled)
        transportIndex=Math.max(0,transportActions.findIndex(row=>row.enabled))
    readonly property bool trackMenu:!!details && details.mediaType==="song"
    readonly property bool playlistShelf:style.libraryKind==="musicplaylists"
    readonly property bool listeningChart:style.libraryKind==="listeningchart"
    readonly property bool canEditMusic:typeof profileManager!=="undefined" && profileManager.editingAllowed
    readonly property bool playlistMenu:playlistShelf && !!details
    readonly property var queueActions:audioQueue && details && canEditMusic && details.queueMovable
        ? [{text:qsTr("Move up"),direction:-1},{text:qsTr("Move down"),direction:1}].filter(row=>{
            const target=details.queueIndex+row.direction
            const local=liveItems.find(item=>item.queueIndex===target)
            return local?local.queueMovable:target>=0 && target<client.totalMovies
        }):[]
    readonly property var playlistChoices:playlistPicker?playlistPicker.items:[]
    readonly property bool pickerPrevious:!!playlistPicker && playlistPicker.pageStart>0
    readonly property bool pickerNext:!!playlistPicker
        && playlistPicker.pageStart+playlistChoices.length<playlistPicker.totalMovies
    readonly property var trackActions:canEditMusic
        ? [qsTr("Play"),qsTr("Play next"),qsTr("Add to queue"),qsTr("Add to playlist")] : [qsTr("Play")]
    readonly property var itemActions:audioQueue?[qsTr("Play from here")].concat(queueActions.map(row=>row.text)):pickingPlaylist
        ? playlistChoices.map(item=>item.title).concat(pickerPrevious?[qsTr("Previous page")]:[],pickerNext?[qsTr("Next page")]:[])
        : playlistMenu ? (playlistEdit==="members"?playlistDraft.map(row=>row.title)
            :playlistEdit==="delete"?[qsTr("Delete playlist")]:canEditMusic
            ? [qsTr("Play playlist"),qsTr("Edit track order"),qsTr("Rename"),qsTr("Delete…")]:[]) : trackMenu?trackActions:[]
    readonly property bool canOpenShelfOptions:menuActions && !pickingPlaylist && !playlistEdit
    readonly property var detailActions:canOpenShelfOptions?itemActions.concat([qsTr("Shelf options")]):itemActions
    // Keep queue edits on Kodi's selected stable track identity and surface its asynchronous result.
    function invokeTrackAction(index){
        if(!trackMenu || !client || readOnly || frozen || client.busy)return
        if(index===0){rememberSelection();provider.activate(client,client.selectedIndex,true,originId);details=null;return}
        if(index===3){
            playlistPicker=provider.client(widgetKey+".music-picker",{"libraryKind":"musicplaylists","libraryView":"recent"})
            if(playlistPicker)provider.refresh(playlistPicker)
            pickingPlaylist=true;trackActionIndex=0;return
        }
        if(client.appendCurrentQueue("song",details.mediaId,false,false,false,index===1)){
            trackNotice=""
            details=null
        }else trackNotice=qsTr("This song could not be queued.")
    }
    // Route saved playlists through the shared player and the existing verified playlist writer.
    function invokeMusicDetail(index){
        if(readOnly || frozen || !client || client.busy)return
        if(canOpenShelfOptions && index===itemActions.length){openShelfMenu();return}
        if(audioQueue){
            if(index===0){rememberSelection();provider.activate(client,client.selectedIndex,true,originId);details=null;return}
            const action=queueActions[index-1]
            if(action){
                pendingQueueIndex=details.queueIndex+action.direction
                queueMoveConfirmed=false
                client.moveAudioQueue(details.queueIndex,action.direction)
                details=null
            }
            return
        }
        if(pickingPlaylist){
            if(!playlistPicker || playlistPicker.busy)return
            const playlist=playlistChoices[index]
            if(playlist){client.addPlaylistEntry(playlist.playlistName,"song",details.mediaId);pickingPlaylist=false;details=null}
            else{
                if(pickerPrevious && index===playlistChoices.length)playlistPicker.previousPage()
                else if(pickerNext)playlistPicker.nextPage()
                trackActionIndex=0
            }
            return
        }
        if(!playlistMenu){invokeTrackAction(index);return}
        if(playlistEdit==="delete"){
            if(canEditMusic){client.deletePlaylist(details.playlistName);details=null;playlistEdit=""}
        }else if(index===0){
            rememberSelection();provider.activate(client,client.selectedIndex,true,originId);details=null
        }else if(index===1 && canEditMusic){
            playlistEdit="members";playlistDraft=[];trackActionIndex=0;movingPlaylistTrack=false
            loadingPlaylistTracks=true;client.loadPlaylistMembers(details.playlistName)
        }else if(index===2 && canEditMusic){
            playlistEdit="rename"
        }else if(index===3 && canEditMusic){
            playlistEdit="delete";trackActionIndex=0
        }
    }
    // Rearrange a local draft; the shared writer saves its full revision-checked order on Menu.
    function handleTrackOrder(command){
        if(command===inputManager.back){
            playlistEdit="";loadingPlaylistTracks=false;movingPlaylistTrack=false;trackActionIndex=0
        }else if(!loadingPlaylistTracks && !client.busy && playlistDraft.length){
            if(command===inputManager.confirm)movingPlaylistTrack=!movingPlaylistTrack
            else if(command===inputManager.menu){
                client.reorderPlaylist(details.playlistName,playlistDraft.map(row=>row.index))
                playlistEdit="";details=null
            }else if(command===inputManager.navigateUp || command===inputManager.navigateDown){
                const next=Math.max(0,Math.min(playlistDraft.length-1,trackActionIndex+(command===inputManager.navigateUp?-1:1)))
                if(movingPlaylistTrack && next!==trackActionIndex){
                    const draft=playlistDraft.slice()
                    const track=draft.splice(trackActionIndex,1)[0]
                    draft.splice(next,0,track);playlistDraft=draft
                }
                trackActionIndex=next
            }
        }
        return true
    }
    // A queue position alone never implies that playback is running.
    function playbackStateFor(row){
        if(row.playbackState)return row.playbackState
        if(!audioQueue || !(row.queueCurrent || row.current) || !audioPlayer?.playbackActive)return ""
        return audioPlayer.playbackTimeline?.state || ""
    }
    // Catalog ids are position-dependent, whereas the saved filename survives sorting and refresh.
    function mediaKey(item){return audioQueue?String(item.queueIndex):item.playlistName || (item.providerId || "kodi")+":"+item.mediaType+":"+item.mediaId}
    property string returnMediaKey:""
    // Geometry is transient. Store a bounded item key and viewport for playback, page and editor return.
    function focusState(){
        return {key:displayIndex>=0 && selectedContextItem?mediaKey(selectedContextItem):"",
            toolbar:toolbarIndex,x:grid.contentX,y:grid.contentY,kind:style.libraryKind,
            query:searchSurface?searchQuery:"",searchKind:searchKind,transport:transportIndex}
    }
    // Reject an old shelf kind, and wait for a pending read before resolving its item key.
    function restoreFocusState(state){
        if(!state || state.kind!==style.libraryKind || readOnly || frozen)return
        toolbarIndex=Math.max(0,Math.min(state.toolbar || 0,toolbarActions.length-1))
        if(nowPlaying){transportIndex=Math.max(0,Math.min(state.transport || 0,transportActions.length-1));return}
        if(!client)return
        if(searchSurface){searchQuery=state.query || "";searchKind=state.searchKind || searchKind}
        returnMediaKey=state.key || ""
        pendingViewport=state
        restoreShelfRow()
    }
    property var pendingViewport:null
    // Restore the scroll offset only while the same media identity is present.
    function restoreShelfRow(){
        if(!pendingViewport || !client || client.busy || retained)return
        const saved=pendingViewport
        pendingViewport=null
        const index=displayedItems.findIndex(row=>mediaKey(row)===saved.key)
        if(index<0){returnMediaKey="";return}
        client.selectIndex(index)
        Qt.callLater(()=>{
            if(!root.client || root.returnMediaKey!==saved.key || root.client.selectedIndex!==index)return
            grid.contentX=Math.max(grid.originX,Math.min(saved.x,grid.originX+Math.max(0,grid.contentWidth-grid.width)))
            grid.contentY=Math.max(grid.originY,Math.min(saved.y,grid.originY+Math.max(0,grid.contentHeight-grid.height)))
            grid.positionViewAtIndex(index,GridView.Contain)
        })
    }
    function rememberSelection(){const item=client?client.items[client.selectedIndex]:null;if(item){chosenItem=item;returnMediaKey=mediaKey(item)}}
    Connections {
        target:root.client
        ignoreUnknownSignals:true
        function onPlaylistCatalogChanged(){if(root.playlistShelf)Qt.callLater(()=>root.provider.refresh(root.client))}
        function onAudioQueueUpdated(){if(root.pendingQueueIndex>=0)root.queueMoveConfirmed=true}
        function onChanged(){
            if(!root.client || root.provider?.profileActive===false){root.refreshSnapshot=[];root.chosenItem=null;return}
            if(!root.client.busy && root.client.connected)root.refreshSnapshot=[]
            if(root.loadingPlaylistTracks && !root.client.busy){
                root.loadingPlaylistTracks=false;root.playlistDraft=root.client.playlistMembers.slice()
            }
            if(root.frozen || !root.client || root.client.busy)return
            if(root.pendingViewport){Qt.callLater(root.restoreShelfRow);return}
            if(root.pendingQueueIndex>=0){
                const moved=root.displayedItems.findIndex(item=>item.queueIndex===root.pendingQueueIndex)
                root.pendingQueueIndex=-1
                if(root.queueMoveConfirmed && moved>=0){root.returnMediaKey="";root.client.selectIndex(moved)}
                root.queueMoveConfirmed=false
            }
            if(!root.returnMediaKey)return
            const index=root.displayedItems.findIndex(i=>root.mediaKey(i)===root.returnMediaKey)
            if(index>=0 && !root.retained && root.client.connected && root.client.selectedIndex!==index)root.client.selectIndex(index)
        }
    }
    readonly property bool history:style.libraryKind==="history"
    readonly property bool music:playlistShelf || listeningChart || audioQueue || ["albums","songs","artists","musicgenres"].includes(style.libraryKind)
    readonly property bool guide:style.libraryKind==="channels"
    readonly property var actions:listeningChart
        ? [qsTr("Refresh"),qsTr("Prev"),qsTr("Next")].concat(canEditMusic
            ? [client && client.listeningEnabled?qsTr("Pause history"):qsTr("Enable history"),qsTr("Clear plays")]:[])
        :playlistShelf
        ? [qsTr("Refresh"),qsTr("Prev"),qsTr("Next"),qsTr("Recent"),qsTr("A–Z")].concat(canEditMusic?[qsTr("Save queue")]:[])
        :history?["Refresh"]:style.libraryKind==="songs"
        ? [qsTr("Refresh"),qsTr("Prev"),qsTr("Next"),qsTr("All songs"),qsTr("New songs"),qsTr("Recent plays")]
        :music || guide?["Refresh","Previous","Next"]:["Refresh","Previous","Next","All","Recent","Continue"]
    // Track rows share card presentation and include the album and runtime when Kodi supplies them.
    function artistName(item){return Array.isArray(item.artist)?item.artist.join(", "):String(item.artist || "")}
    function subtitleFor(item){
        if(setupPreview)return item.subtitle || ""
        if(history && style.historySourceBadges!==false)return item.mediaType==="app"?item.subtitle:"Kodi · "+(item.year || item.showtitle || "Viewed")
        if(guide)return item.subtitle || style.subtitle || ""
        if(!music)return item.year?String(item.year):item.showtitle || ""
        if(item.unavailable)return qsTr("Removed from this music library")
        if(item.mediaType==="playlist")return qsTr("%n track(s)", "", item.trackCount || 0)
        const artist=artistName(item)
        if(item.mediaType!=="song")return artist
        const duration=Math.floor(item.duration || 0)
        const time=duration>0?Math.floor(duration/60)+":"+String(duration%60).padStart(2,"0"):""
        const plays=listeningChart?qsTr("%n play(s) in %1 days", "", item.chartPlays || 0).arg(style.musicChartDays || 30):""
        return [item.queueCurrent?qsTr("Now playing"):"",artist,item.album,time,plays].filter(Boolean).join(" · ")
    }
    readonly property bool listMode:style.libraryLayout === "list"
    readonly property bool trackRows:listMode && style.libraryTrackRows===true
    // Single-column music rows use Up and Down; horizontal input reaches adjacent shelves.
    readonly property bool verticalMusicList:listMode && (listeningChart || audioQueue || playlistShelf || trackRows && style.libraryKind==="songs")
    readonly property bool rowMode:style.libraryLayout === "row"
    readonly property bool menuActions:style.libraryMenuActions===true
    readonly property bool squareArt:style.librarySquareArt===true && !listMode && !rowMode
        && (!client || style.libraryKind!=="albums" || client.mediaKind==="albums")
    readonly property bool chrome:!setupPreview && !needsMediaSetup && (searchSurface || style.libraryChrome!==false)
        && (!menuActions || style.libraryKind==="songs" || playlistShelf)
    readonly property var toolbarActions:searchSurface?[{label:searchQuery || qsTr("Search"),index:-1},{label:searchKind==="shows"?qsTr("TV shows"):qsTr("Movies"),index:-3},{label:qsTr("Clear"),index:-2},{label:qsTr("Retry"),index:0},{label:qsTr("Previous"),index:1},{label:qsTr("Next"),index:2}]:menuActions
        ? (style.libraryKind==="songs"?[3,4,5]:playlistShelf?[3,4]:[]).map(index=>({label:actions[index],index:index}))
        :actions.map((label,index)=>({label:label,index:index}))
    readonly property var shelfActions:actions.map((label,index)=>({label:label,index:index})).filter(row=>
        (row.index!==1 || client && client.pageStart>0)
        && (row.index!==2 || client && client.hasNextPage)
        && (!chrome || !toolbarActions.some(item=>item.index===row.index)))
    readonly property int columns:listMode ? 1 : style.libraryPosterWidth && grid.cellWidth>0
        ? Math.max(1,Math.floor(grid.width/grid.cellWidth)) : Math.max(1,style.libraryColumns || 4)
    readonly property real cardGap:(style.cardGap===undefined?16:style.cardGap)*unit
    readonly property real posterHeight:listMode?0:(style.libraryPosterHeight || 0)*unit
    readonly property real squareSize:Math.max(0,Math.min(grid.cellWidth-cardGap,posterHeight || grid.cellWidth-cardGap))
    // An opacity-only panel inherits the live palette instead of pinning a starter's colors.
    readonly property bool hasPanel:!!style.panelColor || style.panelOpacity!==undefined
    readonly property real panelInset:hasPanel?(style.padding ?? 12)*unit:chrome?5:0
    // Keep narrow shelf toolbars legible as focus moves beyond the visible buttons.
    onToolbarIndexChanged: if(toolbar.count)toolbar.positionViewAtIndex(toolbarIndex,ListView.Contain)
    signal engage()
    // Keep item identity selected while its shelf-level commands are open.
    function openShelfMenu(){
        if(client && !readOnly && !frozen){shelfMenuIndex=0;shelfMenuOpen=true}
    }
    // Header shortcuts open the same options as the shelf's own remote menu.
    function openLibraryOptions(){
        if(games && gamesLoader.item && !readOnly && !frozen)gamesLoader.item.activateTool("Game library options")
    }
    // Use the same action dispatch on the permanent filter strip and the utility menu.
    function invokeShelfMenu(index){
        const row=shelfActions[index]
        if(!row || !client || client.busy)return
        shelfMenuOpen=false
        details=null
        invoke(row.index)
    }
    function invoke(index) {
        if(!client || readOnly || frozen)return
        if(client.busy)return
        if(index===-1){enteringSearch=true;return}
        if(index===-3){searchKind=searchKind==="shows"?"movies":"shows";runSearch(searchQuery);toolbarIndex=1;return}
        if(index===-2){runSearch("");return}
        if(index===0)refreshVisible()
        else if(index===1)client.previousPage()
        else if(index===2)client.nextPage()
        else if(listeningChart && canEditMusic){
            if(index===4)historyPrompt="clear"
            else if(client.listeningEnabled)client.configureListeningHistory(false,false)
            else historyPrompt="enable"
        }
        else if(playlistShelf){
            if(index===5 && canEditMusic){playlistEdit="create"}
            else{ returnMediaKey="";client.openView("musicplaylists",index===3?"recent":"all","") }
        }
        else if(style.libraryKind==="songs")client.openView("songs",index===4?"recent":index===5?"watched":"all","")
        else client.openView(style.libraryKind || "movies",index===4?"recent":index===5?"continue":"all","")
    }
    // Enable and clear are explicit actions because the preference and events belong to this profile.
    function confirmHistoryAction(){
        if(!historyPrompt || !client || !canEditMusic || readOnly || frozen || client.busy)return
        client.configureListeningHistory(true,historyPrompt==="clear")
        historyPrompt=""
    }
    function handleCommand(command) {
        if(usingSamples && displayedItems.length){
            const step=columns
            const delta=command===inputManager.navigateRight?1:command===inputManager.navigateLeft?-1:
                !rowMode && command===inputManager.navigateDown?step:!rowMode && command===inputManager.navigateUp?-step:0
            const next=displayIndex+delta
            if(delta && next>=0 && next<displayedItems.length){sampleIndex=next;return true}
            return false
        }
        if(readOnly || frozen)return false
        if(searchKeyboard.item){searchKeyboard.item.handleCommand(command);return true}
        if(games)return gamesLoader.item?gamesLoader.item.handleCommand(command):false
        if(unifiedGuide)return guideLoader.item?guideLoader.item.handleCommand(command):false
        if(nowPlaying)return handleTransport(command)
        if(retained || canRetry){
            if(command===inputManager.confirm){refreshVisible();return true}
            return false
        }
        if(client?.busy && !displayedItems.length)return command===inputManager.confirm
        if((needsMediaSetup || emptyFilter) && !shelfMenuOpen && !details && command===inputManager.confirm){
            recoverShelf()
            return true
        }
        if(!client)return command !== inputManager.back && command !== inputManager.navigateUp
        const index=client.selectedIndex, step=columns
        if(shelfMenuOpen){
            if(command===inputManager.back || command===inputManager.menu)shelfMenuOpen=false
            else if(command===inputManager.navigateUp)shelfMenuIndex=Math.max(0,shelfMenuIndex-1)
            else if(command===inputManager.navigateDown)shelfMenuIndex=Math.min(shelfActions.length-1,shelfMenuIndex+1)
            else if(command===inputManager.confirm)invokeShelfMenu(shelfMenuIndex)
            return true
        }
        if(historyPrompt){
            if(command===inputManager.back)historyPrompt=""
            else if(command===inputManager.confirm)confirmHistoryAction()
            return true
        }
        if(playlistKeyboard.item){playlistKeyboard.item.handleCommand(command);return true}
        if(playlistEdit==="members")return handleTrackOrder(command)
        if(command===inputManager.back){
            if(pickingPlaylist || playlistEdit==="delete"){pickingPlaylist=false;playlistEdit="";trackActionIndex=0;return true}
            if(details){details=null;return true}if(client.goBack())return true;return false
        }
        if(trackMenu || playlistMenu){
            if(command===inputManager.navigateUp)trackActionIndex=Math.max(0,trackActionIndex-1)
            else if(command===inputManager.navigateDown)trackActionIndex=Math.max(0,Math.min(detailActions.length-1,trackActionIndex+1))
            else if(command===inputManager.confirm && detailActions.length)invokeMusicDetail(trackActionIndex)
            return true
        }
        if(details){if(command===inputManager.confirm || !guide && !music && command===inputManager.navigateRight){rememberSelection();provider.activate(client,index,command!==inputManager.navigateRight,originId);details=null}return true}
        if(command===inputManager.menu && menuActions && (index<0 || !trackRows)){openShelfMenu();return true}
        if(command===inputManager.menu && index>=0 && !client.items[index].unavailable){trackActionIndex=0;trackNotice="";chosenItem=client.items[index];details=chosenItem;return true}
        if(index<0){
            if(command===inputManager.navigateUp || command===inputManager.navigateDown && !displayedItems.length
                || command===inputManager.navigateLeft && toolbarIndex===0
                || command===inputManager.navigateRight && (!chrome || toolbarIndex>=toolbarActions.length-1))return false
            if(command===inputManager.navigateLeft)toolbarIndex=Math.max(0,toolbarIndex-1)
            else if(command===inputManager.navigateRight)toolbarIndex=Math.min(Math.max(0,toolbarActions.length-1),toolbarIndex+1)
            else if(command===inputManager.navigateDown)client.selectIndex(0)
            else if(command===inputManager.confirm){
                if(toolbarActions[toolbarIndex])invoke(toolbarActions[toolbarIndex].index)
                else if(menuActions)openShelfMenu()
            }
            return true
        }
        if(command===inputManager.confirm){rememberSelection();provider.activate(client,index,true,originId);return true}
        if(command===inputManager.navigateUp){if(!chrome && (rowMode || index<step))return false;returnMediaKey="";client.selectIndex(index<step?-1:index-step);return true}
        if(command===inputManager.navigateDown){if(rowMode||index+step>=root.displayedItems.length)return false;returnMediaKey="";client.selectIndex(index+step);return true}
        if(verticalMusicList && (command===inputManager.navigateLeft || command===inputManager.navigateRight))return false
        if(command===inputManager.navigateLeft){if(index===0 || squareArt && index%step===0)return false;returnMediaKey="";client.selectIndex(index-1);return true}
        if(command===inputManager.navigateRight){if(index+1>=root.displayedItems.length || squareArt && (index+1)%step===0)return false;returnMediaKey="";client.selectIndex(index+1);return true}
        return false
    }
    // Keep the last view legible but intercept stale clicks until the owner confirms a new result.
    Rectangle {
        id:retryStrip
        z:3;anchors.left:parent.left;anchors.right:parent.right;anchors.bottom:parent.bottom
        visible:root.canRetry || root.retained || !!root.client?.busy && !root.readOnly && !root.frozen && root.displayedItems.length>0
        height:Math.min(parent.height,Math.max(44*root.unit,retryText.implicitHeight+12*root.unit))
        color:root.runtimeStyle.surfaceColor || emptyPalette.surface
        border.width:root.canRetry && (root.engaged || root.highlighted)?3:0
        border.color:root.runtimeStyle.focusColor || emptyPalette.focus
        Accessible.role:root.canRetry?Accessible.Button:Accessible.StaticText
        Accessible.name:retryText.text
        Accessible.onPressAction:if(root.canRetry)root.refreshVisible()
        Text {
            id:retryText;anchors.centerIn:parent;width:parent.width-20*root.unit
            horizontalAlignment:Text.AlignHCenter;textFormat:Text.PlainText;wrapMode:Text.WordWrap
            maximumLineCount:2;elide:Text.ElideRight;font.pixelSize:16*root.unit;color:root.runtimeStyle.labelColor || emptyPalette.text
            text:root.canRetry?(root.retained?qsTr("Offline · Showing previous results · OK to retry"):qsTr("OK to retry · %1").arg(root.client?.status || qsTr("Library unavailable"))):
                qsTr("Refreshing…")
        }
    }
    MouseArea {anchors.fill:parent;z:3;enabled:retryStrip.visible;onClicked:if(root.canRetry){root.engage();root.refreshVisible()}}
    // Empty shelves still need a visible focus stop. A populated shelf puts focus on its active control instead.
    Rectangle { objectName:"libraryEmptyFocus"; anchors.fill:parent; color:"transparent"; radius:root.runtimeStyle.radius || 12; border.width:(root.engaged || root.highlighted) && !root.displayedItems.length && !root.hasSong?Math.max(2,root.runtimeStyle.focusWidth || 2):0; border.color:root.runtimeStyle.focusColor || root.appearance.focusColor || "#C994A5";z:1 }
    Rectangle {
        id:nowPlayingSurface
        objectName:"musicNowPlaying";visible:root.nowPlaying
        anchors.fill:parent;radius:root.style.radius ?? 12
        color:root.style.surfaceColor || root.appearance.surfaceColor || "#202126"
        border.width:!root.hasSong && (root.engaged || root.highlighted)?root.style.focusWidth ?? 2:0
        border.color:root.style.focusColor || root.appearance.focusColor || "#C994A5"
        Row {
            anchors.centerIn:parent
            spacing:10*root.unit
            visible:!root.hasSong && !(root.usingSamples && root.sampleItems.length)
            Text {
                anchors.verticalCenter:parent.verticalCenter
                text:"♪"
                color:root.style.focusColor || root.appearance.focusColor || "#C994A5"
                font.pixelSize:Math.min(26*root.unit,root.height*.44)
            }
            Text {
                anchors.verticalCenter:parent.verticalCenter
                text:qsTr("Choose a song to play")
                color:root.appearance.mutedColor || root.appearance.textColor || "white"
                font.pixelSize:Math.min((root.style.labelSize || 18)*root.unit,root.height*.32)
            }
        }
        Row {
            visible:root.hasSong || root.usingSamples && root.sampleItems.length>0
            anchors.fill:parent;anchors.margins:Math.min(12*root.unit,root.height*.10);spacing:12*root.unit
            ArtworkImage {
                id:currentSongArt
                visible:width>0
                width:root.songArtwork && root.songArtwork.source?Math.min(height,parent.width*.22):0
                height:parent.height;source:root.songArtwork?root.songArtwork.source:""
                fit:root.style.artFit || "cover";radius:nowPlayingSurface.radius
            }
            Column {
                width:parent.width-(currentSongArt.width?currentSongArt.width+parent.spacing:0)
                height:parent.height;spacing:Math.min(6*root.unit,height*.05)
                Text {
                    width:parent.width;textFormat:Text.PlainText;elide:Text.ElideRight
                    text:root.hasSong?root.songTimeline.title || qsTr("Opening track…")
                        :root.usingSamples && root.sampleItems.length?root.sampleItems[0].title:""
                    color:root.style.labelColor || root.appearance.textColor || "white"
                    font.pixelSize:Math.min((root.style.labelSize || 24)*root.unit,parent.height*.4)
                }
                Rectangle {
                    width:parent.width;height:5*root.unit;radius:height/2
                    visible:root.hasSong && root.songTimeline.duration>0
                    color:root.appearance.mutedColor || "#888888"
                    Rectangle {
                        height:parent.height;radius:height/2
                        width:parent.width*Math.min(1,Math.max(0,(root.songTimeline.position || 0)/(root.songTimeline.duration || 1)))
                        color:root.style.focusColor || root.appearance.focusColor || "#C994A5"
                    }
                }
                Row {
                    width:parent.width;height:Math.max(0,Math.min(42*root.unit,parent.height*.45));spacing:5*root.unit
                    visible:root.hasSong
                    Repeater {
                        model:root.transportActions
                        delegate:Rectangle {
                            required property var modelData
                            required property int index
                            width:Math.max(0,(parent.width-(root.transportActions.length-1)*parent.spacing)/root.transportActions.length)
                            height:parent.height;radius:Math.min(nowPlayingSurface.radius,8*root.unit)
                            color:root.appearance.surfaceColor || "#202126"
                            border.width:(root.engaged || root.highlighted) && index===root.transportIndex?2:0
                            border.color:root.style.focusColor || root.appearance.focusColor || "#C994A5"
                            Text {
                                anchors.centerIn:parent;width:Math.max(0,parent.width-8*root.unit)
                                horizontalAlignment:Text.AlignHCenter;textFormat:Text.PlainText;elide:Text.ElideRight
                                text:modelData.text;color:root.style.labelColor || root.appearance.textColor || "white"
                                opacity:modelData.enabled?1:.5;font.pixelSize:Math.min(16*root.unit,parent.height*.5)
                            }
                            MouseArea {
                                anchors.fill:parent;enabled:modelData.enabled && !root.readOnly && !root.frozen
                                onClicked:{root.engage();root.transportIndex=index;root.invokeTransport(index)}
                            }
                        }
                    }
                }
            }
        }
    }
    Rectangle {
        anchors.fill:parent;visible:!!(root.runtimeStyle.surfaceColor || root.hasPanel) && !root.nowPlaying
        color:root.runtimeStyle.surfaceColor || root.style.panelColor || emptyPalette.surface;opacity:root.runtimeStyle.surfaceOpacity ?? root.style.panelOpacity ?? 1
        radius:root.style.radius ?? 14
    }
    Column {
        visible:!root.games && !root.unifiedGuide && !root.nowPlaying
        anchors.fill:parent; anchors.margins:root.panelInset; spacing:root.chrome?5:0
        Text {
            id:shelfLabel
            visible:!root.sectionLabel && root.style.libraryShowLabel===true
            width:parent.width
            height:visible?implicitHeight+8*root.unit:0
            text:root.style.visibleLabel || (root.listeningChart
                ? qsTr("%1 · %2 days").arg(root.shelfName).arg(root.style.musicChartDays || 30) : root.shelfName)
            textFormat:Text.PlainText; elide:Text.ElideRight
            color:root.style.labelColor || root.appearance.headingColor || root.appearance.textColor || "white"
            font.pixelSize:22*root.unit; font.weight:Font.DemiBold
            Text {
                visible:root.menuActions && !root.readOnly && !root.frozen
                anchors.right:parent.right;anchors.top:parent.top;width:36*root.unit
                horizontalAlignment:Text.AlignHCenter
                text:"⋯";color:shelfLabel.color;font.pixelSize:22*root.unit
                Accessible.role:Accessible.Button;Accessible.name:qsTr("Shelf options")
                Accessible.onPressAction:{root.engage();root.openShelfMenu()}
                MouseArea {anchors.fill:parent;onClicked:{root.engage();root.openShelfMenu()}}
            }
        }
        ListView {
            id:toolbar
            visible:root.chrome;width:parent.width; height:visible?34*root.unit:0; spacing:5
            orientation:ListView.Horizontal;clip:true;interactive:false
            model:visible?root.toolbarActions:[]
                delegate:Rectangle {
                    required property int index; required property var modelData
                    readonly property bool filterActive:root.menuActions && root.client && root.client.viewKind===
                        (root.playlistShelf?(modelData.index===3?"recent":"all"):
                            modelData.index===4?"recent":modelData.index===5?"watched":"all")
                    width:root.searchSurface?Math.max(120*root.unit,toolbar.width/toolbar.count-toolbar.spacing):root.menuActions?buttonText.implicitWidth+22*root.unit:
                        Math.max(buttonText.implicitWidth+14*root.unit,(toolbar.width-(toolbar.count-1)*toolbar.spacing)/Math.max(1,toolbar.count))
                    height:toolbar.height;radius:root.menuActions?height/2:8
                    color:root.menuActions?(filterActive?root.appearance.selectedColor || "#EADDF4":"transparent"):
                        root.appearance.surfaceColor || "#202126"
                    border.width:(root.engaged || root.highlighted) && root.client && root.client.selectedIndex<0 && root.toolbarIndex===index?2:0;border.color:root.appearance.focusColor || "#C994A5"
                    Text {id:buttonText;width:Math.max(0,parent.width-8);horizontalAlignment:Text.AlignHCenter;elide:Text.ElideRight;textFormat:Text.PlainText; anchors.centerIn:parent;text:modelData.label;color:root.appearance.textColor || "#F5F1F3";font.pixelSize:13*(root.appearance.typographyScale || 1);font.weight:parent.filterActive?Font.DemiBold:Font.Normal }
                    MouseArea { anchors.fill:parent;onClicked:{root.engage();if(root.client)root.client.selectIndex(-1);root.toolbarIndex=index;root.invoke(modelData.index)} }
                }
        }
        GridView {
            id:grid; objectName:"pageLibraryGrid";width:parent.width
            height:Math.max(0,Math.min(parent.height, (root.style.libraryShelfHeight || 0)*root.unit || parent.height)
                - shelfLabel.height - (root.chrome?toolbar.height+22*root.unit:0));clip:true
            flow:root.rowMode?GridView.FlowTopToBottom:GridView.FlowLeftToRight
            cellWidth:!root.listMode && root.style.libraryPosterWidth
                ? Math.min(width,root.style.libraryPosterWidth*root.unit+root.cardGap) : width/(root.listMode?1:Math.max(1,root.style.libraryColumns || 4))
            cellHeight:root.squareArt?root.squareSize+48*root.unit+root.cardGap/2:
                root.listMode?(root.trackRows?58*root.unit:78):root.rowMode?height:root.posterHeight
                ? root.posterHeight+root.cardGap+(58+(root.style.reflection===true?(root.style.reflectionHeight===undefined?30:root.style.reflectionHeight):0))*root.unit
                : Math.max(140,root.style.artHeight || 230)
            model:root.displayedItems;currentIndex:root.displayIndex;highlightRangeMode:GridView.ApplyRange;highlightMoveDuration:0
            delegate:Item {
                id:libraryEntry
                required property int index;required property var modelData
                width:grid.cellWidth;height:grid.cellHeight
                readonly property bool focusedRow:(root.engaged || root.highlighted) && (root.displayIndex)===index
                readonly property string playback:root.playbackStateFor(modelData)
                readonly property var rowStyle:ComponentStates.resolve(root.style,ComponentStates.media(modelData)
                    .concat([playback,focusedRow?"focused":"",rowPointer.hovered?"hovered":""]))
                HoverHandler {id:rowPointer}
                readonly property var art: {
                    if (root.setupPreview)
                        return null
                    const revision=root.provider ? root.provider.revision : 0
                    return root.provider && !root.usingSamples && !root.listMode
                        ? root.provider.artwork(modelData.mediaType,modelData.mediaId) : null
                }
                HomeCard {
                    visible:!root.trackRows && !root.squareArt
                    objectName:"libraryCard-"+index
                    anchors.fill:parent
                    anchors.leftMargin:Math.min(parent.width/2,root.cardGap/2)
                    anchors.rightMargin:anchors.leftMargin
                    anchors.topMargin:root.rowMode?0:anchors.leftMargin
                    anchors.bottomMargin:anchors.topMargin
                    unit:root.unit; artworkHeightOverride:root.posterHeight; outlineOverArtwork:true
                    item:({runtimeStates:ComponentStates.media(modelData).concat(root.runtimeStates.filter(token=>token!=="focused")),
                        current:!!(modelData.current || modelData.queueCurrent),name:(root.listeningChart && modelData.chartRank?modelData.chartRank+". ":"")+(modelData.title || modelData.label || "Untitled"),logoSource:modelData.mediaType==="app"?modelData.logoSource || "":parent.art?parent.art.source:"",designState:libraryEntry.playback || "",presentation:Object.assign({},root.style,{visibleLabel:undefined,variant:root.style.libraryCardStyle || (root.listMode?"summary":"media"),subtitle:root.subtitleFor(modelData),progress:modelData.resume && modelData.resume.total>0?modelData.resume.position/modelData.resume.total:undefined})})
                    appearance:root.appearance;selected:libraryEntry.focusedRow
                    onActivated:{root.engage();if(root.client && !root.readOnly && !root.frozen){root.returnMediaKey="";root.client.selectIndex(index);root.rememberSelection();root.provider.activate(root.client,index,true,root.originId)}}
                }
                Item {
                    visible:root.squareArt;width:root.squareSize;anchors.horizontalCenter:parent.horizontalCenter
                    height:squareContent.implicitHeight
                    Accessible.role:Accessible.Button;Accessible.name:modelData.title || modelData.label || ""
                    Column {
                        id:squareContent
                        width:parent.width
                        spacing:4*root.unit
                    Item {
                        width:parent.width;height:width
                        ArtworkImage {
                            anchors.fill:parent
                            source:libraryEntry.art?libraryEntry.art.source:"";fit:root.style.artFit || "cover"
                            radius:root.style.radius ?? 10*root.unit
                        }
                        Rectangle {
                            anchors.fill:parent;color:"transparent";radius:root.style.radius ?? 10*root.unit
                            border.width:libraryEntry.focusedRow?(root.style.focusWidth ?? 3)*root.unit:0
                            border.color:root.style.focusColor || root.appearance.focusColor || "#795689"
                        }
                    }
                    Text {
                        width:parent.width;elide:Text.ElideRight;textFormat:Text.PlainText
                        text:modelData.title || modelData.label || "";font.weight:Font.DemiBold
                        font.pixelSize:(root.style.labelSize || 17)*root.unit
                        color:root.style.labelColor || root.appearance.textColor || "white"
                    }
                    Text {
                        width:parent.width;visible:!!text;elide:Text.ElideRight;textFormat:Text.PlainText
                        text:root.artistName(modelData);font.pixelSize:13*root.unit
                        color:root.appearance.mutedColor || "#51455D"
                    }
                    }
                    MouseArea {
                        anchors.fill:parent;enabled:!!root.client && !root.readOnly && !root.frozen
                        onClicked:{root.engage();root.returnMediaKey="";root.client.selectIndex(index);root.rememberSelection();root.provider.activate(root.client,index,true,root.originId)}
                    }
                }
                Rectangle {
                    visible:root.trackRows;anchors.fill:parent;anchors.margins:2*root.unit;radius:8*root.unit
                    color:libraryEntry.rowStyle.surfaceColor || (parent.focusedRow || modelData.queueCurrent || modelData.current?emptyPalette.selected:"transparent")
                    border.color:libraryEntry.rowStyle.focusColor || emptyPalette.focus
                    border.width:parent.focusedRow?Math.max(2,libraryEntry.rowStyle.focusWidth || 2):rowPointer.hovered?1:0
                    Accessible.role:Accessible.Button
                    Accessible.name:[modelData.title || modelData.label,libraryEntry.playback,modelData.queueCurrent?qsTr("Current track"):""].filter(Boolean).join(", ")
                    readonly property string rank:root.listeningChart && modelData.chartRank?String(modelData.chartRank):""
                    readonly property string count:root.listeningChart?(modelData.chartPlays===1?qsTr("1 play"):qsTr("%1 plays").arg(modelData.chartPlays || 0))
                        :modelData.mediaType==="playlist"?qsTr("%1 tracks").arg(modelData.trackCount || 0):""
                    Row {
                        anchors.fill:parent;anchors.leftMargin:10*root.unit;anchors.rightMargin:10*root.unit;spacing:10*root.unit
                        Text {id:trackRank;visible:!!parent.parent.rank;width:visible?20*root.unit:0;anchors.verticalCenter:parent.verticalCenter;text:parent.parent.rank;color:root.appearance.mutedColor || "#51455D";font.pixelSize:16*root.unit}
                        Column {
                            width:Math.max(0,parent.width-trackRank.width-trackCount.width-parent.spacing*(Number(trackRank.visible)+Number(trackCount.visible)))
                            anchors.verticalCenter:parent.verticalCenter;spacing:3*root.unit
                            Text {width:parent.width;elide:Text.ElideRight;textFormat:Text.PlainText;text:modelData.title || modelData.label || "";color:libraryEntry.rowStyle.labelColor || emptyPalette.text;font.pixelSize:(libraryEntry.rowStyle.labelSize || 17)*root.unit;font.weight:Font.DemiBold}
                            Text {width:parent.width;visible:!!text;elide:Text.ElideRight;textFormat:Text.PlainText
                                text:root.listeningChart?root.artistName(modelData):modelData.mediaType==="playlist"?"":root.subtitleFor(modelData)
                                color:root.appearance.mutedColor || "#51455D";font.pixelSize:13*root.unit}
                        }
                        Text {id:trackCount;visible:!!parent.parent.count;width:visible?implicitWidth:0;anchors.verticalCenter:parent.verticalCenter;text:parent.parent.count;color:root.appearance.mutedColor || "#51455D";font.pixelSize:13*root.unit}
                    }
                    MouseArea {anchors.fill:parent;enabled:!!root.client && !root.readOnly && !root.frozen
                        onClicked:{root.engage();root.returnMediaKey="";root.client.selectIndex(index);root.rememberSelection();root.provider.activate(root.client,index,true,root.originId)}}
                }
            }
            Text {textFormat:Text.PlainText; anchors.centerIn:parent;width:parent.width-20;wrapMode:Text.WordWrap;horizontalAlignment:Text.AlignHCenter;visible:!grid.count && !root.needsMediaSetup && !root.emptyFilter && !root.canRetry;text:root.client && root.client.busy?qsTr("Loading…"):root.searchSurface && root.searchQuery && root.client && root.client.connected?qsTr("No results for “%1”. Choose Search or Clear.").arg(root.searchQuery):root.client?root.client.status:"";color:root.appearance.mutedColor || "#AAA5AF";font.pixelSize:17 }
            Rectangle {
                anchors.centerIn:parent
                visible:root.needsMediaSetup || root.emptyFilter
                width:Math.min(parent.width,addLabel.implicitWidth+40*root.unit)
                height:Math.min(parent.height,addLabel.implicitHeight+22*root.unit)
                radius:height/2

                color:emptyPalette.surface
                border.color:emptyPalette.focus
                border.width:root.highlighted || root.engaged ? 3 : 0
                Accessible.role:Accessible.Button
                Accessible.name:addLabel.text
                Accessible.onPressAction:root.recoverShelf()
                Text {
                    id:addLabel
                    anchors.centerIn:parent
                    text:root.emptyFilter?qsTr("No matches · Clear filters"):qsTr("Add media")
                    color:emptyPalette.text
                    font.pixelSize:17*root.unit*(root.appearance.typographyScale || 1)
                }
                MouseArea {anchors.fill:parent;onClicked:{root.engage();root.recoverShelf()}}
            }
        }
        Text {visible:!root.setupPreview && (root.usingSamples || !root.needsMediaSetup && root.chrome && (!root.hasPanel || root.client && !!root.client.playlistStatus));textFormat:Text.PlainText; width:parent.width;elide:Text.ElideRight;text:root.usingSamples?"Design samples · not your library or viewing history":root.readOnly?"Read-only Kodi preview · playback and refresh are intercepted":root.music && root.client && root.client.playlistStatus?root.client.playlistStatus:(root.client?root.client.status:"")+" · OK enters / plays · Menu details · Back leaves widget";color:root.appearance.mutedColor || "#AAA5AF";font.pixelSize:12 }
    }
    Rectangle {
        anchors.fill:parent;visible:!root.games && !root.unifiedGuide && !!root.details;color:root.appearance.surfaceColor || "#202126";radius:12
        Column { anchors.fill:parent;anchors.margins:22;spacing:12
            Text {textFormat:Text.PlainText; text:root.details?root.details.title || "":"";color:root.appearance.textColor || "white";font.pixelSize:24;width:parent.width;elide:Text.ElideRight }
            Text {textFormat:Text.PlainText; text:root.pickingPlaylist?(root.detailActions.length?qsTr("Choose a music playlist"):qsTr("No saved music playlists")):root.playlistEdit==="delete"?qsTr("Delete this saved playlist?"):root.trackMenu || root.playlistMenu?root.subtitleFor(root.details):root.details?root.details.plot || "No description supplied by Kodi.":"";color:root.appearance.mutedColor || "#AAA5AF";font.pixelSize:17;width:parent.width;wrapMode:Text.WordWrap;maximumLineCount:Math.max(1,Math.floor((root.height-130)/22));elide:Text.ElideRight }
            ListView {
                width:parent.width;height:Math.min(contentHeight,Math.max(0,root.height-135*root.unit))
                clip:true;currentIndex:root.trackActionIndex;highlightFollowsCurrentItem:true
                model:root.detailActions
                delegate:Text {
                    required property int index
                    required property string modelData
                    text:modelData;textFormat:Text.PlainText;width:parent.width
                    color:index===root.trackActionIndex?root.appearance.focusColor || "#C994A5":root.appearance.textColor || "white"
                    font.bold:index===root.trackActionIndex;font.pixelSize:18*root.unit
                    MouseArea {anchors.fill:parent;onClicked:{root.trackActionIndex=parent.index;if(root.playlistEdit!=="members")root.invokeMusicDetail(parent.index)}}
                }
            }
            Text {textFormat:Text.PlainText; text:root.playlistEdit==="members"
                ? (root.loadingPlaylistTracks?qsTr("Loading tracks…"):root.playlistDraft.length
                    ? (root.movingPlaylistTrack?qsTr("Up / Down moves track · Confirm drops · Menu saves"):qsTr("Confirm picks up track · Menu saves · Back cancels"))
                    :root.client.playlistStatus)
                :root.trackMenu?root.trackNotice || qsTr("Back closes"):root.guide?"Confirm watches channel · Back closes":root.music?"Confirm opens selection · Back closes":"OK resume / browse · Right restart · Back close";color:root.appearance.focusColor || "#C994A5";font.pixelSize:15 }
        }
        MouseArea { anchors.right:parent.right;anchors.top:parent.top;width:80;height:40;onClicked:root.handleCommand(inputManager.back);Text {textFormat:Text.PlainText;anchors.centerIn:parent;text:"Back";color:root.appearance.textColor || "white"} }
    }
    Rectangle {
        anchors.fill:parent;visible:!!root.historyPrompt;z:2
        color:root.appearance.surfaceColor || "#202126";radius:12
        Column {
            anchors.fill:parent;anchors.margins:22;spacing:12
            Text {
                width:parent.width;wrapMode:Text.WordWrap;textFormat:Text.PlainText
                font.pixelSize:20*root.unit;color:root.appearance.textColor || "white"
                text:root.historyPrompt==="clear"
                    ?qsTr("Clear the song listening history for this profile?")
                    :qsTr("Track listens on this profile? A song counts after you hear 30 seconds or half the track, whichever comes first.")
            }
            Text {
                text:qsTr("Confirm continues · Back cancels");font.pixelSize:16*root.unit
                color:root.appearance.focusColor || "#C994A5"
                MouseArea {anchors.fill:parent;onClicked:root.confirmHistoryAction()}
            }
        }
    }
    Rectangle {
        objectName:"libraryShelfOptions"
        anchors.fill:parent;visible:root.shelfMenuOpen;z:3
        color:root.style.panelColor || root.appearance.surfaceColor || "#202126";radius:root.style.radius ?? 12
        Column {
            anchors.fill:parent;anchors.margins:14*root.unit;spacing:8*root.unit
            Text {
                width:parent.width;textFormat:Text.PlainText;elide:Text.ElideRight
                text:qsTr("%1 options").arg(root.shelfName);font.pixelSize:21*root.unit;font.weight:Font.DemiBold
                color:root.appearance.textColor || "white"
            }
            ListView {
                model:root.shelfActions;currentIndex:root.shelfMenuIndex;clip:true
                width:parent.width;height:Math.max(0,parent.height-38*root.unit)
                delegate:Rectangle {
                    required property int index
                    required property var modelData
                    width:ListView.view.width;height:40*root.unit;radius:8*root.unit
                    color:index===root.shelfMenuIndex?root.appearance.selectedColor || "#EADDF4":"transparent"
                    border.width:index===root.shelfMenuIndex?2:0
                    border.color:root.style.focusColor || root.appearance.focusColor || "#795689"
                    Text {
                        anchors.verticalCenter:parent.verticalCenter;anchors.left:parent.left;anchors.leftMargin:10*root.unit
                        width:parent.width-20*root.unit;text:modelData.label;textFormat:Text.PlainText;elide:Text.ElideRight
                        font.pixelSize:17*root.unit;color:root.appearance.textColor || "white"
                    }
                    MouseArea {anchors.fill:parent;onClicked:root.invokeShelfMenu(index)}
                }
            }
        }
    }
    Loader {
        id:searchKeyboard;parent:root.keyboardHost || root;z:910;anchors.fill:parent;active:root.searchSurface && root.enteringSearch && !root.readOnly && !root.frozen
        onLoaded:item.value=root.searchQuery
        sourceComponent:OnScreenKeyboard {
            appearance:root.appearance;maximumLength:80
            onCanceled:root.cancelSearch()
            onAccepted:value=>root.runSearch(value)
        }
    }
    Loader {
        id:playlistKeyboard;z:2;anchors.fill:parent
        active:root.playlistEdit==="create" || root.playlistEdit==="rename"
        onLoaded:item.value=root.playlistEdit==="rename" && root.details?root.details.title:""
        sourceComponent:OnScreenKeyboard {
            appearance:root.appearance;maximumLength:80
            onCanceled:root.playlistEdit=""
            onAccepted:text=>{
                if(!text.trim() || !root.client || root.client.busy)return
                if(root.playlistEdit==="rename" && root.details){
                    root.client.renamePlaylistTitle(root.details.playlistName,text.trim());root.details=null
                }else root.client.saveQueue(text.trim())
                root.playlistEdit=""
            }
        }
    }
    Loader {
        id:guideLoader;anchors.fill:parent;active:root.unifiedGuide
        sourceComponent:GuideWidget {
            provider:root.provider
            options:typeof homeLayout!=="undefined"?homeLayout.studioOptions.guide:({})
            controller:typeof guideController!=="undefined"?guideController:null
            dispatcher:typeof actionDispatcher!=="undefined"?actionDispatcher:null
            originId:root.originId;style:root.style;appearance:root.appearance;engaged:root.engaged;readOnly:root.readOnly || root.frozen
            onEngage:root.engage()
        }
    }
    Loader {
        id:gamesLoader;anchors.fill:parent;active:root.games
        anchors.margins:root.games && root.menuActions?root.panelInset:0
        sourceComponent:GamesLibraryWidget {
            library:typeof gameLibrary!=="undefined"?gameLibrary:null
            dispatcher:typeof actionDispatcher!=="undefined"?actionDispatcher:null
            providerStatus:typeof sessionManager!=="undefined"?sessionManager.steamProviderState:({})
            recoveryStatuses:typeof sessionManager!=="undefined"?sessionManager.steamRecoveryStatuses:({})
            sessions:typeof sessionManager!=="undefined"?sessionManager:null
            originId:root.originId
            optionsInHeader:root.optionsInHeader
            style:root.style;appearance:root.appearance
            engaged:root.engaged;readOnly:root.readOnly || root.frozen
            onEngage:root.engage()
        }
    }
}
