import QtQuick

Rectangle {
    id: root
    SurfacePalette { id: shell; appearance: root.appearance }
    objectName:"libraryBrowseControls"
    property var provider:null
    property var appearance:({})
    property var playlistShelfLayout: typeof homeLayout !== "undefined" ? homeLayout : null
    property string pendingPlaylistName:""
    property string savedPlaylistFile:""
    readonly property var playlistCatalog:(mode==="playlists" || mode==="smartEditor" || mode==="addPlaylistMember" || playlistManageMode.length>0) && provider && provider.playlistCatalog?provider.playlistCatalog():null
    readonly property bool audioQueue: ["songs", "albums", "artists", "musicgenres"].includes(kodiMedia.mediaKind)
    readonly property var memberLists: playlistCatalog ? playlistCatalog.items.filter(row => /\.m3u8?$/i.test(row.playlistName)) : []
    property bool refreshPlaylistPending: false
    property bool loadingMembers: false
    property var memberDraft: []
    property var memberBaseline: []
    property string memberPlaylistName: ""
    property bool memberSavePending: false
    property bool memberReloadRequired: false
    property var pendingRemoval: null
    property int movingMember: -1
    property int sortIndex: 0
    property bool sortDescending: false
    property int playlistSortIndex: 0
    property bool playlistSortDescending: false
    property bool watchFilter: false
    property int browseSortIndex: 0
    property bool browseDescending: false
    property bool browseWatchedOnly: false
    property string browseNotice: ""
    property var browseFacets: ({})
    property string browseFacetKey: ""
    property int browseFacetReturnIndex: 0
    property var browseFacetValues: []
    readonly property var browseFacetChoices: kodiMedia.mediaKind === "movies" ? [
        {key:"genre", label:qsTr("Genre")}, {key:"actor", label:qsTr("Actor")},
        {key:"director", label:qsTr("Director")}, {key:"studio", label:qsTr("Studio")},
        {key:"year", label:qsTr("Year")}
    ] : []
    readonly property bool browseCanFilterWatched: ["movies", "episodes"].includes(kodiMedia.mediaKind)
    readonly property var browseSortKeys: [""].concat(kodiMedia.mediaKind === "episodes"
        ? ["title", "dateadded", "lastplayed", "episode", "rating", "time", "playcount"]
        : kodiMedia.mediaKind === "movies" ? ["title", "year", "dateadded", "lastplayed", "rating", "time", "playcount"]
        : ["title", "year", "dateadded", "rating"])
    readonly property var sortKeys: ["title","year","dateadded","lastplayed","episode","track"]
    readonly property var sortLabels: ["Title","Year","Date added","Last played","Episode","Track"]
    onSortIndexChanged: applySort()
    onSortDescendingChanged: applySort()
    onWatchFilterChanged: applyWatchFilter()
    function applySort() {
        if (kodiMedia) kodiMedia.setSort(sortKeys[sortIndex], sortDescending ? "descending" : "ascending")
    }
    function applyWatchFilter() {
        if (kodiMedia) kodiMedia.setWatchFilter(watchFilter)
    }
    // Keep smart-playlist order private until Save and omit the audio-only track sort.
    function playlistOperationRows() {
        if(playlistManageMode==="sortPlaylist")return sortLabels.slice(0, 5).map((label,i)=>(playlistSortIndex===i?"● ":"")+label).concat(["Direction · "+(playlistSortDescending?"descending":"ascending"),"Save order","Cancel"])
        if(pendingRemoval)return [qsTr("Cancel"),qsTr("Remove %1 from playlist").arg(pendingRemoval.title)]
        return [memberReloadRequired ? qsTr("Reload saved order · discard this draft") : qsTr("Save complete order"),"Cancel · keep saved order"].concat(memberDraft.map((row,i)=>(movingMember===i?"Moving · ":"")+(i+1)+" · "+row.title))
    }
    function finishPlaylist() { mode="playlists";playlistManageMode="";pendingPlaylistFile="";selectedIndex=0;loadingMembers=false;movingMember=-1 }
    // Identify saved shelves by Kodi filename so duplicate display titles cannot create false warnings.
    function playlistShelfNames(filename) {
        if (!playlistShelfLayout || !filename) return []
        const pages = [{name: playlistShelfLayout.rootPageName, layout: playlistShelfLayout}]
            .concat(playlistShelfLayout.pages || [])
        const matches = []
        for (const page of pages) {
            for (const component of page.layout?.components || []) {
                const presentation = component.presentation || {}
                if (component.type === "library" && presentation.libraryView === "playlist"
                        && presentation.libraryValue === filename) {
                    const name = component.name || qsTr("Library shelf")
                    matches.push(page.name ? qsTr("%1 · %2").arg(page.name).arg(name) : name)
                }
            }
        }
        return matches
    }
    // Keep the consequences visible within a bounded TV dialog even with many references.
    function playlistDeleteHelp() {
        if (!playlistItem) return qsTr("This playlist is no longer available.")
        const shelves = playlistShelfNames(playlistItem.playlistName)
        const summary = qsTr("Deleting this Kodi playlist keeps your media files.")
        if (!shelves.length) return summary
        const names = shelves.slice(0, 3).join(", ")
        const affected = shelves.length > 3
            ? qsTr("Shelves will lose this source, including %1 (%n more).", "", shelves.length - 3).arg(names)
            : qsTr("These shelves will lose this source. %1").arg(names)
        return summary + "\n" + affected
    }
    function playlistHelp() {
        if(playlistManageMode==="reorderMembers")return movingMember>=0?"Up/Down moves the selected item in the draft. Confirm accepts this move; Back restores the order before this move.":"Confirm moves a member. Menu reviews removal. Back leaves saved order unchanged."
        if(playlistManageMode==="sortPlaylist")return "Choose sort field and direction, then Save. Back keeps the existing order. Episode order is available for episode playlists."
        if(playlistManageMode==="renamePlaylist")return "Enter a new filename with the same extension. Collisions keep both saved playlists. Back cancels."
        if(mode==="titlePlaylist")return qsTr("Change the displayed title. Shelves keep using the same Kodi playlist.")
        if(playlistManageMode==="restoreQueue")return playlistItem
            ? qsTr("%1 replaces the current Kodi queue of the same media type. Restore and play starts at the first item.").arg(playlistItem.title)
            : qsTr("This saved queue is no longer available. Back returns to playlist management.")
        if(playlistManageMode==="deletePlaylist")return playlistDeleteHelp()
        return "Saved playlists in this Kodi profile · Open, rename, reorder, edit rules, or delete."
    }
    Connections {
        target:kodiMedia
        function onPlaylistSaved(filename){root.savedPlaylistFile=filename}
        function onChanged(){
            if(!kodiMedia.busy && root.loadingMembers){root.loadingMembers=false;root.memberDraft=(kodiMedia.playlistMembers || []).slice();root.memberBaseline=root.memberDraft.slice()}
            if(root.memberSavePending && !kodiMedia.busy){
                root.memberSavePending=false
                root.memberReloadRequired=!kodiMedia.playlistOrderSaved
                if(!root.memberReloadRequired){
                    root.finishPlaylist()
                    if(root.playlistCatalog && root.provider)root.provider.refresh(root.playlistCatalog)
                }
            }
            if(root.refreshPlaylistPending && !kodiMedia.busy){
                root.refreshPlaylistPending=false
                if(root.playlistCatalog)root.provider.refresh(root.playlistCatalog)
            }
        }
    }
    property string mode: ""
    property int selectedIndex: 0
    property var selectedCollection: null
    property var pendingItem: null
    property bool queuePageRemainder: false
    property bool queuePlayPage: false
    property bool queuePlayQuery: false
    property string queueNotice: ""
    property string pictureNotice: ""
    readonly property var pictureFolders: mode === "picture-folders" ? (kodiService.libraryFolders || []) : []
    readonly property bool canQueuePendingItem: !!pendingItem && profileManager.editingAllowed === true
        && ["movie", "episode", "musicvideo", "song"].includes(pendingItem.mediaType) && pendingItem.mediaId > 0
    property string playlistManageMode: ""
    property string pendingPlaylistFile: ""
    readonly property bool active: mode.length > 0 || playlistManageMode.length > 0
    readonly property bool typing: ["search", "save", "savePlaylist", "saveQueue", "tag", "genre", "rename", "newManual", "renamePlaylist", "titlePlaylist", "browse-facet"].indexOf(mode) >= 0
    // A catalog refresh can reorder rows while a destructive action is being reviewed.
    readonly property var playlistItem: pendingPlaylistFile.length && playlistCatalog
        ? playlistCatalog.items.find(row => row.playlistName === pendingPlaylistFile) || null : null
    readonly property var rows: ["sortPlaylist","reorderMembers"].indexOf(playlistManageMode)>=0?playlistOperationRows():playlistManageMode==="manage"?(playlistItem?["Open playlist","Rename…","Reorder…","Delete…"].concat(playlistItem.playlistName.toLowerCase().endsWith(".xsp")?["Edit smart playlist…",qsTr("Change displayed title…"),"Back"]:playlistItem.playlistName.toLowerCase().endsWith(".m3u8")?[qsTr("Restore saved Kodi queue…"),"Back"]:["Back"]):["Back"]):playlistManageMode==="renamePlaylist"?["Enter new name","Back"]:playlistManageMode==="deletePlaylist"?["Confirm delete","Cancel"]:playlistManageMode==="restoreQueue"?[qsTr("Cancel"),qsTr("Restore queue"),qsTr("Restore queue and play")]:mode==="playlists"?["New smart playlist…","Save current view as playlist…","Refresh saved playlists",(audioQueue ? qsTr("Save current Kodi audio queue…") : qsTr("Save current Kodi video queue…"))].concat(playlistCatalog?(playlistCatalog.items || []).map(i=>i.title+" · manage"):[]):mode==="playlistSaveState"?(savedPlaylistFile?["Return to library","Browse saved playlists"]:["Return to library","Retry name / save"]):mode === "collections" ? ["New Kodi tag view…", "New genre view…"].concat(kodiMedia.collections.map(c => c.name + " · " + c.media))
        : mode === "browse-options" ? browseOptionRows()
        : mode === "browse-facet-pick" ? [qsTr("Any"), qsTr("Enter exact value…")].concat(browseFacetValues, [qsTr("Back")])
        : mode === "queue-review" ? [qsTr("Cancel"), queuePlayQuery ? qsTr("Replace queue with the rest of this view and play")
            : queuePlayPage ? qsTr("Replace queue with the rest of this page and play")
            : queuePageRemainder ? qsTr("Add through the end of this page") : qsTr("Add this title")]
        : mode === "queue-result" ? [qsTr("Back")]
        : mode === "picture-folders" ? pictureFolders.concat([qsTr("Back")])
        : mode === "addPlaylistMember" ? memberLists.map(row => row.title).concat([qsTr("Back")], queueActions())
        : mode === "addSelected" ? addSelectedRows()
        : mode === "remove" ? ["Cancel", "Remove collection definition (keep Kodi media)"]
        : ["Open collection", "Rename", "Remove…",
            selectedCollection && selectedCollection.home ? "Hide shelf from Home" : "Show shelf on Home",
            "Move earlier", "Move later", "Shelf " + (selectedCollection && selectedCollection.media === "shows" ? "shows" : "movies")
                + ": " + (selectedCollection && selectedCollection.count ? selectedCollection.count : 6) + " · change",
            watchFilter ? "Watch filter · On" : "Watch filter · Off",
            "Sort · " + sortLabels[sortIndex] + " · " + (sortDescending ? "descending" : "ascending"), "Back"]
    visible: active; color: shell.surface; radius: shell.radius
    function manualCollectionsFor(item) {
        const media = item && item.mediaType === "tvshow" ? "shows" : "movies"
        return kodiMedia.collections.filter(c => c.kind === "manual" && c.media === media)
    }
    // Keep saved playlists and the live Kodi queue as separate actions.
    function queueActions() {
        if (!canQueuePendingItem) return []
        if (pendingItem.mediaType === "song")
            return [qsTr("Add to audio queue…"), qsTr("Queue through the end of this page…")]
        const actions = [qsTr("Add to video queue…"), qsTr("Queue through the end of this page…"),
                         qsTr("Play from here · this page…")]
        if (!kodiMedia.busy && kodiMedia.canPlayVideoQueryRemainder())
            actions.push(qsTr("Play from here · rest of this view…"))
        return actions
    }

    // Default to Cancel before appending the selected row or the remainder of the visible page.
    function reviewQueue(actionIndex) {
        queuePageRemainder = actionIndex > 0
        queuePlayPage = actionIndex >= 2
        queuePlayQuery = actionIndex === 3
        queueNotice = ""
        mode = "queue-review"
        selectedIndex = 0
    }
    function addSelectedRows() {
        let options = ["Create manual movie collection…"]
        if (pendingItem && pendingItem.mediaType === "tvshow") options[0] = "Create manual show collection…"
        if (!pendingItem) return options
        const movieId = pendingItem.movieid
        const itemId = pendingItem.mediaId || movieId || pendingItem.tvshowid
        const collections = manualCollectionsFor(pendingItem)
        for (let i = 0; i < collections.length; ++i) {
            const collection = collections[i]
            const contains = collection.members && collection.members.indexOf(itemId) >= 0
            options.push((contains ? "Remove from " : "Add to ") + collection.name)
        }
        if(pendingItem.mediaType==="movie")options.push(qsTr("Add to Kodi playlist…"))
        return options.concat(queueActions())
    }
    function begin(next, item) {
        mode = next; selectedIndex = 0
        if (next === "picture-folders") pictureNotice = ""
        if (next === "browse-options") {
            const options = kodiMedia.browseOptions()
            browseSortIndex = Math.max(0, browseSortKeys.indexOf(options.sort || ""))
            browseDescending = options.descending === true
            browseWatchedOnly = options.watchedOnly === true
            browseFacets = options.facets || ({})
            browseNotice = ""
        }
        if(next==="playlists" || next==="addPlaylistMember")Qt.callLater(()=>{if(root.playlistCatalog && !root.playlistCatalog.busy)root.provider.refresh(root.playlistCatalog)})
        if (item) pendingItem = item
        keyboard.selectedIndex = 0
        keyboard.value = next==="savePlaylist"?pendingPlaylistName:next === "search" ? kodiMedia.viewValue : next === "rename" && selectedCollection ? selectedCollection.name : ""
    }
    // Show the current query draft without fetching or mutating Kodi until Apply.
    function browseOptionRows() {
        const key = browseSortKeys[browseSortIndex]
        const additionalLabels = {rating: qsTr("Rating"), time: qsTr("Duration"), playcount: qsTr("Play count")}
        const rows = [qsTr("Sort · %1").arg(key ? additionalLabels[key] || sortLabels[sortKeys.indexOf(key)] : qsTr("View default")),
                      qsTr("Direction · %1").arg(browseDescending ? qsTr("Descending") : qsTr("Ascending"))]
        if (browseCanFilterWatched) rows.push(browseWatchedOnly ? qsTr("Watched only · On") : qsTr("Watched only · Off"))
        for (const facet of browseFacetChoices)
            rows.push(qsTr("%1 · %2").arg(facet.label).arg(browseFacets[facet.key] || qsTr("Any")))
        return rows.concat([qsTr("Apply"), qsTr("Cancel")])
    }

    // Use a single refresh to apply the draft to the entire Kodi query from its first page.
    function applyBrowseOptions() {
        if (kodiMedia.applyBrowseOptions(browseSortKeys[browseSortIndex], browseDescending,
                                       browseCanFilterWatched && browseWatchedOnly, browseFacets))
            mode = ""
        else browseNotice = qsTr("Could not save the browse options. Review the choices and retry.")
    }

    // Prepare an exact Kodi facet value and return to the originating row on Done or Back.
    function editBrowseFacet(index) {
        const facet = browseFacetChoices[index]
        if (!facet) return
        browseFacetKey = facet.key
        browseFacetReturnIndex = selectedIndex
        browseFacetValues = facetValuesOnPage(facet.key, kodiMedia.items)
        selectedIndex = 0
        mode = "browse-facet-pick"
    }

    // Quote Kodi's spelling and limit choices to a navigable list for the current page.
    function facetValuesOnPage(key, items) {
        const values = []
        for (const item of items) {
            const field = key === "actor" ? item.cast : item[key]
            const candidates = key === "actor" ? field
                : key === "year" ? [Number.isInteger(field) ? String(field) : ""]
                : field
            if (!candidates || typeof candidates !== "object" || !Number.isInteger(candidates.length))
                continue
            // QVariantList properties are indexable sequences and may not report as JS arrays.
            for (let index = 0; index < candidates.length; ++index) {
                const candidate = key === "actor" ? candidates[index]?.name : candidates[index]
                if (typeof candidate === "string" && candidate.length <= 160 && candidate.length
                        && candidate === candidate.trim() && (key !== "year" || /^[0-9]{4}$/.test(candidate))
                        && !values.includes(candidate))
                    values.push(candidate)
            }
        }
        return values.sort((a, b) => a.localeCompare(b)).slice(0, 50)
    }

    // Return to the draft row without applying anything to the current Kodi query.
    function closeBrowseFacet() {
        mode = "browse-options"
        selectedIndex = browseFacetReturnIndex
    }

    // Empty entries clear a facet in the draft without touching persisted options.
    function saveBrowseFacet(value) {
        const next = Object.assign({}, browseFacets)
        const text = value.trim()
        if (text.length > 160 || (browseFacetKey === "year" && text && !/^[0-9]{4}$/.test(text))) {
            browseNotice = qsTr("Enter a four-digit year or a value within 160 characters.")
            closeBrowseFacet()
            return
        }
        if (text) next[browseFacetKey] = text
        else delete next[browseFacetKey]
        browseFacets = next
        browseNotice = ""
        closeBrowseFacet()
    }
    // Open the drafting screen without mutating the selected playlist or the current library view.
    function openSmartPlaylist(filename, newNode) {
        if(kodiMedia.busy)return
        mode="smartEditor"
        smartEditor.begin(filename,kodiMedia.mediaKind,newNode)
    }
    // Keep pointer placement and directional movement on the same unsaved member draft.
    function moveDraftMember(target) {
        if (movingMember < 0 || target < 0 || target >= memberDraft.length || target === movingMember) return
        const draft = memberDraft.slice()
        const row = draft.splice(movingMember, 1)[0]
        draft.splice(target, 0, row)
        memberDraft = draft
        movingMember = target
        selectedIndex = target + 2
    }
    // Clicking a member while moving places it; saving still takes a separate action.
    function activatePointerChoice(index) {
        if (playlistManageMode === "reorderMembers" && movingMember >= 0 && !kodiMedia.busy) {
            if (index === 1) { handleCommand(inputManager.back); return }
            if (index >= 2) moveDraftMember(index - 2)
        }
        selectedIndex = index
        handleCommand(inputManager.confirm)
    }
    // Route playlist changes through draft review before sending a mutation to Kodi.
    function handleCommand(command) {
        if (mode === "picture-folders") {
            if (command === inputManager.back) mode = ""
            else if (command === inputManager.navigateUp) selectedIndex = Math.max(0, selectedIndex - 1)
            else if (command === inputManager.navigateDown) selectedIndex = Math.min(pictureFolders.length, selectedIndex + 1)
            else if (command === inputManager.confirm && !kodiMedia.busy) {
                if (selectedIndex >= pictureFolders.length) mode = ""
                else if (kodiMedia.startSlideshow(pictureFolders[selectedIndex])) pictureNotice = ""
                else pictureNotice = qsTr("The slideshow could not start. Check the folder and retry.")
            }
            return
        }
        if (mode === "queue-review" || mode === "queue-result") {
            if (command === inputManager.back || (command === inputManager.confirm && selectedIndex === 0)) {
                mode = ""
                return
            }
            if (mode === "queue-result") return
            if (command === inputManager.navigateDown) selectedIndex = 1
            else if (command === inputManager.navigateUp) selectedIndex = 0
            else if (command === inputManager.confirm) {
                if (canQueuePendingItem && kodiMedia.appendCurrentQueue(pendingItem.mediaType,
                        pendingItem.mediaId, queuePageRemainder, queuePlayPage, queuePlayQuery)) {
                    mode = queuePlayPage ? "" : "queue-result"
                    selectedIndex = 0
                } else queueNotice = qsTr("This selection is no longer available for queueing.")
            }
            return
        }
        if (mode === "browse-facet-pick") {
            if (command === inputManager.back) closeBrowseFacet()
            else if (command === inputManager.navigateUp) selectedIndex = Math.max(0, selectedIndex - 1)
            else if (command === inputManager.navigateDown) selectedIndex = Math.min(rows.length - 1, selectedIndex + 1)
            else if (command === inputManager.confirm) {
                if (selectedIndex === rows.length - 1) closeBrowseFacet()
                else if (selectedIndex === 0) saveBrowseFacet("")
                else if (selectedIndex === 1) {
                    keyboard.value = browseFacets[browseFacetKey] || ""
                    keyboard.selectedIndex = 0
                    mode = "browse-facet"
                } else saveBrowseFacet(browseFacetValues[selectedIndex - 2])
            }
            return
        }
        if (mode === "browse-options") {
            if (command === inputManager.back) mode = ""
            else if (command === inputManager.navigateUp) selectedIndex = Math.max(0, selectedIndex - 1)
            else if (command === inputManager.navigateDown) selectedIndex = Math.min(rows.length - 1, selectedIndex + 1)
            else if (command === inputManager.confirm && !kodiMedia.busy) {
                if (selectedIndex === 0) browseSortIndex = (browseSortIndex + 1) % browseSortKeys.length
                else if (selectedIndex === 1) browseDescending = !browseDescending
                else if (selectedIndex === rows.length - 1) mode = ""
                else if (selectedIndex === rows.length - 2) applyBrowseOptions()
                else if (selectedIndex === 2 && browseCanFilterWatched) browseWatchedOnly = !browseWatchedOnly
                else editBrowseFacet(selectedIndex - (browseCanFilterWatched ? 3 : 2))
            }
            return
        }
        if(mode==="smartEditor"){smartEditor.handleCommand(command);return}
        if (typing) { keyboard.handleCommand(command); return }
        if(mode==="addPlaylistMember"){
            if(command===inputManager.back){mode="";pendingItem=null;return}
            if(kodiMedia.busy)return
            if(command===inputManager.navigateDown)selectedIndex=Math.min(rows.length-1,selectedIndex+1)
            else if(command===inputManager.navigateUp)selectedIndex=Math.max(0,selectedIndex-1)
            else if(command===inputManager.confirm){
                if (canQueuePendingItem && selectedIndex > memberLists.length) {
                    reviewQueue(selectedIndex - memberLists.length - 1)
                    return
                }
                const playlist=memberLists[selectedIndex]
                if(!playlist){mode="";pendingItem=null;return}
                kodiMedia.addPlaylistEntry(playlist.playlistName,pendingItem.mediaType,pendingItem.mediaId)
            }
            return
        }
        if(["sortPlaylist","reorderMembers"].indexOf(playlistManageMode)>=0){
            if(pendingRemoval){
                if(command===inputManager.back || command===inputManager.confirm && selectedIndex===0){selectedIndex=pendingRemoval.index+2;pendingRemoval=null}
                else if(command===inputManager.navigateDown)selectedIndex=1
                else if(command===inputManager.navigateUp)selectedIndex=0
                else if(command===inputManager.confirm && !kodiMedia.busy){
                    const index=pendingRemoval.index
                    pendingRemoval=null;selectedIndex=0;memberSavePending=true
                    kodiMedia.removePlaylistEntry(memberPlaylistName,index)
                }
                return
            }
            if(command===inputManager.back){
                if(movingMember>=0){memberDraft=memberBaseline.slice();movingMember=-1;selectedIndex=2;return}
                playlistManageMode="manage";selectedIndex=0;loadingMembers=false;return
            }
            if(kodiMedia.busy)return
            if(command===inputManager.menu && playlistManageMode==="reorderMembers" && movingMember<0 && selectedIndex>=2 && !memberReloadRequired
                && memberDraft.every((row,index)=>row.index===index)){
                pendingRemoval=memberDraft[selectedIndex-2];selectedIndex=0;return
            }
            const delta=command===inputManager.navigateUp?-1:command===inputManager.navigateDown?1:0
            if(delta){
                if(playlistManageMode==="reorderMembers" && movingMember>=0){
                    moveDraftMember(movingMember+delta)
                }else selectedIndex=Math.max(0,Math.min(rows.length-1,selectedIndex+delta))
                return
            }
            if(command!==inputManager.confirm)return
            if(playlistManageMode==="sortPlaylist"){
                if(selectedIndex<5)playlistSortIndex=selectedIndex
                else if(selectedIndex===5)playlistSortDescending=!playlistSortDescending
                else if(selectedIndex===6 && playlistItem){refreshPlaylistPending=true;kodiMedia.sortPlaylist(playlistItem.playlistName,sortKeys[playlistSortIndex],playlistSortDescending?"descending":"ascending");finishPlaylist()}
                else {playlistManageMode="manage";selectedIndex=0}
                return
            }
            if(playlistManageMode==="reorderMembers"){
                if(movingMember>=0){movingMember=-1;selectedIndex=0;return}
                if(selectedIndex===0 && memberPlaylistName){
                    if(memberReloadRequired){memberReloadRequired=false;loadingMembers=true;kodiMedia.loadPlaylistMembers(memberPlaylistName)}
                    else if(memberDraft.length){memberSavePending=true;kodiMedia.reorderPlaylist(memberPlaylistName,memberDraft.map(row=>row.index))}
                }
                else if(selectedIndex===1){playlistManageMode="manage";selectedIndex=0}
                else if(selectedIndex>=2){memberBaseline=memberDraft.slice();movingMember=selectedIndex-2}
                return
            }
        }
        if(playlistManageMode.length){
            if(command===inputManager.back){
                if(playlistManageMode==="restoreQueue"){
                    playlistManageMode="manage";selectedIndex=playlistItem?4:0;return
                }
                playlistManageMode="";pendingPlaylistFile="";selectedIndex=0;return
            }
            if(kodiMedia.busy)return
            if(command===inputManager.navigateUp)selectedIndex=Math.max(0,selectedIndex-1)
            else if(command===inputManager.navigateDown)selectedIndex=Math.min(rows.length-1,selectedIndex+1)
            else if(command===inputManager.confirm){
                if(playlistManageMode==="manage"){
                    if(selectedIndex===0){
                        if(playlistItem){const name=playlistItem.playlistName;playlistManageMode="";mode="";kodiMedia.openView(kodiMedia.mediaKind,"playlist",name)}
                        return
                    }
                    else if(selectedIndex===1){playlistManageMode="renamePlaylist";selectedIndex=0;return}
                    else if(selectedIndex===2){
                        if(!playlistItem)return
                        if(playlistItem.playlistName.toLowerCase().endsWith(".xsp")){playlistManageMode="sortPlaylist";playlistSortIndex=0;playlistSortDescending=false}
                        else{playlistManageMode="reorderMembers";memberDraft=[];movingMember=-1;memberReloadRequired=false;memberPlaylistName=playlistItem.playlistName;loadingMembers=true;kodiMedia.loadPlaylistMembers(memberPlaylistName)}
                        selectedIndex=0;return
                    }
                    else if(selectedIndex===3){playlistManageMode="deletePlaylist";selectedIndex=0;return}
                    else if(selectedIndex===4 && playlistItem && playlistItem.playlistName.toLowerCase().endsWith(".xsp")){openSmartPlaylist(playlistItem.playlistName);return}
                    else if(selectedIndex===5 && playlistItem && playlistItem.playlistName.toLowerCase().endsWith(".xsp")){
                        keyboard.value=playlistItem.title;keyboard.selectedIndex=0;mode="titlePlaylist";return
                    }
                    else if(selectedIndex===4 && playlistItem && playlistItem.playlistName.toLowerCase().endsWith(".m3u8")){playlistManageMode="restoreQueue";selectedIndex=0;return}
                    else {playlistManageMode="";pendingPlaylistFile="";selectedIndex=0;return}
                }else if(playlistManageMode==="renamePlaylist"){
                    if(selectedIndex===0){keyboard.value=playlistItem?playlistItem.playlistName:"";keyboard.selectedIndex=0;mode="renamePlaylist";return}
                    playlistManageMode="manage";selectedIndex=0;return
                }else if(playlistManageMode==="restoreQueue"){
                    if(selectedIndex>0 && playlistItem && !kodiMedia.busy)kodiMedia.restoreQueue(playlistItem.playlistName,selectedIndex===2)
                    playlistManageMode="manage";selectedIndex=playlistItem?4:0;return
                }else if(playlistManageMode==="deletePlaylist"){
                    if(selectedIndex===0 && playlistItem && playlistItem.playlistName){
                        refreshPlaylistPending=true;kodiMedia.deletePlaylist(playlistItem.playlistName)
                        if(playlistCatalog && !kodiMedia.busy)provider.refresh(playlistCatalog)
                    }
                    playlistManageMode="";pendingPlaylistFile="";selectedIndex=0;return
                }
            }
            return
        }
        if(mode==="playlists" || mode==="playlistSaveState"){
            if(command===inputManager.back){mode="";return}
            if(command===inputManager.navigateUp)selectedIndex=Math.max(0,selectedIndex-1)
            else if(command===inputManager.navigateDown)selectedIndex=Math.min(rows.length-1,selectedIndex+1)
            else if(command===inputManager.confirm){
                if(mode==="playlistSaveState"){
                    if(selectedIndex===0)mode="";else if(!kodiMedia.busy)begin(savedPlaylistFile?"playlists":"savePlaylist")
                }else if(selectedIndex===0)openSmartPlaylist("")
                else if(selectedIndex===1)begin("savePlaylist")
                else if(selectedIndex===2){if(playlistCatalog)provider.refresh(playlistCatalog)}
                else if(selectedIndex===3)begin("saveQueue")
                else {const entry=playlistCatalog?playlistCatalog.items[selectedIndex-4]:null;if(entry && !kodiMedia.busy){pendingPlaylistFile=entry.playlistName;playlistManageMode="manage";selectedIndex=0}}
            }
            return
        }
        if (command === inputManager.back) { if (mode === "collections") mode = ""; else begin("collections"); return }
        if (command === inputManager.navigateUp) selectedIndex = Math.max(0, selectedIndex - 1)
        else if (command === inputManager.navigateDown) selectedIndex = Math.min(rows.length - 1, selectedIndex + 1)
        else if (command === inputManager.confirm) {
            if (mode === "collections") {
                if (selectedIndex < 2) begin(selectedIndex === 0 ? "tag" : "genre")
                else { selectedCollection = kodiMedia.collections[selectedIndex - 2]; begin("edit") }
            } else if (mode === "addSelected") {
                if (selectedIndex === 0) begin("newManual")
                else {
                    const collections = manualCollectionsFor(pendingItem)
                    const collection = collections[selectedIndex - 1]
                    if(!collection && pendingItem.mediaType==="movie"){
                        const firstQueueAction = collections.length + 2
                        if (canQueuePendingItem && selectedIndex >= firstQueueAction)
                            reviewQueue(selectedIndex - firstQueueAction)
                        else begin("addPlaylistMember",pendingItem)
                        return
                    }
                    if(!collection)return
                    const itemId = pendingItem.mediaId || pendingItem.movieid || pendingItem.tvshowid
                    if (collection.members && collection.members.indexOf(itemId) >= 0)
                        kodiMedia.removeManualCollectionMember(collection.id, itemId)
                    else kodiMedia.addManualCollectionMember(collection.id, pendingItem.mediaType, itemId)
                    begin("collections")
                }
            } else if (mode === "remove") {
                if (selectedIndex === 1) kodiMedia.removeCollection(selectedCollection.id)
                begin("collections")
            } else {
                if (selectedIndex === 0) { kodiMedia.openCollection(selectedCollection.id); mode = "" }
                else if (selectedIndex === 1) begin("rename")
                else if (selectedIndex === 2) begin("remove")
                else if (selectedIndex === 3) { kodiMedia.configureShelf(selectedCollection.id, !selectedCollection.home, selectedCollection.count || 6); begin("collections") }
                else if (selectedIndex === 4 || selectedIndex === 5) { kodiMedia.moveCollection(selectedCollection.id, selectedIndex === 4 ? -1 : 1); begin("collections") }
                else if (selectedIndex === 6) {
                    kodiMedia.configureShelf(selectedCollection.id, !!selectedCollection.home, (selectedCollection.count || 6) >= 12 ? 3 : (selectedCollection.count || 6) + 3)
                    begin("collections")
                }
                else if (selectedIndex === 7) { watchFilter = !watchFilter }
                else if (selectedIndex === 8) { sortIndex = (sortIndex + 1) % sortKeys.length; sortDescending = false }
                else begin("collections")
            }
        }
    }
    MouseArea { anchors.fill: parent }
    Text { textFormat: Text.PlainText; font.family: shell.fontFamily; id: heading; x: 30; y: 25; width: parent.width - 60; color: shell.text; font.pixelSize: 27*(root.appearance.typographyScale || 1)
        objectName: "libraryBrowseHeading"
        text:root.playlistManageMode==="deletePlaylist"
            ? (root.playlistItem ? qsTr("Delete %1?").arg(root.playlistItem.title) : qsTr("Delete playlist"))
            :root.mode==="picture-folders"?qsTr("Picture folders"):root.mode==="queue-review" || root.mode==="queue-result"?(root.pendingItem && root.pendingItem.mediaType === "song" ? qsTr("Kodi audio queue") : qsTr("Kodi video queue")):root.mode==="browse-facet"?qsTr("Enter the exact Kodi value · Clear for Any"):root.mode==="browse-facet-pick"?qsTr("Choose a value from this page"):root.mode==="browse-options"?qsTr("Kodi library browse options"):root.mode==="addPlaylistMember"?qsTr("Add to Kodi playlist"):root.mode==="playlists"?"Saved playlists · "+kodiMedia.mediaKind:root.mode==="titlePlaylist"?qsTr("Change displayed playlist title"):root.mode==="savePlaylist"?"Name this Kodi playlist":root.mode==="saveQueue"?(root.audioQueue ? qsTr("Name this Kodi audio queue") : qsTr("Name this Kodi video queue")):root.mode==="playlistSaveState"?"Save playlist":root.mode === "search" ? "SEARCH LOCAL " + kodiMedia.mediaKind.toUpperCase() + " · WEB OFF"
            : root.mode === "tag" ? "KODI TAG · enter the exact tag name"
            : root.mode === "genre" ? "GENRE · enter the exact genre"
            : root.mode === "save" ? "NAME THIS COLLECTION"
            : root.mode === "newManual" ? (root.pendingItem && root.pendingItem.mediaType === "tvshow" ? "NAME THIS MANUAL SHOW COLLECTION" : "NAME THIS MANUAL MOVIE COLLECTION")
            : root.mode === "addSelected" ? "CURATE · " + (root.pendingItem ? root.pendingItem.title : "Selected movie")
            : root.mode === "rename" ? "RENAME COLLECTION" : "COLLECTIONS · " + (root.selectedCollection && root.mode !== "collections" ? root.selectedCollection.name : "This profile")
        wrapMode: Text.WordWrap
    }
    OnScreenKeyboard {
        id: keyboard; objectName:"libraryPlaylistKeyboard";appearance:root.appearance;x: 30; y: heading.y + heading.height + 20; width: parent.width - 60; height: 420; visible: root.typing
        onCanceled: { if(root.mode==="browse-facet")root.closeBrowseFacet();else if(root.playlistManageMode.length){root.mode="playlists";root.playlistManageMode="manage";root.selectedIndex=0}else root.mode="" }
        onAccepted: text => {
            if (root.mode === "browse-facet") { root.saveBrowseFacet(text); return }
            if(root.mode==="saveQueue"){
                if(!text.trim().length || text.trim().length>80)return
                root.savedPlaylistFile=""
                root.refreshPlaylistPending=true
                kodiMedia.saveQueue(text.trim())
                root.mode="playlists";root.selectedIndex=3;return
            }
            if(root.mode==="savePlaylist"){
                if(!text.trim().length || text.trim().length>80)return
                root.pendingPlaylistName=text.trim();root.savedPlaylistFile="";kodiMedia.savePlaylist(text.trim());root.mode="playlistSaveState";root.selectedIndex=0;return
            }
            if (text.trim().length > (root.mode === "save" || root.mode === "rename" || root.mode === "newManual" ? 80 : 160)) return
            if (root.mode === "save") { kodiMedia.saveCollection(text); root.begin("collections") }
            else if (root.mode === "newManual") {
                kodiMedia.createManualCollection(text, root.pendingItem.mediaType, root.pendingItem.mediaId || root.pendingItem.movieid || root.pendingItem.tvshowid)
                root.begin("collections")
                root.selectedIndex = 1 + kodiMedia.collections.length
            }
            else if (root.mode === "rename") { kodiMedia.renameCollection(root.selectedCollection.id, text); root.begin("collections") }
            else if (root.mode === "renamePlaylist" || root.mode === "titlePlaylist") {
                if(!text.trim().length || text.trim().length>80)return
                if(playlistItem && playlistItem.playlistName){
                    refreshPlaylistPending=true
                    if(root.mode === "titlePlaylist")kodiMedia.renamePlaylistTitle(playlistItem.playlistName, text.trim())
                    else kodiMedia.renamePlaylist(playlistItem.playlistName, text.trim())
                    if(playlistCatalog && !kodiMedia.busy)provider.refresh(playlistCatalog)
                }
                root.finishPlaylist()
                return
            }
            else { kodiMedia.setView(root.mode, text); root.mode = "" }
        }
    }
    ListView {
        id: choices; x: 30; y: heading.y + heading.height + 20; width: parent.width - 60; height: Math.max(0,parent.height-y-statusText.height-36)
        z: 1
        visible: !root.typing; model: root.rows; clip: true; spacing: 8 * shell.gapScale; currentIndex: root.selectedIndex
        highlightRangeMode: ListView.ApplyRange
        delegate: Rectangle {
            required property int index; required property string modelData
            objectName: "libraryBrowseChoice-" + index
            width: choices.width; height: 58; radius: shell.radius; color: root.selectedIndex === index ? shell.selected : shell.surface;border.width:root.selectedIndex===index?2:0;border.color:root.selectedIndex===index?shell.selectedFocus:shell.focus
            Accessible.role: Accessible.Button
            Accessible.name: modelData
            Accessible.onPressAction: root.activatePointerChoice(index)
            Text { textFormat: Text.PlainText; font.family: shell.fontFamily; anchors.fill: parent; anchors.margins: 14; color: (root.selectedIndex === index) ? shell.selectedText : shell.text; font.pixelSize: 21*(root.appearance.typographyScale || 1); elide: Text.ElideRight; text: modelData }
            MouseArea { anchors.fill: parent; onClicked: root.activatePointerChoice(index) }
        }
    }
    Text { id: statusText; textFormat: Text.PlainText; font.family: shell.fontFamily; x: 30; anchors.bottom: parent.bottom; anchors.bottomMargin: 20; width: parent.width - 60; wrapMode: Text.WordWrap; color: shell.muted; font.pixelSize: 17*(root.appearance.typographyScale || 1)
        objectName: "libraryBrowseStatus"
        text:root.mode==="picture-folders"?(root.pictureNotice || (root.pictureFolders.length ? (kodiMedia.playbackMediaType === "picture" ? kodiMedia.playbackStatus : qsTr("Confirm starts a slideshow. Back returns.")) : qsTr("Allow a folder in Media & Playback to browse pictures."))):root.mode==="queue-result"?kodiMedia.playlistStatus:root.mode==="queue-review"?(root.queueNotice || (root.queuePlayPage ? (root.queuePlayQuery ? qsTr("Replaces the Kodi video queue with the remaining titles in this view.") : qsTr("Replaces the Kodi video queue with the remaining titles on this page.")) : qsTr("Items are appended in the displayed order."))):root.mode==="browse-options"?(root.browseNotice || qsTr("Apply updates this library section. Back cancels.")):root.mode==="addPlaylistMember"?kodiMedia.playlistStatus:(root.mode==="playlists" || root.playlistManageMode.length>0)?(root.playlistHelp()+(root.playlistManageMode==="deletePlaylist"?"":"\n"+kodiMedia.playlistStatus)):playlistManageMode==="renamePlaylist"?"Enter new playlist name · Back cancels":playlistManageMode==="reorderPlaylist"?"Enter item order as comma-separated indices (e.g. 2,0,1) · Back cancels":playlistManageMode==="deletePlaylist"?"Delete playlist · " + (playlistItem?playlistItem.title:"") + " · Confirm or Back cancels":playlistManageMode==="manage"?"Manage playlist · " + (playlistItem?playlistItem.title:"") + " · Open, rename, reorder, or delete":root.mode==="playlistSaveState"?kodiMedia.playlistStatus:root.mode==="playlists"?(root.playlistCatalog?root.playlistCatalog.status:"Kodi unavailable · Back returns"):root.mode==="savePlaylist"?"Saves this library view as a playlist in Kodi. Back cancels without writing.":kodiMedia.collectionStatus || "Collections are reusable local rules. They do not move files or edit Kodi tags. Back cancels."
    }
    SmartPlaylistEditor {
        id:smartEditor;anchors.fill:parent;z:2
        visible:root.mode==="smartEditor"
        client:kodiMedia;appearance:root.appearance;playlistChoices:root.playlistCatalog ? root.playlistCatalog.items : []
        onClosed:saved=>{
            if(smartEditor.nodeDraft){root.mode="";if(saved)kodiMedia.openView("nodes","all");return}
            if(!saved && root.playlistManageMode==="manage"){root.mode="playlists";root.selectedIndex=4;return}
            root.finishPlaylist()
            if(saved && root.playlistCatalog)root.provider.refresh(root.playlistCatalog)
        }
    }
}
