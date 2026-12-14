import QtQuick
import QtTest
import "../../qml" as App

Item {
    width: 1280
    height: 720

    App.Screensaver {
        id: renderer
        anchors.fill: parent
        artworkResolver: gallery.preview
        pageModel: gallery.preview && gallery.preview.homePageId
            ? gallery.preview.pageModel(gallery.preview.homePageId) || gallery.preview : gallery.preview
        reducedMotion: true
        samplePreview: true
        setupPreview: true
        setupSamples: gallery.sampleMedia
    }

    TestCase {
        id: gallery
        name: "SkinPairGallery"
        when: windowShown
        property var preview: null
        property var sampleMedia: []

        // Render every catalog pairing with the same Home preview used by setup.
        function test_capture_every_pair() {
            verify(studioFixture.artifacts.length > 0)
            verify(studioFixture.loadSkinGalleryProfile())
            sampleMedia = homeLayout.setupPreviewMedia()
            compare(sampleMedia.length, 4)
            const layouts = homeLayout.skinLayoutChoices()
            const themes = homeLayout.skinThemeChoices()
            verify(layouts.length > 0 && themes.length > 0)
            for (let row = 0; row < layouts.length; ++row) {
                for (let column = 0; column < themes.length; ++column) {
                    const layout = layouts[row]
                    const theme = themes[column]
                    preview = null
                    preview = homeLayout.previewSetupSkinPair(layout.id, theme.id)
                    verify(preview !== null, layout.name + " × " + theme.name + ": " + homeLayout.errorString)
                    // Give the new page and its asynchronous artwork time to reach the render thread.
                    wait(350)
                    const file = "studio-test-pair-" + row + "-" + column + ".png"
                    const frame = grabImage(renderer)
                    compare(frame.width, 1280)
                    compare(frame.height, 720)
                    frame.save(studioFixture.artifacts + "/" + file)
                    console.info("SKIN_PAIR_CAPTURE " + JSON.stringify({
                        row: row, column: column, layout: layout.name, theme: theme.name, file: file
                    }))
                }
            }
            preview = null
            homeLayout.closeSkinPreview()
        }
    }
}
