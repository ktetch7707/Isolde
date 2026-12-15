import QtQuick
import QtTest
import "../../qml" as App

Item {
    width:1280;height:720
    QtObject {
        id:client
        property int requests:0
        property int invalidations:0
        property bool busy:false
        property bool connected:true
        property var items:[]
        property int pageStart:0
        property int totalMovies:0
        signal changed()
        function openView(kind,view,query){requests++}
        function invalidate(reason){invalidations++}
    }
    Component {id:searchComponent;App.CommandCenter {width:1280;height:720;apps:[];packages:[];movieSearchClient:client;showSearchClient:client;episodeSearchClient:client}}
    Component {id:keyboardComponent;App.OnScreenKeyboard {width:1000;height:400}}
    Component {id:displayComponent;App.DisplaySettingsView {width:1000;height:700}}
    Component {id:editorComponent;App.PageStudioView {width:1280;height:720;layoutModel:homeLayout}}
    QtObject {
        id: networkSettings
        property bool wifiEnabled: false
        property var devices: []
        property var wifiNetworks: []
        property var savedConnections: []
        property var connectionDetails: []
        property string summary: "Isolated network boundary"
        property string connectivity: "Offline"
        property string errorString: ""
        property string requestedSsid: ""
        property int connectRequests: 0
        signal wifiConnectionFinished(bool connected, string message)
        // Record the request at the network boundary without touching the guest's connection.
        function connectToWifi(ssid, password, hidden) {
            requestedSsid = ssid
            connectRequests++
            return true
        }
        // Simulate cancel while the fixture owns a pending request.
        function cancelWifiConnection() { wifiConnectionFinished(false, "") }
    }
    QtObject {
        id: themeCatalog
        property var storeOptions: ({platforms:[{type:"web",label:"Web apps"}],columns:2,spacing:20,cardHeight:142})
        property bool busy: false
        property bool onlineStoreSearch: false
        property string errorString: ""
        property string storeSourceName: "Isolated catalog boundary"
        signal packageInstalled(string appId)
    }
    Component {id:networkComponent;App.NetworkSettingsView {
        width:1280;height:720
        Keys.onPressed: event => {const command=inputManager.commandForKey(event.key);if(command!==inputManager.none){handleCommand(command);event.accepted=true}}
    }}
    Component {id:setupNetworkComponent;App.SetupNetworkPage {
        width:1280;height:720
        property int continues: 0
        onContinueRequested: continues++
        Keys.onPressed: event => {const command=inputManager.commandForKey(event.key);if(command!==inputManager.none){handleCommand(command);event.accepted=true}}
    }}
    QtObject {
        id: setupState
        property bool complete: false
        property bool failSave: false
        property int saveAttempts: 0
        // Control the persistence result without writing the VM user's receipt.
        function finish() {
            if (complete) return true
            saveAttempts++
            if (failSave) return false
            complete = true
            return true
        }
        // Reflect session-only access after a failed save.
        function continueForSession() { complete = true }
    }
    Component {id:setupWizardComponent;App.SetupWizard {
        width:900;height:500;layoutModel:homeLayout
        property int homeEntries: 0
        property int returns: 0
        onInitialSetupFinished: homeEntries++
        onReviewClosed: returns++
        Keys.onPressed: event => {const command=inputManager.commandForKey(event.key);if(command!==inputManager.none){handleCommand(command);event.accepted=true}}
    }}
    QtObject {id:galleryRegistry;property var apps:[{id:"one",name:"One",type:"web",symbol:"1"},{id:"two",name:"Two",type:"web",symbol:"2"},{id:"three",name:"Three",type:"web",symbol:"3"}]}
    Component {id:galleryComponent;App.PageAppCarousel {width:1000;height:250;registry:galleryRegistry;style:({layout:{visibleColumns:2}})}}
    Component {id:preferencesComponent;App.StoreSettingsView {width:800;height:600;catalog:themeCatalog}}
    Component {id:storeComponent;App.AppStoreView {width:1280;height:720;catalog:themeCatalog;entries:[{id:"theme-app",name:"Theme fixture",type:"web",storeType:"web",category:"Local",description:"Appearance changes do not operate the app catalog.",publisher:"Fixture",accent:"#334455",symbol:"F",compatible:true,installed:false}]}}
    QtObject {
        id: audioSettings
        property int volume: 50
        property bool muted: false
        property bool mixerAvailable: true
        property var outputs: []
        property string startupPolicy: "remember"
        property int startupVolume: 50
        property int tvReferenceVolume: 50
        property string volumeMode: "isolde"
        property int volumeStep: 5
        property string outputStatus: "Isolated output"
        property bool testPlaying: false
        property string testStatus: ""
        property string backendStatus: "Isolated audio"
        function stopTestSound() {}
    }
    QtObject {
        id: ambientSettings
        property bool enabled: true
        property int timeoutMinutes: 5
        property string mode: "slideshow"
        property int slideshowSeconds: 15
        property int photoCount: 3
        property string photoDirectory: "/isolated/photos"
        property string imageFit: "fill"
        property bool shuffle: false
        property bool showClock: true
        property bool showDate: true
        property bool showSystemHint: true
        property string errorString: ""
        property var pageIds: []
        property var photoUrls: []
        function setPageIds(ids,activate){pageIds=ids.slice();if(activate)mode="pages";return true}
    }
    Component {id:audioComponent;App.AudioSettingsView {width:800;height:600}}
    Component {id:ambientComponent;App.AmbientSettingsView {width:800;height:600}}
    Component {id:ambientScreenComponent;App.AmbientScreen {width:1280;height:720;settings:ambientSettings}}
    Component {id:screensaverPagePickerComponent;App.ScreensaverPagePicker {
        width:800;height:600;z:1;layoutModel:homeLayout;settingsModel:ambientSettings
        Rectangle {anchors.fill:parent;z:-1;color:"#0d0f16"}
    }}
    TestCase {
        name:"ShellAppearance";when:windowShown
        property var editor:null
        function init(){failOnWarning(/Binding loop detected|ReferenceError|TypeError/);client.requests=0;client.invalidations=0}
        function cleanup(){if(editor){editor.close();editor=null}}
        function settle(){let done=false;Qt.callLater(()=>Qt.callLater(()=>{done=true}));tryVerify(()=>done)}
        function palette(light){return light?{surfaceColor:"#ffffff",selectedColor:"#000000",textColor:"#000000",mutedColor:"#333333",focusColor:"#000000",selectedTextColor:"#ffffff",selectedFocusColor:"#ffffff",inputColor:"#eeeeee",inputTextColor:"#000000",highContrast:true,motionEnabled:false}:{surfaceColor:"#202126",selectedColor:"#353039",textColor:"#f5f1f3",mutedColor:"#cccccc",focusColor:"#c994a5",inputColor:"#353039",inputTextColor:"#ffffff"}}
        function test_settings_values_remain_readable_data() {return test_nested_surface_roles_data()}
        function test_settings_values_remain_readable(data) {
            const tokens=studioFixture.surfacePalette(data.raw)
            const audio=createTemporaryObject(audioComponent,parent,{appearance:tokens})
            verify(audio!==null);settle()
            const value=findChild(audio,"audioVolumeValue"),bar=findChild(audio,"audioVolumeBar"),fill=findChild(audio,"audioVolumeFill")
            verify(value!==null && bar!==null && fill!==null)
            compare(value.text,"50%");compare(value.color,tokens.backgroundTextColor)
            compare(fill.color,tokens.inputTextColor);compare(fill.width,bar.width/2)
            verify(value.y+value.height<=bar.y,"Volume text must not overlap either progress color")
            audio.appearance=studioFixture.surfacePalette(test_nested_surface_roles_data()[0].raw);settle()
            compare(value.text,"50%");compare(audio.selectedIndex,0);compare(audioSettings.volume,50)
            audio.appearance=tokens;settle()
            if(studioFixture.artifacts)grabImage(audio).save(studioFixture.artifacts+"/studio-test-shell-audio-"+data.tag+".png")
            audio.visible=false
            const ambient=createTemporaryObject(ambientComponent,parent,{appearance:tokens})
            verify(ambient!==null);settle()
            const selected=findChild(ambient,"ambientValue-0"),ordinary=findChild(ambient,"ambientValue-1")
            verify(selected!==null && ordinary!==null)
            compare(selected.text,"On");compare(selected.color,tokens.selectedTextColor)
            compare(ordinary.color,tokens.textColor)
            ambient.selectedIndex=1;settle()
            compare(selected.color,tokens.textColor);compare(ordinary.color,tokens.selectedTextColor)
            compare(ambientSettings.timeoutMinutes,5);verify(ambientSettings.enabled)
            if(studioFixture.artifacts)grabImage(ambient).save(studioFixture.artifacts+"/studio-test-shell-ambient-"+data.tag+".png")
        }
        // Theme-first browsing uses Lounge until a layout is chosen and saves only on Apply.
        function test_setup_theme_then_layout() {
            setupState.complete = false
            setupState.failSave = false
            setupState.saveAttempts = 0
            const wizard = createTemporaryObject(setupWizardComponent, parent)
            verify(wizard !== null)
            wizard.width = 1280
            wizard.height = 720
            const initialSkin = homeLayout.activeSkinId
            compare(findChild(wizard, "setupStart").text, "Continue")
            keyClick(Qt.Key_Return)
            verify(wizard.networkOpen)
            keyClick(Qt.Key_Escape)
            verify(findChild(wizard, "setupStart").activeFocus)
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Return)
            compare(wizard.step, "build")
            verify(wizard.choices[0].indexOf("Sidebar library") >= 0)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Return)
            compare(wizard.step, "colors")
            compare(wizard.choices, wizard.palettes.map(entry => entry.name))
            verify(wizard.preview !== null)
            compare(wizard.starters[wizard.starterIndex].id, "layout-sidebar")
            verify(wizard.previewHome.items.some(item => item.id === "featured-shelf"))
            compare(wizard.sampleMedia.length, 4)
            for (const theme of wizard.palettes)
                compare(Object.keys(theme.colors).length, 4)
            if (studioFixture.artifacts) {
                wait(350)
                grabImage(wizard).save(studioFixture.artifacts + "/studio-test-setup-theme-midnight.png")
            }
            const second = findChild(wizard, "setupChoice1")
            mouseMove(second, second.width / 2, second.height / 2)
            tryCompare(wizard, "selected", 1)
            verify(wizard.previewHome.items.some(item => item.id === "featured-shelf"))
            compare(homeLayout.activeSkinId, initialSkin)
            if (studioFixture.artifacts) {
                wait(350)
                grabImage(wizard).save(studioFixture.artifacts + "/studio-test-setup-theme-chooser.png")
            }
            keyClick(Qt.Key_Return)
            compare(wizard.step, "build")
            verify(wizard.choices[1].indexOf("Porcelain") >= 0)
            keyClick(Qt.Key_Up)
            keyClick(Qt.Key_Return)
            compare(wizard.step, "layout")
            compare(wizard.paletteIndex, 1)
            compare(wizard.choices, wizard.starters.map(entry => entry.name))
            verify(wizard.preview !== null)
            if (studioFixture.artifacts) {
                wizard.focusChoice(0)
                wait(350)
                grabImage(wizard).save(studioFixture.artifacts + "/studio-test-setup-layout-sidebar.png")
                wizard.focusChoice(2)
                wait(350)
                grabImage(wizard).save(studioFixture.artifacts + "/studio-test-setup-layout-chooser.png")
            }
            keyClick(Qt.Key_Return)
            compare(wizard.step, "build")
            compare(homeLayout.activeSkinId, initialSkin)
            compare(setupState.saveAttempts, 0)
            wizard.focusChoice(2)
            keyClick(Qt.Key_Return)
            compare(wizard.homeEntries, 1)
            compare(setupState.saveAttempts, 1)
        }

        // Layout-first keeps the chosen arrangement when changing or canceling a theme.
        function test_setup_quick_build_draft() {
            setupState.complete = false
            setupState.failSave = false
            const original = studioFixture.disk()
            const wizard = createTemporaryObject(setupWizardComponent, parent)
            verify(wizard !== null)
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Return)
            wizard.focusChoice(0)
            keyClick(Qt.Key_Return)
            compare(wizard.step, "layout")
            wizard.focusChoice(2)
            keyClick(Qt.Key_Return)
            compare(wizard.step, "build")
            compare(wizard.starterIndex, 2)
            verify(wizard.choices[0].indexOf("Shortcut grid") >= 0)
            wizard.focusChoice(1)
            keyClick(Qt.Key_Return)
            compare(wizard.step, "colors")
            wizard.focusChoice(1)
            verify(wizard.previewHome.items.some(item => item.id === "open-library-movies"))
            keyClick(Qt.Key_Escape)
            compare(wizard.step, "build")
            compare(wizard.starterIndex, 2)
            compare(wizard.paletteIndex, 0)
            compare(studioFixture.disk(), original)
        }

        // Blank must be reachable through the same setup controls as a populated starter.
        function test_blank_layout_preview_keeps_profile_unchanged() {
            setupState.complete = false
            const original = studioFixture.disk()
            const wizard = createTemporaryObject(setupWizardComponent, parent)
            verify(wizard !== null)
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Return)
            compare(wizard.step, "layout")
            const index = wizard.choices.indexOf("Blank")
            verify(index >= 0)
            for (let i = 0; i < index; i++) keyClick(Qt.Key_Down)
            compare(wizard.selected, index)
            keyClick(Qt.Key_Return)
            compare(wizard.step, "build")
            verify(wizard.previewHome !== null)
            compare(wizard.previewHome.items.length, 0)
            wizard.focusChoice(3)
            keyClick(Qt.Key_Return)
            verify(wizard.trying)
            keyClick(Qt.Key_Escape)
            verify(!wizard.trying)
            compare(studioFixture.disk(), original)
        }

        // A failed save keeps the retry focused and permits session-only access.
        function test_setup_failed_save_keeps_an_actionable_exit() {
            setupState.complete = false
            setupState.failSave = true
            setupState.saveAttempts = 0
            const wizard = createTemporaryObject(setupWizardComponent, parent)
            verify(wizard !== null)
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Return)
            wizard.focusChoice(2)
            keyClick(Qt.Key_Return)
            const primary = findChild(wizard, "setupStart")
            compare(primary.text, "Retry")
            verify(primary.activeFocus)
            verify(!setupState.complete)
            keyClick(Qt.Key_Down)
            wizard.handleCommand(inputManager.confirm)
            compare(wizard.homeEntries, 1)
            compare(setupState.saveAttempts, 1)
            setupState.failSave = false
        }

        // Back from a repeat guide returns to Settings without asking to save completion again.
        function test_setup_repeat_returns_to_settings() {
            setupState.complete = true
            setupState.saveAttempts = 0
            const wizard = createTemporaryObject(setupWizardComponent, parent)
            verify(wizard !== null)
            compare(findChild(wizard, "setupStart").text, "Done")
            keyClick(Qt.Key_Escape)
            compare(wizard.returns, 1)
            compare(wizard.homeEntries, 0)
            compare(setupState.saveAttempts, 0)
        }

        // Cover the same setup component used by the wizard with wired, Wi-Fi, and offline fixtures.
        function test_setup_network_defaults_data() {
            return [
                {tag: "wired", devices: [{type: "ethernet", state: "connected"}], networks: [], name: "Wired connection", primary: "Use this connection", connectivity: "full", status: "Internet available"},
                {tag: "wifi", devices: [{type: "wifi", state: "connected", connection: "Saved profile"}], networks: [{ssid: "Home Wi-Fi", active: true, security: "WPA2"}], name: "Home Wi-Fi", primary: "Use this connection", connectivity: "portal", status: "This network may need a sign-in to use the internet."},
                {tag: "offline", devices: [{type: "wifi", state: "disconnected"}], networks: [], name: "", primary: "Continue offline", connectivity: "none", status: "You can finish setup now and connect later in Settings."}
            ]
        }

        // Keeping the connection advances without a reconnect, and Back restores Change focus.
        function test_setup_network_defaults(data) {
            networkSettings.devices = data.devices
            networkSettings.wifiNetworks = data.networks
            networkSettings.connectivity = data.connectivity
            networkSettings.connectRequests = 0
            const page = createTemporaryObject(setupNetworkComponent, parent)
            verify(page !== null)
            const primary = findChild(page, "setupNetworkContinue")
            const change = findChild(page, "setupNetworkChange")
            const picker = findChild(page, "setupNetworkPicker")
            page.focusChoice(false)
            compare(page.connectionName, data.name)
            compare(primary.text, data.primary)
            compare(findChild(page, "setupConnectionStatus").text, data.status)
            if (studioFixture.artifacts)
                grabImage(page).save(studioFixture.artifacts + "/studio-test-setup-network-" + data.tag + ".png")
            verify(primary.activeFocus)
            verify(!picker.visible)
            page.handleCommand(inputManager.confirm)
            compare(page.continues, 1)
            compare(networkSettings.connectRequests, 0)
            keyClick(Qt.Key_Right)
            verify(change.activeFocus)
            page.handleCommand(inputManager.confirm)
            verify(picker.visible)
            compare(picker.listedDevices.length, 0)
            compare(picker.listedConnections.length, 0)
            compare(picker.castActions.length, 0)
            keyClick(Qt.Key_Escape)
            verify(!picker.visible)
            verify(change.activeFocus)
            networkSettings.devices = []
            networkSettings.wifiNetworks = []
            networkSettings.connectivity = "none"
        }

        // Acknowledging a successful Wi-Fi connection advances once; Back still returns to the list.
        function test_setup_wifi_success_advances_without_second_confirmation() {
            networkSettings.wifiNetworks = [{ssid: "Fixture Wi-Fi", active: true, security: "WPA2"}]
            const page = createTemporaryObject(setupNetworkComponent, parent)
            verify(page !== null)
            const picker = findChild(page, "setupNetworkPicker")
            page.openChooser()
            page.handleCommand(inputManager.confirm)
            compare(picker.joinState, "connected")
            page.handleCommand(inputManager.back)
            verify(page.choosing)
            compare(page.continues, 0)
            page.handleCommand(inputManager.confirm)
            compare(picker.joinState, "connected")
            page.handleCommand(inputManager.confirm)
            verify(!page.choosing)
            compare(page.continues, 1)
            networkSettings.wifiNetworks = []
        }

        // The horizontal action strip is one row regardless of the selected button.
        function test_network_down_leaves_action_strip() {
            networkSettings.devices = [{name: "eth0", type: "ethernet", state: "connected", connection: "Wired"}]
            const network = createTemporaryObject(networkComponent, parent)
            verify(network !== null)
            network.forceActiveFocus()
            for (let button = 0; button < network.actions.length; ++button) {
                network.selectedIndex = button
                keyClick(Qt.Key_Down)
                compare(network.selectedIndex, network.actions.length)
                keyClick(Qt.Key_Up)
                compare(network.selectedIndex, network.actions.length - 1)
            }
            networkSettings.devices = []
        }

        // Submitting credentials must release the keyboard and deliver the next D-pad command.
        function test_network_password_submission_restores_dpad_data() {
            return [{tag: "connected", connected: true, message: ""},
                    {tag: "wrong-password", connected: false, message: "Check the Wi-Fi password."},
                    {tag: "timeout", connected: false, message: "Wi-Fi took too long."},
                    {tag: "cancel", connected: false, message: "", cancel: true}]
        }

        // Verify the request, dialog and recovered real key delivery for each network outcome.
        function test_network_password_submission_restores_dpad(data) {
            networkSettings.wifiNetworks = [{ssid: "Test Wi-Fi", security: "WPA2"}]
            networkSettings.connectRequests = 0
            const network = createTemporaryObject(networkComponent, parent)
            verify(network !== null)
            network.selectedIndex = network.firstNetworkIndex
            network.handleCommand(inputManager.confirm)
            settle()
            const keyboard = findChild(network, "networkTvKeyboard")
            verify(network.keyboardOpen)
            if (data.tag === "connected" && studioFixture.artifacts)
                grabImage(network).save(studioFixture.artifacts + "/studio-test-wifi-keyboard.png")
            keyboard.value = "fixture password"
            keyboard.physicalTyping = true
            // QuickTest creates the input fixture before the app event filter is available.
            verify(keyboard.handlePhysicalKey(Qt.Key_Return, "", Qt.NoModifier, false))
            compare(networkSettings.requestedSsid, "Test Wi-Fi")
            compare(networkSettings.connectRequests, 1)
            verify(!network.keyboardOpen)
            verify(!network.passwordPrompt)
            verify(network.activeFocus)
            compare(keyboard.value, "")
            compare(network.joinState, "pending")
            if (data.cancel) {
                keyClick(Qt.Key_Escape)
            } else {
                networkSettings.wifiConnectionFinished(data.connected, data.message)
                compare(network.joinState, data.connected ? "connected" : "failed")
                if (!data.connected) {
                    network.handleCommand(inputManager.confirm)
                    verify(network.keyboardOpen)
                    compare(keyboard.value, "")
                }
                keyClick(Qt.Key_Escape)
            }
            verify(!network.joinDialogOpen)
            verify(network.activeFocus)
            keyClick(Qt.Key_Up)
            compare(network.selectedIndex, network.actions.length - 1)
            networkSettings.wifiNetworks = []
        }

        // Canceling a hidden network entry must release the TV keyboard and clear the draft.
        function test_network_keyboard_owns_remote_focus_and_cancels_without_reopening() {
            const network=createTemporaryObject(networkComponent,parent,{appearance:studioFixture.surfacePalette({}),selectedIndex:2})
            verify(network!==null)
            network.handleCommand(inputManager.confirm);settle()
            const keyboard=findChild(network,"networkTvKeyboard"),ssid=findChild(network,"networkSsidField")
            verify(keyboard!==null && ssid!==null)
            verify(network.keyboardOpen);verify(network.activeFocus);verify(!ssid.activeFocus)
            const original=keyboard.selectedIndex
            keyClick(Qt.Key_Right);compare(keyboard.selectedIndex,original+1)
            keyClick(Qt.Key_Escape);settle()
            verify(!network.keyboardOpen);verify(!network.hiddenNetworkPrompt);verify(!network.passwordPrompt)
            verify(network.activeFocus);compare(network.selectedIndex,2);compare(ssid.text,"")
            keyClick(Qt.Key_Left);compare(network.selectedIndex,1)
        }
        function test_nested_surface_roles_data() {
            return [
                {tag:"dark",raw:{surfaceColor:"#202126",selectedColor:"#353039",backgroundEnd:"#101014"}},
                {tag:"pastel",raw:{surfaceColor:"#f5edf3",selectedColor:"#e9d8e3",backgroundEnd:"#e9d8e3",textColor:"#241d2b",focusColor:"#6d3b69"}},
                {tag:"split-custom",raw:{surfaceColor:"#000000",selectedColor:"#ffffff",elevatedColor:"#ffffff",backgroundEnd:"#ffffff",inputColor:"#ffffff",textColor:"#ffffff",mutedColor:"#ffffff",focusColor:"#ffffff",highContrast:true,motionEnabled:false}}
            ]
        }
        function test_nested_surface_roles(data) {
            const tokens=studioFixture.surfacePalette(data.raw)
            const network=createTemporaryObject(networkComponent,parent,{appearance:tokens,passwordPrompt:true,selectedSsid:"Private fixture"})
            verify(network!==null)
            const password=findChild(network,"networkPasswordField")
            verify(password!==null);password.text="secret fixture"
            compare(password.color,tokens.inputTextColor);compare(password.placeholderTextColor,tokens.inputMutedColor)
            network.passwordPrompt=false;network.connectionPrompt=true;network.selectedConnectionAction=1
            settle()
            const action=findChild(network,"networkConnectionAction-1")
            verify(action!==null);compare(action.color,tokens.selectedColor);compare(action.border.color,tokens.selectedFocusColor)
            compare(action.children[0].color,tokens.selectedTextColor)
            network.appearance=studioFixture.surfacePalette(test_nested_surface_roles_data()[0].raw);settle()
            compare(password.text,"secret fixture");compare(network.selectedConnectionAction,1);verify(network.connectionPrompt)
            network.appearance=tokens;settle()
            if(studioFixture.artifacts)grabImage(network).save(studioFixture.artifacts+"/studio-test-shell-network-"+data.tag+".png")
            network.visible=false
            const preferences=createTemporaryObject(preferencesComponent,parent,{appearance:tokens})
            verify(preferences!==null);settle()
            const preference=findChild(preferences,"storePreferenceRow-0")
            verify(preference!==null);compare(preference.color,tokens.selectedColor);compare(preference.border.color,tokens.selectedFocusColor)
            preferences.visible=false
            const carousel=createTemporaryObject(galleryComponent,parent,{appearance:studioFixture.surfacePalette(test_nested_surface_roles_data()[0].raw),galleryAppearance:tokens,engaged:true,selectedId:"__more__"})
            verify(carousel!==null);carousel.handleCommand(inputManager.confirm);settle()
            const gallery=findChild(carousel,"appCarouselGallery")
            verify(gallery!==null);verify(gallery.opened);compare(gallery.background.color,tokens.surfaceColor)
            const galleryLabel=findChild(gallery.contentItem,"orbLabel"),galleryPill=findChild(gallery.contentItem,"orbLabelSurface")
            verify(galleryLabel!==null && galleryPill!==null);compare(galleryLabel.color,tokens.textColor);compare(galleryPill.color,tokens.surfaceColor);compare(gallery.background.border.color,tokens.focusColor)
            const selectedGalleryId=carousel.galleryId
            carousel.galleryAppearance=studioFixture.surfacePalette(test_nested_surface_roles_data()[0].raw);settle()
            compare(carousel.galleryId,selectedGalleryId);verify(gallery.opened)
            carousel.handleCommand(inputManager.back);verify(!gallery.opened);compare(carousel.selectedId,"__more__")
            carousel.visible=false
            const search=createTemporaryObject(searchComponent,parent,{appearance:tokens,apps:[{id:"theme-result",name:"Theme result",section:"Local",presentationMode:"native-tv",networkRequirement:"none",symbol:"F"}]})
            verify(search!==null);search.query="theme";search.open=true;settle()
            search.focusArea="results";search.selectedIndex=0;settle()
            const resultTitle=findChild(search,"searchResultTitle-0"),queryControl=findChild(search,"searchQueryControl")
            verify(resultTitle!==null && queryControl!==null)
            compare(resultTitle.color,tokens.selectedTextColor);compare(resultTitle.parent.parent.border.color,tokens.selectedFocusColor)
            compare(queryControl.border.color,tokens.inputFocusColor)
            search.open=false;search.visible=false
            const store=createTemporaryObject(storeComponent,parent,{appearance:tokens})
            verify(store!==null);store.choosePlatform(0);settle()
            compare(store.selectedId,"theme-app")
            const header=findChild(store,"store-header-2"),primary=findChild(store,"store-action-0")
            verify(header!==null && primary!==null)
            compare(header.color,tokens.selectedColor);compare(header.border.color,tokens.selectedFocusColor)
            compare(primary.color,tokens.selectedColor)
            store.area="actions";settle();compare(primary.border.color,tokens.selectedFocusColor)
            const id=store.selectedId,index=store.actionIndex
            store.appearance=studioFixture.surfacePalette(test_nested_surface_roles_data()[0].raw);settle()
            compare(store.selectedId,id);compare(store.actionIndex,index);compare(store.area,"actions")
            store.appearance=tokens;settle()
            if(studioFixture.artifacts)grabImage(store).save(studioFixture.artifacts+"/studio-test-shell-apps-"+data.tag+".png")
            store.visible=false
            const keyboard=createTemporaryObject(keyboardComponent,parent,{appearance:tokens,passwordMode:true,value:"secret fixture",selectedIndex:14})
            verify(keyboard!==null);compare(keyboard.value,"secret fixture");verify(keyboard.passwordMode)
            if(studioFixture.artifacts)grabImage(keyboard).save(studioFixture.artifacts+"/studio-test-shell-keyboard-"+data.tag+".png")
        }
        // Exercise visible result focus before checking that a theme update preserves it.
        function test_search_theme_change_preserves_query_focus_keyboard_and_requests(){
            const search=createTemporaryObject(searchComponent,parent,{appearance:palette(false)})
            verify(search!==null);search.query="films";search.open=true
            tryCompare(client,"requests",3)
            compare(search.results.length,0)
            search.handleCommand(inputManager.navigateDown)
            compare(search.focusArea,"query")
            search.apps=[{id:"films-fixture",name:"Local films",section:"Local",presentationMode:"native-tv",networkRequirement:"none"}]
            tryVerify(() => search.results.length === 1)
            search.handleCommand(inputManager.navigateDown)
            compare(search.focusArea,"results")
            search.keyboardOpen=true
            const requests=client.requests,invalidations=client.invalidations,query=search.query,index=search.selectedIndex
            search.appearance=palette(true);settle()
            compare(search.query,query);compare(search.selectedIndex,index);compare(search.focusArea,"results");verify(search.keyboardOpen)
            compare(client.requests,requests);compare(client.invalidations,invalidations)
            search.open=false
        }
        function test_search_long_fallback_symbols_stay_inside_the_icon_data(){return [{tag:"dark",light:false},{tag:"pastel",light:true}]}
        function test_search_long_fallback_symbols_stay_inside_the_icon(data){
            const symbol="GameCube <b>PlayStation</b>"
            const search=createTemporaryObject(searchComponent,parent,{appearance:palette(data.light),apps:[{id:"overflow",name:"Overflow app",section:"Local",presentationMode:"native-tv",networkRequirement:"none",symbol:symbol}]})
            verify(search!==null);search.query="overflow";search.open=true;settle()
            compare(search.results.length,1)
            const icon=findChild(search,"searchResultIcon-0"),glyph=findChild(search,"searchResultSymbol-0"),title=findChild(search,"searchResultTitle-0")
            verify(icon!==null && glyph!==null && title!==null);verify(icon.clip)
            compare(glyph.text,symbol);compare(glyph.textFormat,Text.PlainText)
            tryVerify(()=>glyph.width>0 && glyph.paintedWidth>0 && glyph.paintedWidth<=glyph.width+1,5000,"Fallback text must paint inside its icon bounds")
            verify(glyph.mapToItem(search,0,0).x+glyph.width<title.mapToItem(search,0,0).x)
            compare(title.text,"Overflow app");compare(search.query,"overflow");compare(search.selectedIndex,0)
            if(studioFixture.artifacts)grabImage(search).save(studioFixture.artifacts+"/studio-test-search-long-symbol-"+data.tag+".png")
            search.open=false
        }
        function test_keyboard_theme_change_preserves_password_and_cursor(){
            const keyboard=createTemporaryObject(keyboardComponent,parent,{appearance:palette(false),passwordMode:true,value:"private",selectedIndex:14,shift:true})
            verify(keyboard!==null);keyboard.appearance=palette(true);settle()
            compare(keyboard.value,"private");compare(keyboard.selectedIndex,14);verify(keyboard.passwordMode);verify(keyboard.shift)
            keyboard.handleCommand(inputManager.back);compare(keyboard.value,"private")
        }
        function test_keyboard_remote_selection_stays_visible_in_short_panel(){
            const keyboard=createTemporaryObject(keyboardComponent,parent,{width:480,height:300})
            verify(keyboard!==null)
            for(let i=0;i<keyboard.keys.length;i++)keyboard.handleCommand(inputManager.navigateRight)
            settle()
            const viewport=findChild(keyboard,"keyboardViewport")
            verify(viewport!==null);verify(viewport.contentY>0)
            const selected=findChild(keyboard,"keyboardKey-"+keyboard.selectedIndex)
            verify(selected!==null)
            const position=selected.mapToItem(viewport,0,0)
            verify(position.y>=-1 && position.y+selected.height<=viewport.height+1)
            const done=keyboard.keys.indexOf("Done")
            while(keyboard.selectedIndex>done)keyboard.handleCommand(inputManager.navigateLeft)
            settle()
            if(studioFixture.artifacts)grabImage(keyboard).save(studioFixture.artifacts+"/studio-test-keyboard-short-panel-done.png")
            keyboard.selectedIndex=0;settle();compare(viewport.contentY,0)
        }
        function test_display_contrast_changes_saved_profile_appearance(){
            verify(studioFixture.reset(false,false))
            const display=createTemporaryObject(displayComponent,parent)
            verify(display!==null)
            display.selectedIndex=3
            const original=!!homeLayout.homeAppearance.highContrast
            const disk=studioFixture.disk()
            display.handleCommand(inputManager.confirm)
            compare(!!homeLayout.homeAppearance.highContrast,!original)
            compare(display.errorString,"")
            verify(studioFixture.disk()!==disk)
            display.handleCommand(inputManager.confirm)
            compare(!!homeLayout.homeAppearance.highContrast,original)
        }
        function test_ambient_pages_use_shared_models_and_cancel_selection(){
            verify(studioFixture.reset(false,false))
            const first=homeLayout.createPage("First screen","blank"),second=homeLayout.createPage("Second screen","blank")
            verify(first.length>0 && second.length>0)
            ambientSettings.pageIds=[first,second];ambientSettings.mode="pages"
            const screen=createTemporaryObject(ambientScreenComponent,parent)
            verify(screen!==null);settle()
            compare(screen.currentPage,homeLayout.pageModel(first))
            screen.slideIndex=1;compare(screen.currentPage,homeLayout.pageModel(second))
            const settings=createTemporaryObject(ambientComponent,parent)
            verify(settings!==null);settings.selectedIndex=13;settings.handleCommand(inputManager.confirm)
            verify(settings.pagePickerOpen)
            settings.handleCommand(inputManager.confirm)
            compare(settings.draftPageIds.length,1);compare(ambientSettings.pageIds.length,2)
            settings.handleCommand(inputManager.back);verify(!settings.pagePickerOpen)
            compare(ambientSettings.pageIds.length,2)
            ambientSettings.pageIds=["removed-page"];settle();compare(screen.currentPage,null)
            ambientSettings.pageIds=[];ambientSettings.mode="slideshow"
        }
        // Confirm per-skin page selection, full-bleed geometry and opt-in for interactive components.
        function test_screensaver_links_to_full_bleed_studio_page() {
            verify(studioFixture.reset(false,false))
            const safe=homeLayout.createPage("Photo wall","blank")
            const unsafe=homeLayout.createPage("Movie wall","blank")
            verify(safe.length>0 && unsafe.length>0)
            const session=homeLayout.beginStudio()
            verify(!!session)
            const grid={columns:4,rows:3,mode:"screen",margin:0,gap:0,overlap:true,snap:true}
            verify(session.execute("pagePatch",{scope:"composition",value:{margin:0,gap:0,grid:grid}},safe),session.errorString)
            verify(session.execute("addResolved",{type:"slideshow",placement:{x:0,y:0,width:4,height:3}},safe),session.errorString)
            verify(session.execute("addResolved",{type:"clock",placement:{x:3,y:0,width:1,height:1}},safe),session.errorString)
            verify(session.execute("addResolved",{type:"looping-video",placement:{x:0,y:0,width:1,height:1}},safe),session.errorString)
            verify(session.execute("addResolved",{type:"tv-guide",placement:{x:0,y:0,width:4,height:2}},unsafe),session.errorString)
            verify(session.apply(),session.errorString)
            session.invalidate()
            const picker=createTemporaryObject(screensaverPagePickerComponent,parent)
            verify(!!picker)
            const choices=findChild(picker,"screensaverPageChoices")
            tryVerify(()=>!!choices.currentItem)
            verify(choices.currentItem.height>0)
            verify(choices.currentItem.border.color.a>0)
            if(studioFixture.artifacts)grabImage(picker).save(studioFixture.artifacts+"/studio-test-screensaver-page-choices.png")
            picker.choose(picker.pages.findIndex(page=>page.id===safe))
            compare(picker.pendingPageId,"")
            compare(ambientSettings.mode,"pages")
            compare(ambientSettings.pageIds,[safe])
            const screen=createTemporaryObject(ambientScreenComponent,parent,{active:true,staticPreview:true})
            verify(!!screen)
            const model=homeLayout.pageModel(safe)
            const slide=model.items.find(item=>item.family==="slideshow")
            tryVerify(()=>!!findChild(screen,"placed-"+slide.id))
            const rendered=findChild(screen,"placed-"+slide.id)
            compare(rendered.mapToItem(screen,0,0),Qt.point(0,0))
            compare(rendered.width,screen.width)
            compare(rendered.height,screen.height)
            picker.choose(picker.pages.findIndex(page=>page.id===unsafe))
            compare(picker.pendingPageId,unsafe)
            tryCompare(choices,"count",2)
            if(studioFixture.artifacts)grabImage(picker).save(studioFixture.artifacts+"/studio-test-screensaver-confirmation.png")
            picker.handleCommand(inputManager.back)
            compare(ambientSettings.pageIds,[safe])
            picker.choose(picker.pages.findIndex(page=>page.id===unsafe))
            picker.handleCommand(inputManager.navigateDown)
            picker.handleCommand(inputManager.confirm)
            compare(ambientSettings.pageIds,[unsafe])
            ambientSettings.pageIds=[];ambientSettings.mode="slideshow"
        }
        function test_shell_inspector_source_override_reset_and_cancel_are_private(){
            verify(studioFixture.reset(false,false));const disk=studioFixture.disk()
            editor=createTemporaryObject(editorComponent,parent);verify(editor!==null);editor.show("","cell-0");settle()
            editor.openInspector(true);findChild(editor,"studioInspector").showDetails();const inspector=findChild(editor,"studioInspector");verify(inspector!==null)
                if(inspector.view==="simple")inspector.showDetails()
            inspector.tab=inspector.tabs.indexOf("Shell");inspector.view="fields";inspector.shellSurface="settings"
            const fields=homeLayout.studioOptions.inspector.pageFields.filter(f=>f.scope==="surfaceTheme")
            const mode=fields.find(f=>f.key==="mode"),text=fields.find(f=>f.key==="textColor")
            const initial=JSON.stringify(editor.session.document),live=JSON.stringify(homeLayout.surfaceAppearance("settings",""))
            inspector.activateField(mode);compare(inspector.view,"choices")
            inspector.handleCommand(inputManager.navigateDown);inspector.handleCommand(inputManager.confirm)
            settle();compare(inspector.view,"fields");compare(inspector.shellPolicy.mode,"custom")
            compare(studioFixture.disk(),disk);compare(JSON.stringify(homeLayout.surfaceAppearance("settings","")),live)
            verify(editor.session.undo());compare(JSON.stringify(editor.session.document),initial)
            inspector.activateField(text);verify(inspector.colorPicker!==null)
            inspector.colorPicker.choose("#ffffff");settle();editor.handleCommand(inputManager.back)
            compare(JSON.stringify(editor.session.document),initial);compare(studioFixture.disk(),disk)
            verify(inspector.set(mode,"home",false));verify(inspector.set(mode,null,true));settle()
            verify(!((editor.session.document.theme || {}).surfaceThemes || {}).settings)
            compare(studioFixture.disk(),disk)
        }
    }
}
