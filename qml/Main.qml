import QtQuick
import QtQuick.Window

Window {
    id: window
    width: 1280
    height: 720
    visible: true
    visibility: Qt.application.arguments.indexOf("--windowed") >= 0 ? Window.Windowed : Window.FullScreen
    color: "#0B1020"
    title: "Isolde " + isoldeVersion
    readonly property real uiScaleFactor: displaySettings.uiScale / 100
    readonly property int safeAreaPixels: Math.round(Math.min(width, height) * displaySettings.safeArea / 100)
    property string shellProfileId: profileManager.activeId
    property var settingsStoreReturn: null
    onShellProfileIdChanged: Qt.callLater(() => {
        settingsStoreReturn = null
        commandCenter.themeOrigin = ""
        kodiLibrary.themeOrigin = ""
        store.themeOrigin = ""
        allApps.clearLaunchAttempt()
    })
    property bool ambientActive: false
    Binding { target: inputManager; property: "ambientInputActive"; value: window.ambientActive }
    Connections {
        target: inputManager
        function onAmbientWakeRequested() {
            window.ambientActive = false
            window.resetIdleTimer()
        }
        function onInputActivity() { window.resetIdleTimer() }
    }
    Binding {
        target:interfaceSounds;property:"suppressed"
        value:!window.active || window.ambientActive || captureSession.open || desktopMode.active
            || (sessionManager.active && ["settings","store","customize"].indexOf(sessionManager.currentAppType)<0)
    }
    Binding {target:interfaceSounds;property:"playbackActive";value:kodiMedia.playbackActive}
    readonly property bool homeArtworkMotionActive:!sessionManager.active && !ambientActive && !commandCenter.open && !allApps.open && !kodiLibrary.open && !captureSession.open && !tvGuide.open && !kodiMedia.playbackActive
    property var galleryReturnPageState: null
    property bool searchFromGallery: false
    property string launchErrorText: ""
    property string launchErrorAppId: ""
    property bool launchErrorVpn: false
    property bool launchErrorReturnToGallery: false
    property bool launchErrorSteamGame: false
    property bool desktopHidden:false
    property int desktopRestoreVisibility:Window.FullScreen
    DesktopReturnWindow {controller:desktopMode;appearance:homeLayout.homeAppearance;nativeSessionActive:sessionManager.active}
    Window {
        id:opticalSessionNotice
        readonly property var status:sessionManager.opticalSessionStatus
        width:Math.min(Screen.width*0.8,720*window.uiScaleFactor)
        height:noticeText.implicitHeight+32*window.uiScaleFactor
        x:(Screen.width-width)/2;y:window.safeAreaPixels
        visible:desktopMode.active && desktopMode.nativeMode && sessionManager.active
            && !!status.state && status.state!=="pinned"
        flags:Qt.Tool | Qt.WindowStaysOnTopHint | Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus | Qt.WindowTransparentForInput
        color:"transparent"
        Rectangle {
            anchors.fill:parent;color:homeLayout.homeAppearance.surfaceColor
            border.width:2;border.color:homeLayout.homeAppearance.focusColor
            radius:desktopMode.presentation.radius || 0
            Text {
                id:noticeText;anchors.left:parent.left;anchors.right:parent.right
                anchors.verticalCenter:parent.verticalCenter;anchors.margins:16*window.uiScaleFactor
                text:opticalSessionNotice.status.recovery || ""
                color:homeLayout.homeAppearance.textColor;wrapMode:Text.WordWrap
                font.pixelSize:20*window.uiScaleFactor;textFormat:Text.PlainText
            }
        }
        Window {
            id:gamepadSessionNotice
            readonly property var status:sessionManager.gamepadSessionStatus
            readonly property string notice:status.new>0 && status.available<status.connected
                ?"A controller was detected but could not be added to this game session. Save if possible, return to Games and relaunch."
                :status.new>0
                    ?"A new controller endpoint was added to the isolated session. The game/runtime must support rescanning hotplugged devices; if it is not recognized, save and relaunch."
                    :status.missing>0
                        ?"A controller this game started with disconnected. Reconnect it or return to Games and relaunch."
                        :""
            width:Math.min(Screen.width*0.8,760*window.uiScaleFactor)
            height:gamepadNoticeText.implicitHeight+32*window.uiScaleFactor
            x:(Screen.width-width)/2
            y:window.safeAreaPixels+(opticalSessionNotice.visible?opticalSessionNotice.height+12*window.uiScaleFactor:0)
            visible:desktopMode.active && desktopMode.nativeMode && sessionManager.active && notice.length>0
            flags:Qt.Tool | Qt.WindowStaysOnTopHint | Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus | Qt.WindowTransparentForInput
            color:"transparent"
            Rectangle {
                anchors.fill:parent;color:homeLayout.homeAppearance.surfaceColor
                border.width:2;border.color:homeLayout.homeAppearance.focusColor
                radius:desktopMode.presentation.radius || 0
                Text {
                    id:gamepadNoticeText;anchors.left:parent.left;anchors.right:parent.right
                    anchors.verticalCenter:parent.verticalCenter;anchors.margins:16*window.uiScaleFactor
                    text:gamepadSessionNotice.notice;color:homeLayout.homeAppearance.textColor
                    wrapMode:Text.WordWrap;font.pixelSize:20*window.uiScaleFactor;textFormat:Text.PlainText
                }
            }
        }
    }
    Connections {
        target:desktopMode
        function onChanged(){
            if(desktopMode.active && !desktopMode.nativeMode && !window.desktopHidden){window.desktopRestoreVisibility=window.visibility;window.desktopHidden=true;window.visibility=Window.Hidden}
            else if(!desktopMode.active && window.desktopHidden){window.desktopHidden=false;window.visibility=window.desktopRestoreVisibility;window.raise();window.requestActivate()}
            if(desktopMode.active || desktopMode.busy)idleTimer.stop();else window.resetIdleTimer()
            if(desktopMode.errorString){window.launchErrorSteamGame=false;window.launchErrorAppId="";window.launchErrorText=desktopMode.errorString}
        }
        function onReturned(origin){window.raise();window.requestActivate();if(!desktopMode.nativeMode)Qt.callLater(()=>{if(pageSurface.open)pageSurface.restoreOrigin(origin);else home.restoreFocus(origin)})}
    }
    PageBackdrop {
        id: windowWallpaper; anchors.fill: parent; source: homeLayout.wallpaperSource
        config:homeLayout.composition.background || {};startColor:homeLayout.backgroundStart;endColor:homeLayout.backgroundEnd; visible: (!sessionManager.active || (sessionManager.currentAppType === "desktop" || sessionManager.currentAppType === "android")) && !pageSurface.open && !window.ambientActive && !!source.toString() && (homeLayout.composition.enabled || !!homeLayout.composition.background)
    }

    function launchAppFromShell(appId, originId) {
        if (setupState.guideOpen) return
        commandCenter.open = false
        actionDispatcher.dispatch({ type: "launch-app", appId: appId }, originId || "")
    }

    function shellAppearance(surface, origin) {
        // Reading the notifying property makes the invokable resolution reactive.
        const home = homeLayout.homeAppearance
        return homeLayout.surfaceAppearance(surface, origin)
    }

    function openSearchFromPage() {
        searchFromGallery = allApps.open
        allApps.open = false
        const onPage = pageSurface.open && pageSurface.model
        commandCenter.themeOrigin = onPage ? pageSurface.activeId : ""
        commandCenter.pageId = onPage ? pageSurface.activeId : ""
        commandCenter.pageSources = onPage ? pageSurface.model.pageSearchSources() : []
        commandCenter.open = true
    }

    // Resolve the folder on its originating page so same-named components stay independent.
    function folderComponent(originId) {
        const items=pageSurface.open && pageSurface.model ? pageSurface.model.items : homeLayout.items
        return items.find(item=>item.id===originId && !!item.appCollection) || null
    }

    // Persist each folder's order and membership through the existing atomic layout setters.
    function saveFolderView(patch) {
        if(!patch || !Object.keys(patch).length)return false
        const model=pageSurface.open && pageSurface.model ? pageSurface.model : homeLayout
        const folder=folderComponent(allApps.originId)
        if(folder){
            const style=Object.assign({},folder.presentation || {})
            style.appGallery=Object.assign({},style.appGallery || {},patch)
            return model.setItemPresentation(folder.id,style)
        }
        const composition=Object.assign({schemaVersion:1,enabled:false},model.composition || {})
        composition.appGallery=Object.assign({},composition.appGallery || {},patch)
        return model.setComposition(composition)
    }

    // Populate the gallery from the same selected apps and group as the authored folder.
    function folderApps(folder, additions, candidatesOnly) {
        const collection=folder?folder.appCollection:{}
        const entries=appCatalog.galleryEntries.filter(app=>!collection.section || app.section===collection.section)
        const included=(collection.ids || []).concat(additions || [])
        const members=collection.mode==="selected"?entries.filter(app=>included.includes(app.id)):entries
        if(candidatesOnly)return collection.mode==="selected"?entries.filter(app=>!included.includes(app.id)):[]
        const registryApps=appRegistry.apps
        const storeApp=registryApps.find(app=>app.id==="app-store")
        return members.concat(collection.showStore!==false && (!folder || storeApp)
            ? [Object.assign({id:"app-store",symbol:"S"},storeApp || {},{name:qsTr("Isolde App Store"),systemShortcut:"store"})] : [],
            !folder || collection.mode==="all" && !collection.section
                ? [{id:"isolde.settings",name:qsTr("Settings"),symbol:"⚙",systemShortcut:"settings"}] : [])
    }

    function openAllAppsFromOrigin(originId) {
        if (!actionDispatcher.dispatch({type:"open-apps"}, originId || "")) {
            galleryReturnPageState = null
            window.launchErrorText = "The app folder could not open."
        }
    }

    function restoreSettingsFromStore() {
        const saved = settingsStoreReturn
        Qt.callLater(() => {
            if (!saved || settingsStoreReturn !== saved || saved.profile !== profileManager.activeId || sessionManager.active) return
            settingsStoreReturn = null
            if (actionDispatcher.dispatch({type:"settings",section:-1}, saved.origin)) {
                allApps.open = false
                settings.openAppsSettings()
            }
        })
    }

    function openStoreFromSettings() {
        const saved = {profile:profileManager.activeId, origin:actionDispatcher.currentOrigin()}
        sessionManager.exitCurrent()
        allApps.open = false
        settingsStoreReturn = saved
        store.themeOrigin = ""
        if (!actionDispatcher.dispatch({type:"launch-app",appId:"app-store"}, saved.origin)) restoreSettingsFromStore()
    }

    function closeAllAppsToOrigin(originId) {
        allApps.clearLaunchAttempt()
        allApps.open = false
        const pageState = galleryReturnPageState
        galleryReturnPageState = null
        if (pageState && pageSurface.restoreAllAppsOrigin(pageState, originId)) return
        else home.restoreFocus(originId)
    }

    function showDesignatedHome() {
        settingsStoreReturn = null
        guideSearchReturn=null
        galleryReturnPageState = null
        searchFromGallery = false
        allApps.open=false
        kodiLibrary.open=false
        commandCenter.open=false
        if(tvGuide.open){guideController.cancel();tvGuide.open=false}
        sessionManager.goHome()
        allApps.clearLaunchAttempt()
        allApps.open=false
        if(homeLayout.homePageId)pageSurface.showPage(homeLayout.homePageId,"",true)
        else if(pageSurface.open)pageSurface.closeAll()
    }
    Component.onCompleted:Qt.callLater(()=>{if(!setupState.guideOpen && homeLayout.homePageId)window.showDesignatedHome()})

    function ambientIdleAllowed() {
        const internalSession=!sessionManager.active || ["settings","store","customize"].indexOf(sessionManager.currentAppType)>=0
        return internalSession && !captureSession.open && !kodiMedia.playbackActive
            && !desktopMode.active && !desktopMode.busy && !appVpn.busy && !actionDispatcher.guideTransitionPending
    }

    function resetIdleTimer() {
        if (!setupState.guideOpen && ambientSettings.enabled && !ambientActive) idleTimer.restart()
    }

    Connections {
        target: typeof localCast === "undefined" ? null : localCast
        function onRemoteCommand(command) { window.handleCommand(command) }
    }

    function handleCommand(command) {
        if (setupState.guideOpen && command !== inputManager.volumeUp
                && command !== inputManager.volumeDown && command !== inputManager.mute) {
            setupWizard.handleCommand(command)
            return
        }
        if (sessionManager.active && sessionManager.currentAppType === "settings" && settings.remoteEditing) {
            settings.handleCommand(command); return
        }
        if (typeof interfaceSounds !== "undefined" && !ambientActive) interfaceSounds.playCommand(command)
        if(appVpn.busy && appVpn.pendingApp){
            if(command===inputManager.back || command===inputManager.home)appVpn.cancel()
            return
        }
        if(desktopMode.busy || desktopMode.active && !desktopMode.nativeMode){if(command===inputManager.back || command===inputManager.home || desktopMode.active && command===inputManager.confirm)desktopMode.cancel();return}
        if(desktopMode.active && desktopMode.nativeMode && (command===inputManager.home || command===inputManager.back)){desktopMode.cancel();return}
        resetIdleTimer()
        if(actionDispatcher.guideTransitionPending){
            if(command===inputManager.home){actionDispatcher.cancelGuidePlayback();window.showDesignatedHome()}
            else if(command===inputManager.back){actionDispatcher.cancelGuidePlayback();guideController.refresh()}
            if(command!==inputManager.volumeUp && command!==inputManager.volumeDown && command!==inputManager.mute)return
        }
        if (subtitleTrackPicker.open) {
            subtitleTrackPicker.handleCommand(command)
            return
        }
        if (kodiMedia.playbackInBackground && command === inputManager.playPause) {
            kodiMedia.playbackControl("pause")
            return
        }
        if (kodiMedia.playbackActive && !kodiMedia.playbackInBackground) {
            if (command === inputManager.home) kodiMedia.playbackControl("home")
            else if (command === inputManager.back) kodiMedia.playbackControl("stop")
            else if ((command === inputManager.menu || command === inputManager.confirm)
                     && kodiMedia.playbackMediaType !== "picture") playbackOptions.showControls()
            else if (command === inputManager.playPause) kodiMedia.playbackControl("pause")
            else if (command === inputManager.navigateLeft) kodiMedia.playbackControl("backward")
            else if (command === inputManager.navigateRight) kodiMedia.playbackControl("forward")
            else if (command === inputManager.navigateUp) actionDispatcher.surfGuide(-1)
            else if (command === inputManager.navigateDown) actionDispatcher.surfGuide(1)
            if (command !== inputManager.volumeUp && command !== inputManager.volumeDown && command !== inputManager.mute) return
        }
        if (command !== inputManager.none && remoteSettings.setupMode)
            remoteSettings.recordTestInput(inputManager.labelForCommand(command))
        if (ambientActive) {
            ambientActive = false
            return
        }
        if (command === inputManager.volumeUp) {
            audioSettings.adjustVolume(audioSettings.volumeStep)
            return
        }
        if (command === inputManager.volumeDown) {
            audioSettings.adjustVolume(-audioSettings.volumeStep)
            return
        }
        if (command === inputManager.mute) {
            audioSettings.toggleMute()
            return
        }
        if (captureSession.open) { captureSession.handleCommand(command); return }
        if (command === inputManager.power) {
            remoteSettings.recordTestInput("Power")
            if (!remoteSettings.sendTvPowerCommand() && !sessionManager.active && !commandCenter.open)
                ambientActive = !ambientActive
            return
        }
        if (subtitleQueue.open) { subtitleQueue.handleCommand(command); return }
        if (resumeRestartDialog.visible) { resumeRestartDialog.handleCommand(command); return }
        if (commandCenter.open) { commandCenter.handleCommand(command); return }
        if(launchErrorOverlay.visible){launchErrorOverlay.handleCommand(command);return}
        if(allApps.open){allApps.handleCommand(command);return}
        // Editor cancellation must run before the global Home route tears down
        // its session; a dirty draft always gets the ordinary exit choice.
        if(sessionManager.active && sessionManager.currentAppType === "settings" && settings.homeEditing){settings.handleCommand(command);return}
        if(!sessionManager.active && pageSurface.editing){pageSurface.handleCommand(command);return}
        if(command===inputManager.home){window.showDesignatedHome();return}
        if(tvGuide.open && !sessionManager.active && !launchErrorOverlay.visible){tvGuide.handleCommand(command);return}
        if (kodiLibrary.open && !sessionManager.active) { kodiLibrary.handleCommand(command); return }
        if (!sessionManager.active && pageSurface.open) {
            pageSurface.handleCommand(command)
        } else if (!sessionManager.active && (home.pageActionsOpen || home.capturingInput || command===inputManager.menu)) {
            home.handleCommand(command)
        } else if (!sessionManager.active && command === inputManager.search) {
            window.openSearchFromPage()
        } else if (command === inputManager.back && sessionManager.active && sessionManager.currentAppType === "settings" && settings.inPage) {
            settings.handleCommand(command)
        } else if (command === inputManager.back && sessionManager.active && sessionManager.currentAppType === "store") {
            if(!store.handleCommand(command))sessionManager.exitCurrent()
        } else if(command===inputManager.back && sessionManager.active && sessionManager.currentAppType==="web"){
            webKiosk.handleCommand(command)
        } else if (command === inputManager.back) {
            if (sessionManager.active)
                sessionManager.exitCurrent()
            else if(home.groupActive || home.widgetActive)
                home.handleCommand(command)
        } else if (command === inputManager.home) {
            sessionManager.goHome()
        } else if (sessionManager.active && sessionManager.currentAppType === "store") {
            store.handleCommand(command)
        } else if (sessionManager.active && sessionManager.currentAppType === "settings") {
            settings.handleCommand(command)
        } else if (sessionManager.active && sessionManager.currentAppType === "web") {
            webKiosk.handleCommand(command)
        } else if (!sessionManager.active) {
            home.handleCommand(command)
        }
    }

    Shortcut { sequence: "Escape"; onActivated: window.handleCommand(inputManager.back) }
    Shortcut { sequence: "Ctrl+M"; onActivated: if (!setupState.guideOpen && !sessionManager.active) {
        window.launchAppFromShell("movies", "")
    } }
    Shortcut { sequence: "Home"; onActivated: window.handleCommand(inputManager.home) }
    Shortcut { sequence: "H"; onActivated: window.handleCommand(inputManager.home) }
    Shortcut { sequence: "Volume Up"; onActivated: window.handleCommand(inputManager.volumeUp) }
    Shortcut { sequence: "Volume Down"; onActivated: window.handleCommand(inputManager.volumeDown) }
    Shortcut { sequence: "Volume Mute"; onActivated: window.handleCommand(inputManager.mute) }
    Shortcut { sequence: "/"; onActivated: if (!setupState.guideOpen && !sessionManager.active) window.openSearchFromPage() }
    Shortcut { sequence: "S"; onActivated: if (!setupState.guideOpen && !sessionManager.active) window.openSearchFromPage() }
    Shortcut { sequence: "A"; onActivated: if (!setupState.guideOpen) ambientActive = true }
    Shortcut {
        sequence: "P"
        onActivated: if (!setupState.guideOpen && !sessionManager.active && !window.ambientActive) {
            sessionManager.launch("settings")
            settings.openSection(5)
        }
    }
    Shortcut { sequence: "K"; onActivated: if (!setupState.guideOpen && !sessionManager.active) home.keepFocusedSource() }
    Shortcut { sequence: "Delete"; onActivated: if (!setupState.guideOpen && !sessionManager.active) home.hideFocusedSource() }

    Timer {
        id: idleTimer
        running: !setupState.guideOpen && ambientSettings.enabled && !window.ambientActive
        repeat: true
        interval: ambientSettings.timeoutMinutes * 60000
        onTriggered: if (!setupState.guideOpen && ambientSettings.enabled && window.ambientIdleAllowed()) window.ambientActive = true
    }

    Item {
        anchors.fill: parent
        anchors.margins: window.safeAreaPixels
        Rectangle {
            anchors.fill:parent;z:1200;visible:desktopMode.busy;color:homeLayout.homeAppearance.surfaceColor
            Column {anchors.centerIn:parent;spacing:24
                Text {text:"Allow the desktop return shortcut in the system dialog.";color:homeLayout.homeAppearance.textColor;font.pixelSize:24}
                Text {text:"Isolde stays open until a return shortcut is granted.";color:homeLayout.homeAppearance.mutedColor;font.pixelSize:18}
                Rectangle {width:parent.width;height:56;radius:12;color:homeLayout.homeAppearance.selectedColor
                    Text {anchors.centerIn:parent;text:"Cancel · Back";color:homeLayout.homeAppearance.textColor;font.pixelSize:20}
                    MouseArea {anchors.fill:parent;onClicked:desktopMode.cancel()}
                }
            }
        }

        Item {
            id: shellSurface
            width: parent.width / window.uiScaleFactor
            height: parent.height / window.uiScaleFactor
            anchors.centerIn: parent
            scale: window.uiScaleFactor
            focus: true
            Keys.onPressed: event => {
                const command = inputManager.commandForKey(event.key)
                if (event.isAutoRepeat && command === inputManager.confirm && settings.powerConfirmation) {
                    event.accepted = true
                    return
                }
                if (window.ambientActive || command !== inputManager.none) {
                    window.handleCommand(command)
                    event.accepted = true
                }
            }

            HomeScreen {
                id: home
                artworkMotionAllowed:window.homeArtworkMotionActive
                anchors.fill: parent
                visible: (!sessionManager.active || (sessionManager.currentAppType === "desktop" || sessionManager.currentAppType === "android")) && !pageSurface.open
                items: homeLayout.components.concat(kodiShelves.items)
                authoredItems: homeLayout.components
                sections: homeLayout.sections.concat(kodiShelves.sections)
                authoredSections: homeLayout.sections
                brandVisible: homeLayout.brandVisible
                backgroundStart: homeLayout.backgroundStart
                backgroundEnd: homeLayout.backgroundEnd
                tileRoundness: homeLayout.tileRoundness
                appearance: homeLayout.appearance
                composition: homeLayout.composition
                grid: homeLayout.grid
                placements: homeLayout.placements
                setItemPlacement: homeLayout.setItemPlacement
                gridCollisions: homeLayout.gridCollisions
                libraryProvider: pageData
                wallpaperSource: homeLayout.wallpaperSource
                wallpaperItem: windowWallpaper
                internetAvailable: networkSettings.internetAvailable
                localNetworkAvailable: networkSettings.localNetworkAvailable
                hasContextualSources: sourceManager.items.length > 0
                sourceWorkflow:({playback:sessionManager.active,setup:setupState.guideOpen,editing:home.editMode})
                onActionActivated: (action, originId) => { if (!setupState.guideOpen && !home.routePanelAction(action)) actionDispatcher.dispatch(action, originId) }
                onSettingsRequested: section => actionDispatcher.dispatch({ type: "settings", section: section }, "")
                onPageBackRequested:home.focusRecoveryHeader()
                onSearchRequested: window.openSearchFromPage()
                onAllAppsRequested: origin => window.openAllAppsFromOrigin(origin)
                onKeepSourceRequested: source => {
                    if (source) sourceManager.promoteSource(source.id)
                }
                onHideSourceRequested: sourceId => sourceManager.hideSource(sourceId)
            }

            Text {
                anchors.top: parent.top; anchors.right: parent.right
                anchors.margins: 16; width: 300; horizontalAlignment: Text.AlignRight
                visible: !sessionManager.active && !pageSurface.open && !window.ambientActive && (!homeLayout.composition.enabled || homeLayout.composition.showProfile === true)
                text: profileManager.activeName + "  ·  P Profiles"
                color: "#AAB5C9"; font.pixelSize: 17; elide: Text.ElideRight
                MouseArea {
                    anchors.fill: parent
                    onClicked: { sessionManager.launch("settings"); settings.openSection(5) }
                }
            }

            MockSessionView {
                anchors.fill: parent
                visible: sessionManager.active && sessionManager.currentAppType !== "desktop" && sessionManager.currentAppType !== "android" && sessionManager.currentAppType !== "store" && sessionManager.currentAppType !== "settings" && sessionManager.currentAppType !== "web"
                appName: sessionManager.currentAppName
                accent: sessionManager.currentAppAccent
                presentationMode: sessionManager.currentPresentationMode
            }

            WebKioskView {
                id: webKiosk
                anchors.fill: parent
                visible: sessionManager.active && sessionManager.currentAppType === "web"
                appName: sessionManager.currentAppName
                accent: sessionManager.currentAppAccent
                url: sessionManager.currentLaunchUrl
                allowedOrigins: sessionManager.currentAllowedOrigins
                appearance:homeLayout.homeAppearance
                onExitRequested:sessionManager.exitCurrent()
            }

            AppStoreView {
                id: store
                anchors.fill: parent
                visible: sessionManager.active && sessionManager.currentAppType === "store"
                entries: appCatalog.allEntries
                property string themeOrigin: ""
                onVisibleChanged: if (visible) themeOrigin = pageSurface.open ? pageSurface.activeId : ""
                appearance: window.shellAppearance("apps", themeOrigin)
                onOperationSettled: { if(visible){window.raise();window.requestActivate();shellSurface.forceActiveFocus()} }
                onOpenRequested: appId => { sessionManager.exitCurrent(); Qt.callLater(()=>sessionManager.launch(appId)) }
            }

            SettingsView {
                id: settings
                anchors.fill: parent
                visible: sessionManager.active && sessionManager.currentAppType === "settings"
                homeItems: homeLayout.items
                availableApps: appRegistry.apps
                artwork: artPacks.artwork
                themes: artPacks.themes
                appearance: window.shellAppearance("settings", "")
                editPageId: pageSurface.open ? pageSurface.activeId : ""
                editComponentId: pageSurface.open ? pageSurface.focusedComponentId : home.focusedItemId
                onPreviewAmbientRequested: window.ambientActive = true
                onStoreRequested: window.openStoreFromSettings()
                onBrowserRequested: appId => { sessionManager.exitCurrent(); Qt.callLater(() => sessionManager.launch(appId)) }
                onPageRequested:id=>{ sessionManager.goHome(); actionDispatcher.dispatch({type:"open-page",pageId:id},"") }
            }

            PageSurface {
                id:pageSurface;anchors.fill:parent;visible:open && (!sessionManager.active || (sessionManager.currentAppType === "desktop" || sessionManager.currentAppType === "android"))
                artworkMotionAllowed:window.homeArtworkMotionActive
                layoutModel:homeLayout;provider:pageData;availableApps:appRegistry.apps;artwork:artPacks.artwork;themes:artPacks.themes
                sourceWorkflow:({playback:sessionManager.active,setup:setupState.guideOpen,editing:pageSurface.editing})
                internetAvailable:networkSettings.internetAvailable;localNetworkAvailable:networkSettings.localNetworkAvailable
                onClosed:origin=>{if(!homeLayout.rootPageVisible)Qt.callLater(()=>window.showDesignatedHome());else home.restoreFocus(origin)}
                onSearchRequested:window.openSearchFromPage()
                onAllAppsRequested:origin=>window.openAllAppsFromOrigin(origin)
                onSettingsRequested:section=>actionDispatcher.dispatch({type:"settings",section:section},"")
                onNavigationRejected:reason=>{window.launchErrorSteamGame=false;window.launchErrorAppId="";window.launchErrorVpn=false;window.launchErrorText=reason}
            }

            AppGallery {
                id: allApps
                anchors.fill: parent
                z: 60
                visible: open && !sessionManager.active
                readonly property var originFolder:window.folderComponent(originId)
                readonly property var additions:originFolder?((originFolder.presentation || {}).appGallery || {}).addedIds:[]
                entries: window.folderApps(originFolder,additions,false)
                availableToAdd:window.folderApps(originFolder,additions,true)
                galleryPresentation: Object.assign({}, appCatalog.galleryPresentation,
                    homeLayout.composition.appGallery || {},
                    pageSurface.open ? Object.assign({hiddenIds:[],orderIds:[]},
                        (pageSurface.model && pageSurface.model.composition.appGallery) || {}) : {},
                    originFolder ? Object.assign((originFolder.presentation || {}).galleryTitle
                        || (originFolder.presentation || {}).folderOnly || originFolder.appCollection.mode==="selected" || originFolder.appCollection.section
                        ? {title:(originFolder.presentation || {}).galleryTitle || originFolder.name} : {},{
                        hiddenIds:[],orderIds:originFolder.appCollection.ids || []},(originFolder.presentation || {}).appGallery || {}) : {},
                    {favoriteIds: (homeLayout.composition.appGallery || {}).favoriteIds || []})
                appearance: window.shellAppearance("apps", pageSurface.open ? pageSurface.activeId : "")
                internetAvailable: networkSettings.internetAvailable
                localNetworkAvailable: networkSettings.localNetworkAvailable
                onFavoriteChanged: (appId, favorite) => {
                    if (!homeLayout.setGalleryFavorite(appId, favorite)) allApps.feedback = homeLayout.errorString
                    else allApps.feedback = ""
                }
                onFolderEdited: patch => {
                    allApps.feedback = window.saveFolderView(patch) ? "" : qsTr("The folder could not be saved.")
                }
                onLaunchRequested: appId => {
                    allApps.dispatchFromGallery(actionDispatcher, {type:"launch-app",appId:appId})
                }
                onStoreRequested: {
                    allApps.dispatchFromGallery(actionDispatcher, {type:"launch-app",appId:"app-store"})
                }
                onSettingsRequested: {
                    allApps.dispatchFromGallery(actionDispatcher, {type:"settings",section:-1})
                }
                onCloseRequested: origin => {
                    if (!origin) window.showDesignatedHome()
                    else window.closeAllAppsToOrigin(origin)
                }
                onSearchRequested: window.openSearchFromPage()
            }

            AmbientOverlay {
                id: ambientScreen
                scaleFactor: window.uiScaleFactor
                active: window.ambientActive
                onDismissRequested: window.ambientActive = false
            }

            Rectangle {
                id: launchErrorOverlay
                SurfacePalette {id:errorTheme;appearance:window.shellAppearance("apps", pageSurface.open ? pageSurface.activeId : "")}
                anchors.fill: parent
                visible: window.launchErrorText.length > 0
                z: 70
                color: errorTheme.scrim

                function handleCommand(command) {
                    if (command === inputManager.back || command === inputManager.home) {
                        window.launchErrorText = ""
                        window.launchErrorAppId = ""
                        if(window.launchErrorReturnToGallery && command === inputManager.home)window.showDesignatedHome()
                        window.launchErrorReturnToGallery = false
                        window.launchErrorVpn = false
                        window.launchErrorSteamGame = false
                    } else if (command === inputManager.confirm && window.launchErrorAppId.length) {
                        const retryId = window.launchErrorAppId
                        const retryFromGallery = window.launchErrorReturnToGallery
                        window.launchErrorText = ""
                        window.launchErrorAppId = ""
                        window.launchErrorReturnToGallery = false
                        window.launchErrorVpn = false
                        if (retryFromGallery) {
                            allApps.dispatchFromGallery(actionDispatcher, {type:"launch-app",appId:retryId})
                        } else sessionManager.launch(retryId)
                    } else if (command === inputManager.navigateRight && (window.launchErrorAppId.length || window.launchErrorVpn)) {
                        const returnToGallery = window.launchErrorReturnToGallery
                        const vpnError = window.launchErrorVpn
                        window.launchErrorText = ""
                        window.launchErrorAppId = ""
                        window.launchErrorReturnToGallery = false
                        window.launchErrorVpn = false
                        if(returnToGallery) {
                            allApps.dispatchFromGallery(actionDispatcher, vpnError
                                ? {type:"settings",section:6} : {type:"launch-app",appId:"app-store"})
                        } else {
                            sessionManager.launch(vpnError ? "settings" : "app-store")
                            if(vpnError)settings.openSection(6)
                        }
                    } else if (!window.launchErrorVpn && command === inputManager.navigateLeft && window.launchErrorAppId.length && appCatalog.isInstalled(window.launchErrorAppId)) {
                        appCatalog.uninstall(window.launchErrorAppId)
                        window.launchErrorText = ""
                        window.launchErrorAppId = ""
                    }
                }

                Rectangle {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 120, 820)
                    height: 360
                    radius: 22
                    color: errorTheme.elevated
                    border.width: 3
                    border.color: errorTheme.error

                    Column {
                        anchors.fill: parent
                        anchors.margins: 34
                        spacing: 18
                        Text {
                            text: window.launchErrorSteamGame ? "STEAM GAME" : window.launchErrorAppId.length ? "APP DIDN'T START" : "ACTION NEEDED"
                            color: errorTheme.error
                            font.pixelSize: 34 * errorTheme.textScale
                            font.weight: Font.DemiBold
                            font.letterSpacing: 4
                        }
                        Text {
                            text: window.launchErrorText
                            color: errorTheme.elevatedText
                            font.pixelSize: 22 * errorTheme.textScale
                            wrapMode: Text.WordWrap
                            width: parent.width
                        }
                        Text {
                            text: window.launchErrorVpn ? "The app was not opened. Retry or open VPN settings; your app and configuration are unchanged."
                                : window.launchErrorSteamGame ? "Close this message, check Steam if needed, then select Play from the game details to retry."
                                : window.launchErrorAppId.length ? "Isolde returned to Home instead of leaving you in the desktop. You can retry, open the App Store, or uninstall the package." : "The app was not started. Your installed package and configuration have not been changed."
                            color: errorTheme.elevatedMuted
                            font.pixelSize: 17 * errorTheme.textScale
                            wrapMode: Text.WordWrap
                            width: parent.width
                        }
                        Rectangle { width: parent.width; height: 1; color: errorTheme.outline }
                        Text {
                            text: window.launchErrorVpn ? "Enter Retry    → VPN settings    Esc Close" : window.launchErrorAppId.length ? "Enter Retry    → App Store    ← Uninstall    Esc Close" : "Esc Close"
                            color: errorTheme.elevatedText
                            font.pixelSize: 18 * errorTheme.textScale
                            font.weight: Font.DemiBold
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        z: 1000
        color: "#080C18"
        visible: setupState.guideOpen
        MouseArea { anchors.fill: parent }
        Item {
            anchors.fill: parent
            anchors.margins: window.safeAreaPixels
            SetupWizard {
                id: setupWizard
                layoutModel: homeLayout
                anchors.centerIn: parent
                width: parent.width / window.uiScaleFactor
                height: parent.height / window.uiScaleFactor
                scale: window.uiScaleFactor
                Keys.onPressed: event => {
                    const command = inputManager.commandForKey(event.key)
                    if (command === inputManager.none)
                        return
                    event.accepted = true
                    if (!event.isAutoRepeat || command !== inputManager.confirm)
                        window.handleCommand(command)
                }
                onInitialSetupFinished: {
                    shellSurface.forceActiveFocus()
                    window.showDesignatedHome()
                }
                onReviewClosed: {
                    if (sessionManager.currentAppType === "settings") {
                        settings.forceActiveFocus()
                    } else {
                        shellSurface.forceActiveFocus()
                        window.showDesignatedHome()
                    }
                }
            }
        }
    }

    KodiLibraryView { id: kodiLibrary; anchors.fill: parent; z: 900; provider:pageData;property string themeOrigin: "";appearance: window.shellAppearance("kodi", themeOrigin) }
    property var pendingGuideSearchReturn:null
    property var guideSearchReturn:null
    property var linguistSearchReturn:null
    GuideView {
        id:tvGuide
        overlayOnly:true
        readonly property real availableWidth:Math.max(1,(parent.width-2*window.safeAreaPixels)/window.uiScaleFactor)
        readonly property real availableHeight:Math.max(1,(parent.height-2*window.safeAreaPixels)/window.uiScaleFactor)
        x:window.safeAreaPixels+(availableWidth-width)*window.uiScaleFactor*overlayHorizontal
        y:window.safeAreaPixels+(availableHeight-height)*window.uiScaleFactor*overlayVertical
        width:availableWidth*(inOverlay?overlayWidthFraction:1)
        height:availableHeight*(inOverlay?overlayHeightFraction:1)
        scale:window.uiScaleFactor;transformOrigin:Item.TopLeft;z:950
        controller:guideController;dispatcher:actionDispatcher;options:homeLayout.studioOptions.guide;appearance:homeLayout.homeAppearance
        groupMedia: kodiMedia
        colorSettings:homeLayout.studioOptions.colorPicker
        suppressed:sessionManager.active || (kodiMedia.playbackActive && !tuning) || actionDispatcher.guideTransitionPending || launchErrorOverlay.visible
        onClosed:origin=>{
            const state=window.guideSearchReturn;window.guideSearchReturn=null
            if(state){commandCenter.open=true;Qt.callLater(()=>{commandCenter.selectedIndex=state.index;commandCenter.focusArea=state.area;commandCenter.lastHeader=state.header})}
            else if(!kodiLibrary.open){if(pageSurface.open)pageSurface.restoreOrigin(origin);else home.restoreFocus(origin)}
        }
    }
    CommandCenter {
        id: commandCenter
        x: window.safeAreaPixels
        y: window.safeAreaPixels
        width: Math.max(1, (parent.width - 2 * window.safeAreaPixels) / window.uiScaleFactor)
        height: Math.max(1, (parent.height - 2 * window.safeAreaPixels) / window.uiScaleFactor)
        scale: window.uiScaleFactor
        transformOrigin: Item.TopLeft
        z: 1100
        apps: appRegistry.apps
        packages: appCatalog.entries
        searchSettings: searchPreferences
        onlineDiscovery: discoveryProvider
        playbackPreferences: kodiService
        appearance:window.shellAppearance("search", themeOrigin)
        property string themeOrigin: ""
        property bool playbackOriginLibraryOpen: false
        movieSearchClient: searchMovies
        showSearchClient: searchShows
        episodeSearchClient: searchEpisodes
        mediaCollections: kodiMedia.collections
        shellActions:homeLayout.studioOptions.actions || []
        onShellActionRequested:action=>{
            window.pendingGuideSearchReturn={index:commandCenter.selectedIndex,area:commandCenter.focusArea,header:commandCenter.lastHeader}
            actionDispatcher.dispatch(action,"")
            window.pendingGuideSearchReturn=null
        }
        onCloseRequested: {
            open = false
            if (window.searchFromGallery) {
                window.searchFromGallery = false
                allApps.resumeAfterApp(true)
            }
        }
        onLinguistRequested: {
            window.linguistSearchReturn={index:commandCenter.selectedIndex,area:commandCenter.focusArea,header:commandCenter.lastHeader}
            open = false; subtitleQueue.open = true
        }
        onLaunchApp: appId => { kodiLibrary.open = false; window.launchAppFromShell(appId) }
        onInstallPackage: packageId => {
            kodiLibrary.open = false
            appCatalog.install(packageId)
            sessionManager.launch("app-store")
        }
        onSetupPackage: packageId => {
            kodiLibrary.open = false
            appCatalog.completeSetup(packageId)
            sessionManager.launch("app-store")
        }
        onOpenSettings: section => {
            kodiLibrary.open = false
            if (sessionManager.launch("settings")) settings.openSection(section)
        }
        onMediaRequested: (mediaType, mediaId, query, collectionId, pageStart, resumePosition) => {
            commandCenter.playbackOriginLibraryOpen = kodiLibrary.open
            kodiLibrary.open = true
            kodiLibrary.returnToHomeAfterPlayback = false
            kodiLibrary.returnToSearchAfterPlayback = mediaType === "movie" || mediaType === "episode"
            if (mediaType === "collection") kodiMedia.openCollection(collectionId)
            else if (mediaType === "show") kodiMedia.openShowResult(query, mediaId, pageStart)
            else if (resumePosition > 0 && (mediaType === "movie" || mediaType === "episode")) {
                resumeRestartDialog.resumePosition = resumePosition
                resumeRestartDialog.mediaTitle = query
                resumeRestartDialog.mediaId = mediaId
                resumeRestartDialog.mediaKind = mediaType
                resumeRestartDialog.show()
            } else {
                kodiMedia.playMedia(mediaType, mediaId, true)
            }
        }
        onPageSourceRequested: (pageId, sourceId, kind, view, value) => {
            if (pageId && pageSurface.activeId !== pageId) pageSurface.showPage(pageId, "", true)
        }
    }
    SubtitleQueue {
        id: subtitleQueue
        anchors.fill: parent
        service: subtitleService
        kodiClient: kodiMedia
        repository: onlineSubtitleRepository
        webEnabled: searchPreferences.webEnabled
        appearance: window.shellAppearance("search", commandCenter.themeOrigin)
        onCloseRequested: {
            open = false
            const state=window.linguistSearchReturn;window.linguistSearchReturn=null
            commandCenter.open = true
            if(state)Qt.callLater(()=>{commandCenter.selectedIndex=state.index;commandCenter.focusArea=state.area;commandCenter.lastHeader=state.header})
        }
    }
    SubtitleTrackPicker {
        id: subtitleTrackPicker
        anchors.fill: parent
        kodiClient: kodiMedia
        appearance: window.shellAppearance("kodi", "")
        onCloseRequested: open = false
    }
    PlaybackOptionsWindow { id:playbackOptions;kodiClient:kodiMedia;appearance:window.shellAppearance("kodi",kodiLibrary.themeOrigin);uiScale:window.uiScaleFactor;safeInset:window.safeAreaPixels }
    ResumeRestartDialog {
        id:resumeRestartDialog
        z: 901
        appearance:window.shellAppearance("kodi",kodiLibrary.themeOrigin)
        onClosed:(resume)=>kodiMedia.playMedia(resumeRestartDialog.mediaKind, resumeRestartDialog.mediaId, resume)
        onCancelled: {
            kodiLibrary.returnToSearchAfterPlayback = false
            kodiLibrary.searchReturnRequested()
        }
    }
    CaptureSessionView {
        id: captureSession
        anchors.fill: parent
        artworkResolver: window.captureFallbackArtwork
        artworkConfiguration: homeLayout.composition.captureInputArtwork || ({})
        onReturned: (originId, goHome) => {
            if (goHome) { sessionManager.goHome(); if (pageSurface.open) pageSurface.closeAll(); else home.restoreFocus(originId) }
            else if (pageSurface.open) pageSurface.restoreOrigin(originId)
            else home.restoreFocus(originId)
        }
        onConfigureRequested: originId => {
            if (actionDispatcher.dispatch({type: "settings", section: 4}, originId))
                settings.openCaptureSettings()
        }
    }

    function captureFallbackArtwork(input, originId) {
        const configured = homeLayout.captureArtworkSource(input)
        if (configured) return configured
        const lists = pageSurface.open && pageSurface.model
            ? [pageSurface.model.items, homeLayout.components] : [homeLayout.components]
        let fallback = ""
        for (let m = 0; m < lists.length; ++m) {
            const items = lists[m] || []
            for (let i = 0; i < items.length; ++i) {
                const item = items[i]
                const firstAction = item.actions && item.actions.length>0 ? item.actions[0] : undefined
                if (!firstAction || firstAction.type !== "switch-input"
                        || firstAction.input !== input || !item.customLogo) continue
                const resolved = homeLayout.resolveArtwork(item.customLogo)
                if (!resolved) continue
                if (item.id === originId) return resolved
                if (!fallback) fallback = resolved
            }
        }
        return fallback
    }

    function captureOriginRect(originId) {
        if (pageSurface.open) return pageSurface.sourceRect(originId, captureSession)
        const rect = home.editorRectFor(originId)
        if (!rect) return null
        const point = home.mapToItem(captureSession, rect.x, rect.y)
        return {x: point.x, y: point.y, width: rect.width, height: rect.height}
    }

    Connections {
        target: appVpn
        function onFailed(appId,message){
            window.launchErrorReturnToGallery = allApps.vpnLaunchFailed(appId)
            window.launchErrorVpn=true;window.launchErrorAppId=appId;window.launchErrorText=message
        }
    }
    Rectangle {
        anchors.fill:parent;z:1200
        visible:appVpn.busy && !!appVpn.pendingApp
        color:homeLayout.homeAppearance.surfaceColor
        Column {
            anchors.centerIn:parent;width:parent.width*0.7;spacing:24
            Text {width:parent.width;wrapMode:Text.WordWrap;text:"Connecting to your app’s VPN location…";color:homeLayout.homeAppearance.textColor;font.pixelSize:28}
            Text {width:parent.width;wrapMode:Text.WordWrap;text:"Checking the country before opening the app. Back cancels and restores the previous connection.";color:homeLayout.homeAppearance.textColor;font.pixelSize:20}
        }
    }
    Connections {
        target: sessionManager
        function onReturnedHome(appId) {
            if(appId && store.returnAppId===appId){store.returnAppId="";Qt.callLater(()=>sessionManager.launch("app-store"))}
            else if(appId === "app-store" && settingsStoreReturn && !store.returnAppId) {
                allApps.open=false
                window.restoreSettingsFromStore()
            }
        }
        function onSessionRejected(reason) {
            window.launchErrorSteamGame=false
            window.launchErrorVpn=false
            window.launchErrorAppId = ""
            window.launchErrorText = reason
        }
        function onLaunchDeferred(reason) {
            window.launchErrorSteamGame=false
            window.launchErrorVpn=false
            window.launchErrorAppId = ""
            window.launchErrorText = reason
        }
        function onSessionFailed(appId, reason) {
            window.launchErrorSteamGame=false
            window.launchErrorVpn=false
            if (appCatalog.isInstalled(appId))
                appCatalog.markFailed(appId, reason)
            window.launchErrorAppId = appId
            window.launchErrorText = reason
            if (allApps.launchPending) {
                allApps.launchPending = false
                window.launchErrorReturnToGallery = true
                allApps.resumeAfterApp()
            }
        }
        function onSteamGameFailed(steamAppId, reason) {
            window.launchErrorSteamGame=true
            window.launchErrorVpn=false
            window.launchErrorAppId=""
            window.launchErrorText=reason
        }
    }
    Connections {
        target:kodiMedia
        function onPlaybackReturned(home){
            if(tvGuide.open){if(home){tvGuide.open=false;window.showDesignatedHome()}else guideController.refresh()}
            if(home && pageSurface.open && !kodiLibrary.returnToSearchAfterPlayback)pageSurface.closeAll()
            if(!sessionManager.active && !desktopMode.active){window.raise();window.requestActivate()}
        }
    }
    Connections {
        target: actionDispatcher
        function onAllAppsRequested(originId) {
            commandCenter.open = false
            galleryReturnPageState = pageSurface.open ? pageSurface.allAppsOriginState() : null
            allApps.showForOrigin(originId)
        }
        function onSearchRequested(originId) { window.openSearchFromPage() }
        // Existing shortcuts and search results open over the surface they came from.
        function onGuideRequested(origin,presentation,focusChannelId){window.guideSearchReturn=window.pendingGuideSearchReturn;commandCenter.open=false;tvGuide.showFocused(origin,presentation,focusChannelId)}
        function onRestoreFocusRequested(originId) {
            if(tvGuide.open)return
            if (kodiLibrary.returnToSearchAfterPlayback) return
            if(originId==="all-apps") allApps.restoreAfterAction()
            else if (pageSurface.open) pageSurface.restoreOrigin(originId); else home.restoreFocus(originId)
        }
        function onPageRequested(id,originId) {commandCenter.open=false;if(id)pageSurface.showPage(id,originId,false);else{sessionManager.goHome();pageSurface.closeAll();home.restoreFocus(originId)}}
        function onRejected(reason) {
            // Keep live tune failures in the Guide so Confirm retries the same highlighted channel.
            if (tvGuide.open && kodiMedia.playbackTimeline.state === "failed"
                    && ["channel", "stream"].includes(kodiMedia.playbackMediaType)
                    && reason === kodiMedia.playbackStatus) return
            window.launchErrorSteamGame=false
            window.launchErrorAppId = ""
            window.launchErrorText = reason
        }
        function onLibraryRequested(returnHome) {
            kodiLibrary.themeOrigin = commandCenter.open ? commandCenter.themeOrigin : pageSurface.open ? pageSurface.activeId : ""
            commandCenter.open = false
            kodiLibrary.returnToHomeAfterPlayback = returnHome
            kodiLibrary.open = true
        }
        function onCaptureSessionRequested(input, originId) {
            commandCenter.open = false
            captureSession.openSession(input, originId, window.captureOriginRect(originId))
        }
        function onSettingsRequested(section) { if (section < 0) settings.inPage = false; else settings.openSection(section) }
    }
    Connections {
        target: kodiLibrary
        function onSearchReturnRequested() { kodiLibrary.open = commandCenter.playbackOriginLibraryOpen; commandCenter.open = true }
        function onSearchRequested() { commandCenter.themeOrigin = kodiLibrary.themeOrigin; commandCenter.pageId = ""; commandCenter.pageSources = []; commandCenter.open = true }
    }
}
