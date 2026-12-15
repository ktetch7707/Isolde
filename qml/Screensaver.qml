import QtQuick

// Read-only rendering of a profile page through the same renderer as Home.
// The ambient overlay owns input; authored actions cannot execute here.
Item {
    id: root
    property var pageModel: null
    property bool reducedMotion: false
    property bool ambientPlayback: false
    property var libraryProvider: null
    property bool samplePreview: false
    property bool hideSamples:false
    property bool sampleDialog:false
    onPageModelChanged:sampleDialog=false
    onVisibleChanged:if(!visible)sampleDialog=false
    // Simulate details with the actual focused sample while keeping production actions unreachable.
    function handleTrial(command){
        if(!samplePreview)return false
        if(sampleDialog){
            if(command===inputManager.confirm || command===inputManager.back)sampleDialog=false
            return true
        }
        if(command!==inputManager.confirm)return false
        sampleDialog=true
        return true
    }
    // Only forward directions in Studio. A preview cannot launch an app or change a profile.
    function navigatePreview(command) {
        if(samplePreview && preview.item && [inputManager.navigateLeft,inputManager.navigateRight,
                inputManager.navigateUp,inputManager.navigateDown].includes(command))
            preview.item.handleCommand(command)
    }
    property bool setupPreview: false
    property var setupSamples: []
    property var artworkResolver: typeof homeLayout !== "undefined" ? homeLayout : null
    Loader {
        id:preview
        anchors.fill: parent
        active: !!root.pageModel
        sourceComponent: Component { HomeScreen {
        anchors.fill: parent
        visible: !!root.pageModel
        enabled: false
        previewOnly:true
        ambientPlayback:root.ambientPlayback
        artworkResolver:root.artworkResolver
        appProvider:root.setupPreview ? null : typeof appRegistry !== "undefined" ? appRegistry : null
        menuPages:root.artworkResolver ? root.artworkResolver.studioPages : []
        libraryProvider:root.libraryProvider
        samplePreview:root.samplePreview
        setupPreview:root.setupPreview
        sampleItems:root.hideSamples ? [] : root.setupPreview ? root.setupSamples : root.samplePreview && root.artworkResolver
            ? root.artworkResolver.studioOptions.designSamples || [] : []
        headerDefaults:root.artworkResolver ? root.artworkResolver.studioOptions.headerDefaults || {} : ({})
        items: root.pageModel ? root.pageModel.items : []
        sections: root.pageModel ? root.pageModel.sections : []
        brandVisible: root.pageModel ? root.pageModel.brandVisible : false
        backgroundStart: root.pageModel ? root.pageModel.backgroundStart : "#000000"
        backgroundEnd: root.pageModel ? root.pageModel.backgroundEnd : "#000000"
        tileRoundness: root.pageModel ? root.pageModel.tileRoundness : 0
        appearance: root.pageModel ? root.pageModel.appearance : ({})
        wallpaperSource: root.pageModel ? root.pageModel.wallpaperSource : ""
        composition: root.pageModel ? root.pageModel.composition : ({})
        grid: root.pageModel ? root.pageModel.grid : ({})
        placements: root.pageModel ? root.pageModel.placements : []
        freezeData: !!root.artworkResolver && !root.ambientPlayback
        artworkMotionAllowed: !root.reducedMotion
        internetAvailable: false
        localNetworkAvailable: false
        hasContextualSources: false
    }
        }
    }
    Rectangle {
        visible:root.sampleDialog
        anchors.centerIn:parent;width:parent.width*.64;height:parent.height*.4
        readonly property var home:preview.item
        readonly property var entry:home?.items[home.focusedIndex]
        readonly property var sample:home?.pageWidget(entry?.id || "")?.selectedContextItem
        SurfacePalette {id:trialPalette;appearance:root.pageModel?.appearance || ({})}
        radius:trialPalette.radius;color:trialPalette.surface;border.color:trialPalette.focus;border.width:3
        Column {
            anchors.centerIn:parent;width:parent.width*.9;spacing:12
            Text {width:parent.width;textFormat:Text.PlainText;elide:Text.ElideRight;horizontalAlignment:Text.AlignHCenter
                color:trialPalette.text;font.bold:true;font.pixelSize:22;text:parent.parent.sample?.title || parent.parent.entry?.name || qsTr("Preview")}
            Text {width:parent.width;wrapMode:Text.Wrap;horizontalAlignment:Text.AlignHCenter;color:trialPalette.muted
                text:qsTr("Preview only · OK or Back to close");font.pixelSize:18}
        }
        MouseArea {anchors.fill:parent;onClicked:root.sampleDialog=false}
    }
}
