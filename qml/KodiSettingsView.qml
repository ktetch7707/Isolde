import QtQuick

Item {
    id: root
    SurfacePalette { id: shell; appearance: root.appearance }
    property var appearance: ({})
    property int selectedIndex: 0
    property bool editingFolders: false
    property bool showingImport: false
    property bool showingPlayback: false
    property int playbackPreferenceIndex: 0
    onShowingPlaybackChanged: playbackPreferenceIndex = 0
    property bool showingSources:false
    property bool showingCapabilities:false
    property int capabilityIndex:0
    property bool showingContentRestrictions:false
    property int restrictionIndex:0
    readonly property string webStatus:typeof discoveryProvider!=="undefined"?discoveryProvider.status:"No web provider configured; local results only"
    // Open the existing folder chooser directly from the first Home action.
    function openMediaFolders() {
        folderPage.resetSelection()
        editingFolders = true
    }
    function back() {
        if(showingCapabilities){showingCapabilities=false;return true}
        if(showingContentRestrictions){showingContentRestrictions=false;return true}
        if(showingSources){if(!sourcesPage.back())showingSources=false;return true}
        if (showingPlayback) { showingPlayback=false; return true }
        if (showingImport) { if (!importPage.back()) showingImport = false; return true }
        if (!editingFolders) return false
        if (!folderPage.back()) editingFolders = false
        return true
    }
    /** Checks whether a destination is restricted by the active profile's content
     * restrictions. Used to enforce content restrictions before results reach skin
     * bindings and before any settings action is applied.
     * @brief Enforces profile content restrictions.
     * @param destination The destination id to check.
     * @return true when the destination is allowed, false when restricted.
     */
    function isRestricted(destination){
        return profileManager && profileManager.restrictedDestinations && profileManager.restrictedDestinations.indexOf(destination) >= 0;
    }
    onSelectedIndexChanged: {
        const row = actions.itemAt(selectedIndex)
        if (row) scroll.contentY = Math.max(0, Math.min(scroll.contentHeight - scroll.height, row.y - 20))
    }
    function handleCommand(command) {
        if(showingCapabilities){
            const inventory=kodiService.capabilityInventory
            if(command===inputManager.navigateUp)capabilityIndex=Math.max(0,capabilityIndex-1)
            else if(command===inputManager.navigateDown)capabilityIndex=Math.min(inventory.length-1,capabilityIndex+1)
            else if(command===inputManager.confirm && inventory[capabilityIndex]){
                const route=inventory[capabilityIndex].route
                if(route==="sources"){showingCapabilities=false;showingSources=true}
                else if(route==="folders"){showingCapabilities=false;editingFolders=true}
                else if(route==="playback"){showingCapabilities=false;showingPlayback=true}
                else if(route==="import"){showingCapabilities=false;showingImport=true}
                else if(route==="videoscan")kodiMedia.scanMovies()
                else if(route==="musicscan")kodiMedia.scanMusic()
                else if(route==="restart")kodiService.retry()
                else if(route==="none"){showingCapabilities=false;showingContentRestrictions=true;restrictionIndex=0}
            }
            return
        }
        if(showingSources){sourcesPage.handleCommand(command);return}
        if (showingContentRestrictions) {
            const inventory=kodiService.capabilityInventory;
            if(command===inputManager.navigateUp)restrictionIndex=Math.max(0,restrictionIndex-1)
            else if(command===inputManager.navigateDown)restrictionIndex=Math.min(inventory.length-1,restrictionIndex+1)
            else if(command===inputManager.confirm && inventory[restrictionIndex]){
                const item=inventory[restrictionIndex];
                const dest=item.id;
                if(isRestricted(dest)){
                    profileManager.setRestrictedDestinations(profileManager.restrictedDestinations.filter(d=>d!==dest));
                } else {
                    const current=profileManager.restrictedDestinations.slice();
                    current.push(dest);
                    profileManager.setRestrictedDestinations(current);
                }
            }
            return;
        }
        if (showingPlayback) {
            if(command===inputManager.navigateUp)playbackPreferenceIndex=0
            else if(command===inputManager.navigateDown)playbackPreferenceIndex=1
            else if(command===inputManager.confirm){
                if(playbackPreferenceIndex===0)kodiService.setAlwaysPlayLocally(!kodiService.alwaysPlayLocally)
                else kodiMedia.setNextEpisodeOptIn(!kodiMedia.nextEpisodeOptIn)
            }
            return
        }
        if (showingImport) { importPage.handleCommand(command); return }
        if (editingFolders) { folderPage.handleCommand(command); return }
        if (command === inputManager.navigateUp) selectedIndex = Math.max(0, selectedIndex - 1)
        else if (command === inputManager.navigateDown) selectedIndex = Math.min(actions.count-1, selectedIndex + 1)
        else if (command === inputManager.confirm) {
            if (kodiService.switching) return
            if(selectedIndex===12){showingCapabilities=true;return}
            if(selectedIndex===11){kodiMedia.scanMusic();return}
            if(selectedIndex===10){showingSources=true;return}
            if (selectedIndex === 9) { showingPlayback=true; return }
            if (selectedIndex === 8) { showingImport = true; return }
            if (selectedIndex === 6) editingFolders = true
            else if (selectedIndex === 4) kodiService.setFrontend(kodiService.frontend === "isolde" ? "kodi" : "isolde")
            else if (selectedIndex === 5) {
                sessionManager.goHome()
                sessionManager.launch("kodi")
            }
            else if (selectedIndex === 0) kodiService.setEnabled(!kodiService.enabled)
            else if (selectedIndex === 1) kodiService.retry()
            else if (selectedIndex === 2) kodiMedia.scanMovies()
            else if (selectedIndex === 3) kodiMedia.refresh()
            else if (selectedIndex === 7) searchPreferences.toggleWebEnabled()
            else kodiMedia.refresh()
        }
    }
    Rectangle { anchors.fill: parent; color: shell.surface }
    Flickable {
    id: scroll
    visible: !root.editingFolders && !root.showingImport && !root.showingPlayback && !root.showingSources && !root.showingCapabilities
    anchors.fill: parent
    contentHeight: contents.implicitHeight
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    Column {
        id: contents
        width: parent.width; spacing: 20 * shell.gapScale
        Text { font.family: shell.fontFamily; text: "MEDIA LIBRARY"; color: shell.text; font.pixelSize: 30 * shell.textScale }
        Text { font.family: shell.fontFamily; width: parent.width; wrapMode: Text.WordWrap; text: "Keep Kodi ready behind Isolde for this profile. The outgoing Kodi instance closes before another profile starts."; color: shell.muted; font.pixelSize: 20 * shell.textScale }
        Text { font.family: shell.fontFamily; width: parent.width; wrapMode: Text.WordWrap; text: kodiService.status; color: shell.focus; font.pixelSize: 22 * shell.textScale }
        Repeater {
            id: actions
            model: ["Automatic startup: " + (kodiService.enabled ? "On" : "Off"), "Restart Kodi background service", "Scan for New Movies", "Refresh library connection", "Frontend: " + (kodiService.frontend === "isolde" ? "Isolde — select for Kodi" : "Kodi application — select for Isolde"), "Open Kodi with your existing setup", "Media folder access · " + kodiService.libraryFolders.length + " allowed", "Web search: " + (searchPreferences.webEnabled ? "ON — " + root.webStatus : "OFF — Kodi library only"), "Import existing desktop Kodi · backup/preview/import/rollback", "Playback Preferences", "Source setup · folders, content and metadata providers", "Scan music folders", "Media capabilities and settings"]
            delegate: Rectangle {
                required property int index
                required property string modelData
                objectName: "mediaLibraryActionRow"
                width: parent.width; height: Math.max(80*shell.textScale,actionLabel.implicitHeight+36); radius: shell.radius
                color: root.selectedIndex === index ? shell.selected : shell.surface
                border.width: root.selectedIndex === index ? 2 : 0
                border.color: root.selectedIndex === index ? shell.selectedFocus : shell.focus
                opacity: kodiService.switching || ((index === 2 || index === 11) && (!kodiMedia.connected || kodiMedia.busy || kodiMedia.playbackActive)) || (index === 3 && kodiMedia.busy) ? 0.45 : 1
                Text { id:actionLabel;font.family: shell.fontFamily; anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top; anchors.margins: 18; text: modelData; color: (root.selectedIndex === index) ? shell.selectedText : shell.text; font.pixelSize: 21 * shell.textScale; wrapMode: Text.WordWrap }
                MouseArea { anchors.fill: parent; onClicked: { root.selectedIndex = index; root.handleCommand(inputManager.confirm) } }
            }
        }
        Text { font.family: shell.fontFamily; width: parent.width; wrapMode: Text.WordWrap; text: root.selectedIndex >= 4 && root.selectedIndex !== 11 ? kodiService.status : (kodiMedia.scanStatus || kodiMedia.status); color: shell.focus; font.pixelSize: 18 * shell.textScale }
        Text { font.family: shell.fontFamily; width: parent.width; wrapMode: Text.WordWrap; text: "Open Kodi uses this profile's skin, add-ons, sources and library. Exit Kodi normally to return to Isolde."; color: shell.muted; font.pixelSize: 17 * shell.textScale }
        Text { font.family: shell.fontFamily; width: parent.width; wrapMode: Text.WordWrap; text: "Put new movies in your existing movie folder, then scan here. Kodi uses this profile's configured video sources and content settings (including subfolders when enabled). This does not move, rename, import or clean up files. Use Media folder access below to allow a collection, then use Source setup to choose its content and metadata provider. Startup alone does not grant file access."; color: shell.muted; font.pixelSize: 17 * shell.textScale }
    }
    }
    Rectangle {
        anchors.fill:parent;visible:root.showingPlayback;color:shell.surface
        Column {
            anchors.fill:parent;spacing:24*shell.gapScale
            Text {width:parent.width;text:"PLAYBACK PREFERENCES";color:shell.text;font.family:shell.fontFamily;font.pixelSize:30*shell.textScale;wrapMode:Text.Wrap}
            Repeater {
                model:[qsTr("Always play locally when available · %1").arg(kodiService.alwaysPlayLocally?qsTr("On"):qsTr("Off")),
                       qsTr("Automatically play the next episode · %1").arg(kodiMedia.nextEpisodeOptIn?qsTr("On"):qsTr("Off"))]
                delegate:Rectangle {
                    required property int index
                    required property string modelData
                    width:parent.width;height:88*shell.textScale;radius:shell.radius
                    color:index===root.playbackPreferenceIndex?shell.selected:shell.surface
                    border.width:index===root.playbackPreferenceIndex?3:0;border.color:shell.selectedFocus
                    Text {anchors.fill:parent;anchors.margins:18;text:modelData;color:index===root.playbackPreferenceIndex?shell.selectedText:shell.text;font.family:shell.fontFamily;font.pixelSize:22*shell.textScale;wrapMode:Text.Wrap;verticalAlignment:Text.AlignVCenter}
                    MouseArea {anchors.fill:parent;onClicked:{root.playbackPreferenceIndex=index;root.handleCommand(inputManager.confirm)}}
                }
            }
            Text {width:parent.width;text:"On plays verified local matches from discovery immediately. Off shows viewing choices. Library shelves always play directly through Kodi. Enter toggles · Back returns.";color:shell.muted;font.family:shell.fontFamily;font.pixelSize:20*shell.textScale;wrapMode:Text.Wrap}
            Text {width:parent.width;text:kodiService.status;color:shell.muted;font.family:shell.fontFamily;font.pixelSize:18*shell.textScale;wrapMode:Text.Wrap}
        }
    }
    Rectangle {
        anchors.fill:parent;visible:root.showingContentRestrictions;color:shell.surface
        Column {
            id:restrictionColumn;anchors.fill:parent;spacing:24*shell.gapScale
            Text {id:restrictionHeading;width:parent.width;text:"CONTENT RESTRICTIONS";color:shell.text;font.family:shell.fontFamily;font.pixelSize:30*shell.textScale;wrapMode:Text.Wrap}
            Text {id:restrictionHint;width:parent.width;wrapMode:Text.WordWrap;text:"Restricted destinations are hidden from optional search and navigation. Choose a capability to toggle its restriction state for this profile.";color:shell.muted;font.family:shell.fontFamily;font.pixelSize:18*shell.textScale}
            ListView {
                id:restrictions;width:parent.width;height:Math.max(0, parent.height-restrictionHeading.height-restrictionHint.height-2*restrictionColumn.spacing);clip:true;model:kodiService.capabilityInventory;spacing:12*shell.gapScale
                currentIndex:root.restrictionIndex
                onCurrentIndexChanged:positionViewAtIndex(currentIndex,ListView.Contain)
                header:Text {width:restrictions.width;text:"CONTENT RESTRICTIONS\nUp/Down chooses · OK toggles restriction · Back returns";wrapMode:Text.WordWrap;color:shell.text;font.family:shell.fontFamily;font.pixelSize:25*shell.textScale;bottomPadding:20}
                delegate:Rectangle {
                    required property int index;required property var modelData
                    width:restrictions.width;height:restrictionText.implicitHeight+32;radius:shell.radius
                    color:index===root.restrictionIndex?shell.selected:shell.surface
                    border.width:index===root.restrictionIndex?2:0
                    border.color:index===root.restrictionIndex?shell.selectedFocus:shell.focus
                    Item {
                        anchors.fill:parent;anchors.margins:16
                        Text {id:restrictionText;width:Math.max(0,restrictionStatus.x-12);textFormat:Text.PlainText;text:modelData.name+"\n"+modelData.description;wrapMode:Text.WordWrap;color:index===root.restrictionIndex?shell.selectedText:shell.text;font.family:shell.fontFamily;font.pixelSize:21*shell.textScale}
                        Text {
                            anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter
                            id: restrictionStatus
                            text: root.isRestricted(modelData.id) ? qsTr("Restricted") : qsTr("Allowed")
                            color: root.isRestricted(modelData.id) ? "#D32F2F" : "#4CAF50"
                            font.family:shell.fontFamily;font.pixelSize:18*shell.textScale;font.bold:true
                        }
                    }
                    MouseArea {anchors.fill:parent;onClicked:{root.restrictionIndex=index;root.handleCommand(inputManager.confirm)}}
                }
            }
        }
    }
    KodiImportView { id: importPage; objectName: "kodiImportPage"; anchors.fill: parent; visible: root.showingImport; appearance: root.appearance }
    MediaFoldersView { id: folderPage; objectName: "mediaFolderAccessPage"; anchors.fill: parent; visible: root.editingFolders; appearance: root.appearance
        // Release the folder lease so Kodi can reconnect with the new grant.
        onFolderAllowed: path => {
            root.editingFolders = false
            root.selectedIndex = 10
            root.showingSources = true
            sourcesPage.continueWithFolder(path)
        }
    }
    KodiSourcesView {id:sourcesPage;objectName:"kodiSourceSetupPage";anchors.fill:parent;visible:root.showingSources;appearance:root.appearance}
    ListView {
        id:capabilities;anchors.fill:parent;visible:root.showingCapabilities;clip:true;model:kodiService.capabilityInventory;spacing:12*shell.gapScale
        currentIndex:root.capabilityIndex
        onCurrentIndexChanged:positionViewAtIndex(currentIndex,ListView.Contain)
        header:Text {width:capabilities.width;text:qsTr("MEDIA CAPABILITIES AND SETTINGS\nUp/Down chooses · OK opens available controls · Back returns");wrapMode:Text.WordWrap;color:shell.text;font.family:shell.fontFamily;font.pixelSize:25*shell.textScale;bottomPadding:20}
        footer:Text {width:capabilities.width;text:kodiMedia.scanStatus || kodiService.status;wrapMode:Text.WordWrap;color:shell.focus;font.family:shell.fontFamily;font.pixelSize:18*shell.textScale}
        delegate:Rectangle {
            required property int index;required property var modelData
            width:capabilities.width;height:capabilityText.implicitHeight+32;radius:shell.radius;color:index===root.capabilityIndex?shell.selected:shell.surface;border.width:index===root.capabilityIndex?2:0;border.color:shell.selectedFocus
            Text {id:capabilityText;anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:16;textFormat:Text.PlainText;text:modelData.name+"\n"+modelData.description;wrapMode:Text.WordWrap;color:index===root.capabilityIndex?shell.selectedText:shell.text;font.family:shell.fontFamily;font.pixelSize:21*shell.textScale}
            MouseArea {anchors.fill:parent;onClicked:{root.capabilityIndex=index;root.handleCommand(inputManager.confirm)}}
        }
    }
}
