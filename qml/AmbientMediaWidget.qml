import QtQuick
import QtMultimedia

Item {
    id: root
    required property string family
    required property var style
    property var artworkResolver: null
    property var appearance: ({})
    property bool editing: false
    property bool playbackAllowed: false
    property bool animated: visible && playbackAllowed
    property int slideIndex: 0
    property real travel: 0
    property var assets: []
    readonly property bool video: family==="looping-video"
    readonly property bool bounce: video && style.ambientMotion==="bounce"
    readonly property real footprint: bounce ? (style.ambientFootprint || 26)/100 : 1
    readonly property var selected: video ? assets.find(asset=>asset.id===style.ambientVideo) : assets[slideIndex]
    readonly property url source: selected ? selected.source : ""
    clip: true
    SurfacePalette { id: mediaTheme; appearance: root.appearance }

    // Refresh the profile-owned catalog on open and when the author changes this component's source.
    function refreshMedia() {
        if (!visible || !artworkResolver || !artworkResolver.ambientMediaChoices) { assets=[]; return }
        const kind=video?"video":style.ambientPhotoSource || "artwork"
        assets=artworkResolver.ambientMediaChoices(kind,kind==="photos"?style.ambientAlbum || "":"")
        slideIndex=0
    }
    onVisibleChanged: refreshMedia()
    onStyleChanged: refreshMedia()
    onArtworkResolverChanged: refreshMedia()
    Component.onCompleted: refreshMedia()

    // Reflect the track at both ends, so changing placement never sends video outside its bounds.
    function reflected(position) { return 1-Math.abs(1-position%2) }

    Timer {
        running: root.animated && !root.video && root.assets.length>1
        repeat:true; interval:(root.style.ambientInterval || 15)*1000
        onTriggered: {
            const advance=root.style.ambientShuffle?1+Math.floor(Math.random()*(root.assets.length-1)):1
            root.slideIndex=(root.slideIndex+advance)%root.assets.length
        }
    }
    Timer {
        running:root.animated && root.bounce
        repeat:true;interval:32
        onTriggered:root.travel=(root.travel+0.004)%14
    }
    ArtworkImage {
        anchors.fill:parent
        visible:!root.video && !!root.source.toString()
        source:visible?root.source:""
        fit:root.style.artFit || "cover"
        opacity:root.style.surfaceOpacity===undefined?1:root.style.surfaceOpacity
        radius:root.style.radius || 0
        crop:root.style.imageCrop || null
        focalX:root.style.artFocalX===undefined?.5:root.style.artFocalX
        focalY:root.style.artFocalY===undefined?.5:root.style.artFocalY
        zoom:root.style.artZoom || 1
    }
    Loader {
        active:root.video && root.animated && !!root.source.toString()
        width:root.width*root.footprint;height:root.height*root.footprint
        x:(root.width-width)*root.reflected(root.travel)
        y:(root.height-height)*root.reflected(root.travel*5/7)
        sourceComponent:VideoOutput {
            id:output
            opacity:root.style.surfaceOpacity===undefined?1:root.style.surfaceOpacity
            fillMode:root.style.artFit==="contain"?VideoOutput.PreserveAspectFit
                :root.style.artFit==="stretch"?VideoOutput.Stretch:VideoOutput.PreserveAspectCrop
            MediaPlayer {
                source:root.source;videoOutput:output;loops:MediaPlayer.Infinite
                audioOutput:AudioOutput {muted:true}
                Component.onCompleted:play()
                onSourceChanged:if(source.toString())play()
            }
        }
    }
    Text {
        anchors.centerIn:parent;width:parent.width;wrapMode:Text.WordWrap
        horizontalAlignment:Text.AlignHCenter;textFormat:Text.PlainText
        visible:root.editing && (!root.source.toString() || root.video)
        text:root.video ? (root.selected ? root.selected.name : qsTr("Choose a local video")) : qsTr("Choose a photo source")
        color:mediaTheme.backgroundText;font.family:mediaTheme.fontFamily;font.pixelSize:18*mediaTheme.textScale
    }
}
