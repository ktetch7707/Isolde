cmake_minimum_required(VERSION 3.21)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" ISOLDE_PROJECT_VERSION)
string(STRIP "${ISOLDE_PROJECT_VERSION}" ISOLDE_PROJECT_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
project(Isolde VERSION "${ISOLDE_PROJECT_VERSION}" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network DBus Qml Quick Test WebEngineQuick WebChannel Multimedia SerialPort Sql)
qt_standard_project_setup(REQUIRES 6.4)
qt_policy(SET QTP0001 NEW)
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.8)
    qt_policy(SET QTP0004 NEW)
endif()

add_library(isolde_core STATIC
    src/media/GuideStore.cpp
    src/media/GuideStore.h
    src/media/GuideController.cpp
    src/media/GuideController.h
    src/media/GuideRules.cpp
    src/media/GuideRules.h
    src/games/GameLibrary.cpp
    src/games/GameLibrary_importer.cpp
    src/games/GameLibrary_collections.cpp
    src/games/CompatibilityRuntime.cpp
    src/games/CompatibilityRuntime.h
    src/games/SteamLibraryGrants.cpp
    src/games/OpticalDiscIdentity.cpp
    src/games/OpticalDiscMount.cpp
    src/games/OpticalDiscSession.cpp
    src/games/OpticalDiscGrants.cpp
    src/games/ManagedGamePaths.cpp
    src/games/OpticalDiscGrants.h
    src/games/GameLibrary.h
    src/games/GameEmulators.cpp
    src/games/GameEmulators.h
    src/media/KodiArtwork.cpp
    src/media/KodiArtwork.h
    src/home/ComponentSchema.cpp
    src/home/SurfaceAppearance.cpp
    src/home/ComponentSchema.h
    src/home/ManagedGif.cpp
    src/home/ManagedGif.h
    src/home/ActionDispatcher.cpp
    src/home/ActionDispatcher.h
    src/media/MediaGrants.cpp
    src/media/MediaGrants.h
    src/settings/ComponentHealth.cpp
    src/settings/ComponentHealth.h
    src/media/KodiMedia.cpp
    src/media/KodiMedia_collections.cpp
    src/media/KodiMedia_sources.cpp
    src/media/KodiMedia_execute.cpp
    src/media/KodiMedia.h
    src/media/OnlineDiscovery.cpp
    src/media/OnlineSubtitleRepository.cpp
    src/media/OnlineDiscovery.h
    src/media/OnlineSubtitleRepository.h
    src/media/SubtitleService.cpp
    src/media/SubtitleService.h
    src/media/CaptureController.cpp
    src/media/CaptureController.h
    src/media/AudioCaptureAdapter.h
    src/media/QtAudioCaptureAdapter.h
    src/media/QtAudioCaptureAdapter.cpp
    src/media/VideoCaptureAdapter.h
    src/media/QtVideoCaptureAdapter.h
    src/media/QtVideoCaptureAdapter.cpp
    src/media/SerialCommandWriter.cpp
    src/media/SerialCommandWriter.h
    src/media/KodiShelves.cpp
    src/media/KodiShelves.h
    src/media/KodiService.cpp
    src/media/KodiService.h
    src/media/KodiImporter.cpp
    src/media/KodiImporter.h
    src/settings/SetupState.cpp
    src/settings/SetupState.h
    src/settings/ProfileManager.cpp
    src/settings/ProfileManager.h
    src/app/AppDefinition.h
    src/app/AppCatalog.cpp
    src/app/AppCatalogStore.cpp
    src/app/LocalCatalogProvider.cpp
    src/app/LocalCatalogProvider.h
    src/app/FdroidProvider.cpp
    src/app/FdroidProvider.h
    src/app/StoreProvider.h
    src/app/AppCatalog.h
    src/app/AppRegistry.cpp
    src/app/AppRegistry.h
    src/home/HomeLayout.cpp
    src/home/HomeLayout_studio.cpp
    src/home/StudioSession.cpp
    src/home/StudioSession_artwork.cpp
    src/home/StudioSession_components.cpp
    src/home/StudioSession_execute.cpp
    src/home/StudioSafety.cpp
    src/home/DesignSystem.cpp
    src/home/DesignSystem.h
    src/home/StudioReuse.cpp
    src/home/StudioDesigns.cpp
    src/home/HomeDesignData.h
    src/home/StudioSession.h
    src/home/HomeSkins.cpp
    src/home/HomePages.cpp
    src/home/PageModel.cpp
    src/home/PageModel.h
    src/home/PageData.cpp
    src/home/PageData.h
    src/home/HomeLayout.h
    src/input/InputManager.cpp
    src/input/InputManager.h
    src/settings/NetworkSettings.cpp
    src/settings/LocalCast.cpp
    src/settings/NetworkSettings.h
    src/settings/VpnSettings.cpp
    src/settings/VpnSettings.h
    src/settings/AppVpn.cpp
    src/settings/AppVpn.h
    src/settings/DisplaySettings.cpp
    src/settings/DisplaySettings.h
    src/settings/PowerSettings.cpp
    src/settings/PowerSettings.h
    src/settings/AudioSettings.cpp
    src/settings/AudioSettings.h
    src/settings/InterfaceSounds.cpp
    src/settings/InterfaceSounds.h
    src/settings/RemoteSettings.cpp
    src/settings/RemoteSettings.h
    src/settings/AmbientSettings.cpp
    src/settings/AmbientSettings.h
    src/settings/SearchSettings.cpp
    src/settings/SearchSettings.h
    src/settings/SoftwareUpdates.cpp
    src/settings/SoftwareUpdates.h
    src/sources/SourceManager.cpp
    src/sources/SourceManager.h
    src/theme/ArtPackCatalog.cpp
    src/theme/ArtPackCatalog.h
    src/sessions/AppSession.cpp
    src/sessions/AppSession.h
    src/sessions/MockSession.cpp
    src/sessions/MockSession.h
    src/sessions/DesktopSession.cpp
    src/sessions/DesktopSession.h
    src/sessions/AndroidSession.cpp
    src/sessions/AndroidSession.h
    src/sessions/DesktopMode.cpp
    src/sessions/DesktopMode.h
    src/sessions/NativeSandbox.cpp
    src/sessions/NativeSandbox.h
    src/sessions/SteamSessionOutput.h
    src/sessions/SessionManager.cpp
    src/sessions/SessionManager.h
)
target_include_directories(isolde_core PUBLIC src)
target_compile_definitions(isolde_core PRIVATE ISOLDE_GAME_RUNTIME_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/config/game-runtimes.json")
target_link_libraries(isolde_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::DBus Qt6::Multimedia Qt6::SerialPort Qt6::Sql)

if(MSVC)
    target_compile_options(isolde_core PRIVATE /W4 /WX /permissive-)
else()
    target_compile_options(isolde_core PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Wsign-conversion
        -Wshadow
        -Wnon-virtual-dtor
        -Wold-style-cast
        -Woverloaded-virtual
        -Wnull-dereference
        -Wdouble-promotion
        -Wformat=2
        -Werror)
endif()
qt_add_resources(isolde_core "remote_buttons" PREFIX "/" FILES config/remote-buttons.json)
qt_add_resources(isolde_core "kodi_capabilities" PREFIX "/" FILES config/kodi-capabilities.json)

qt_add_executable(isolde src/main.cpp)
qt_add_executable(isolde-recovery src/recovery/main.cpp)
target_link_libraries(isolde-recovery PRIVATE Qt6::Qml Qt6::Quick)
qt_add_resources(isolde-recovery "recovery_ui" PREFIX "/recovery" BASE src/recovery FILES src/recovery/Recovery.qml)
qt_add_executable(isolde-native-host src/sessions/NativeAppHost.cpp)
target_link_libraries(isolde-native-host PRIVATE Qt6::Core)
target_include_directories(isolde-native-host PRIVATE src)
qt_add_resources(isolde-native-host "native_remote" PREFIX "/isolde" BASE src/input FILES src/input/web-remote.js)
qt_add_resources(isolde "embedded_remote" PREFIX "/isolde" BASE src/input FILES src/input/web-remote.js)
qt_add_resources(isolde "tmdb_attribution" PREFIX "/isolde" BASE assets FILES assets/tmdb-logo.svg)
add_dependencies(isolde isolde-native-host)
target_link_libraries(isolde PRIVATE isolde_core Qt6::Qml Qt6::Quick Qt6::WebEngineQuick Qt6::WebChannel)
target_compile_definitions(isolde PRIVATE ISOLDE_VERSION="${PROJECT_VERSION}")

qt_add_qml_module(isolde
    URI Isolde
    VERSION 1.0
    NO_IMPORT_SCAN
    QML_FILES
        qml/Main.qml
        qml/DesktopReturnWindow.qml
        qml/ComponentSettingsView.qml
        qml/SoftwareUpdatesView.qml
        qml/SettingsUpdateBadge.qml
        qml/CaptureSettingsView.qml
        qml/CaptureSessionView.qml
        qml/KodiLibraryView.qml
        qml/GuideView.qml
        qml/GuideRuleEditor.qml
        qml/GuideWidget.qml
        qml/LibraryBrowseControls.qml
        qml/SmartPlaylistEditor.qml
        qml/KodiSettingsView.qml
        qml/PlaybackOptionsWindow.qml
        qml/ResumeRestartDialog.qml
        qml/KodiSourcesView.qml
        qml/KodiImportView.qml
        qml/MediaFoldersView.qml
        qml/SetupWizard.qml
        qml/SetupNetworkPage.qml
        qml/HomeScreen.qml
        qml/AppTile.qml
        qml/AppGallery.qml
        qml/MockSessionView.qml
        qml/OnScreenKeyboard.qml
        qml/SurfacePalette.qml
        qml/StatusIndicator.qml
        qml/AppStoreView.qml
        qml/StoreSettingsView.qml
        qml/AmbientScreen.qml
        qml/AmbientOverlay.qml
        qml/AmbientSettingsView.qml
        qml/ScreensaverPagePicker.qml
        qml/AmbientMediaWidget.qml
        qml/Screensaver.qml
        qml/AudioSettingsView.qml
        qml/InterfaceSoundSettingsView.qml
        qml/ClockWidget.qml
        qml/CommandCenter.qml
        qml/SubtitleQueue.qml
        qml/SubtitleTrackPicker.qml
        qml/TMDBAttributionView.qml
        qml/CustomizeHomeView.qml
        qml/ComposedHome.qml
        qml/FocusNavigation.js
        qml/ComponentStates.js
        qml/HomeCard.qml
        qml/LineIcon.qml
        qml/SkinLibrary.qml
        qml/SkinPicker.qml
        qml/PageNavigation.qml
        qml/PageSurface.qml
        qml/PageStudioView.qml
        qml/StudioTree.js
        qml/StudioLayoutEditor.qml
        qml/StudioGridEditor.qml
        qml/PageBackdrop.qml
        qml/PageMenuWidget.qml
        qml/PageSourcesWidget.qml
        qml/StudioInspector.qml
        qml/StudioSlotInspector.qml
        qml/StudioReusePanel.qml
        qml/StudioDesignPanel.qml
        qml/StudioActionPicker.qml
        qml/StudioAppPicker.qml
        qml/StudioArtworkPicker.qml
        qml/StudioImageFraming.qml
        qml/StudioColorPicker.qml
        qml/StudioMediaPicker.qml
    qml/StudioCatalog.qml
        qml/PlacedComponents.qml
        qml/StudioPanel.qml
        qml/PageLibraryWidget.qml
        qml/GamesLibraryWidget.qml
        qml/PageAppCarousel.qml
        qml/ArtworkImage.qml
        qml/FrostedPanel.qml
        qml/OrbCard.qml
        qml/DisplaySettingsView.qml
        qml/NetworkSettingsView.qml
        qml/VpnSettingsView.qml
        qml/RemoteSettingsView.qml
        qml/SettingsView.qml
        qml/ProfileSettingsView.qml
        qml/IsoldeWebProfile.qml
        qml/SourceSettingsView.qml
        qml/SystemSettingsView.qml
        qml/PowerSettingsView.qml
        qml/WebKioskView.qml
)

file(GLOB_RECURSE ISOLDE_APP_ICONS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/config/app-icons/*.svg")
list(APPEND ISOLDE_APP_ICONS "${CMAKE_CURRENT_SOURCE_DIR}/config/app-icons/roles.json")
qt_add_resources(isolde "isolde_app_icons" PREFIX "/" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${ISOLDE_APP_ICONS})
qt_add_resources(isolde "isolde_config"
    PREFIX "/"
    FILES
        config/apps.json
        config/app-gallery.json
        config/art-packs.json
        config/catalog.json
        config/default-apps.json
        config/default-home-layout.json
        config/studio-defaults.json
        config/quick-build-layouts.json
        config/interface-sounds.json
        config/skins/lounge.json
        config/skins/pastel.json
        config/skins/arctic.json
        config/skins/templates.json
        config/skins/compact-launcher.json
        config/skins/scrolling-dashboard.json
        config/skins/poster-sidebar.json
        config/skins/minimal-pastel.json
        config/skins/streaming-hub.json
        config/skins/live-tv-dashboard.json
        config/skins/music-dashboard.json
        config/skins/games-dashboard.json
        config/packages/ambient-weather/manifest.json
        config/packages/living-room-radio/manifest.json
        config/packages/photo-gallery/manifest.json
        config/packages/plex/manifest.json
        config/packages/home-assistant/manifest.json
        config/packages/kodi/manifest.json
        config/packages/retro-arcade/manifest.json
        config/packages/dolphin/manifest.json
        config/game-runtimes.json
        config/packages/pcsx2/manifest.json
        config/packages/ppsspp/manifest.json
        config/packages/retroarch-nes/manifest.json
        config/packages/retroarch-gb/manifest.json
        config/packages/retroarch-gba/manifest.json
        config/packages/retroarch-snes/manifest.json
        config/packages/retroarch-psx/manifest.json
        config/packages/retroarch-ds/manifest.json
        config/packages/retroarch-vb/manifest.json
        config/packages/rpcs3/manifest.json
        config/packages/shadps4/manifest.json
        config/packages/vita3k/manifest.json
        config/packages/xemu/manifest.json
        config/packages/xenia/manifest.json
        config/packages/cemu/manifest.json
        config/packages/supertux/manifest.json
        config/packages/spotify/manifest.json
        config/packages/steam/manifest.json
    config/packages/freetube/manifest.json
    config/packages/smarttube/manifest.json
    config/packages/cbc-gem/manifest.json
    config/packages/prime-video/manifest.json
    config/packages/disney-plus/manifest.json
    config/packages/paramount-plus/manifest.json
    config/packages/crunchyroll/manifest.json
    config/packages/netflix/manifest.json
    config/packages/peacock/manifest.json
)

qt_add_resources(isolde "isolde_store_web"
    PREFIX "/store"
    FILES store/index.html
)

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/config")
configure_file(config/native-session-bus.conf "${CMAKE_CURRENT_BINARY_DIR}/config/native-session-bus.conf" COPYONLY)
configure_file(config/apps.json "${CMAKE_CURRENT_BINARY_DIR}/config/apps.json" COPYONLY)
configure_file(config/app-gallery.json "${CMAKE_CURRENT_BINARY_DIR}/config/app-gallery.json" COPYONLY)
configure_file(config/art-packs.json "${CMAKE_CURRENT_BINARY_DIR}/config/art-packs.json" COPYONLY)
configure_file(config/default-apps.json "${CMAKE_CURRENT_BINARY_DIR}/config/default-apps.json" COPYONLY)
configure_file(config/catalog.json "${CMAKE_CURRENT_BINARY_DIR}/config/catalog.json" COPYONLY)
configure_file(config/default-home-layout.json "${CMAKE_CURRENT_BINARY_DIR}/config/default-home-layout.json" COPYONLY)
configure_file(config/studio-defaults.json "${CMAKE_CURRENT_BINARY_DIR}/config/studio-defaults.json" COPYONLY)
configure_file(config/quick-build-layouts.json "${CMAKE_CURRENT_BINARY_DIR}/config/quick-build-layouts.json" COPYONLY)
file(COPY config/skins DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/config")
set(ISOLDE_PACKAGE_MANIFESTS
    config/packages/dolphin/manifest.json
    config/packages/pcsx2/manifest.json
    config/packages/ppsspp/manifest.json
    config/packages/retroarch-nes/manifest.json
    config/packages/retroarch-gb/manifest.json
    config/packages/retroarch-gba/manifest.json
    config/packages/retroarch-snes/manifest.json
    config/packages/retroarch-psx/manifest.json
    config/packages/retroarch-ds/manifest.json
    config/packages/retroarch-vb/manifest.json
    config/packages/rpcs3/manifest.json
    config/packages/shadps4/manifest.json
    config/packages/vita3k/manifest.json
    config/packages/xemu/manifest.json
    config/packages/xenia/manifest.json
    config/packages/cemu/manifest.json
    config/packages/supertux/manifest.json
    config/packages/ambient-weather/manifest.json
    config/packages/living-room-radio/manifest.json
    config/packages/photo-gallery/manifest.json
    config/packages/plex/manifest.json
    config/packages/home-assistant/manifest.json
    config/packages/kodi/manifest.json
    config/packages/retro-arcade/manifest.json
    config/packages/spotify/manifest.json
    config/packages/steam/manifest.json
    config/packages/freetube/manifest.json
    config/packages/smarttube/manifest.json
    config/packages/cbc-gem/manifest.json
    config/packages/prime-video/manifest.json
    config/packages/disney-plus/manifest.json
    config/packages/paramount-plus/manifest.json
    config/packages/crunchyroll/manifest.json
    config/packages/netflix/manifest.json
    config/packages/peacock/manifest.json
)
foreach(package_manifest IN LISTS ISOLDE_PACKAGE_MANIFESTS)
    get_filename_component(package_dir "${package_manifest}" DIRECTORY)
    configure_file("${package_manifest}" "${CMAKE_CURRENT_BINARY_DIR}/${package_dir}/manifest.json" COPYONLY)
endforeach()

install(TARGETS isolde RUNTIME DESTINATION bin)
install(FILES tools/component-health.py DESTINATION share/isolde)
install(FILES tools/emulator-session.py DESTINATION share/isolde)
install(FILES tools/isolde-signing-key.pub tools/update-appliance.py tools/install-appliance.py DESTINATION share/isolde)
install(FILES tools/steam-games.py DESTINATION share/isolde)
install(FILES tools/portable-game-installer.py DESTINATION share/isolde)
install(FILES tools/optical-exec.py DESTINATION share/isolde)
install(FILES tools/wait-for-display.py DESTINATION share/isolde)
install(FILES tools/recovery-controller.py DESTINATION share/isolde)
configure_file(tools/steam-games.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/steam-games.py COPYONLY)
configure_file(tools/portable-game-installer.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/portable-game-installer.py COPYONLY)
configure_file(tools/optical-exec.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/optical-exec.py COPYONLY)
install(FILES tools/provision-games.py tools/build-ppsspp.py tools/build-emulator-payloads.py tools/expanded-emulators.py DESTINATION share/isolde)
set(ISOLDE_GAME_RUNTIME_BUNDLE "" CACHE PATH "Optional prepared Ubuntu 26.04 amd64 emulator bundle root")
set(ISOLDE_GAME_RUNTIME_BUNDLE_PUBLIC_KEY "" CACHE FILEPATH "Trusted Ed25519 public key for the prepared emulator bundle")
if(ISOLDE_GAME_RUNTIME_BUNDLE)
    if(NOT IS_DIRECTORY "${ISOLDE_GAME_RUNTIME_BUNDLE}" OR
       NOT EXISTS "${ISOLDE_GAME_RUNTIME_BUNDLE}/bundle.json")
        message(FATAL_ERROR "ISOLDE_GAME_RUNTIME_BUNDLE must name a prepared bundle root containing bundle.json")
    endif()
    if(NOT EXISTS "${ISOLDE_GAME_RUNTIME_BUNDLE_PUBLIC_KEY}" OR
       IS_DIRECTORY "${ISOLDE_GAME_RUNTIME_BUNDLE_PUBLIC_KEY}")
        message(FATAL_ERROR "A trusted ISOLDE_GAME_RUNTIME_BUNDLE_PUBLIC_KEY is required with a packaged runtime bundle")
    endif()
    file(READ "${ISOLDE_GAME_RUNTIME_BUNDLE}/bundle.json" game_bundle_manifest)
    string(JSON game_runtime_hash ERROR_VARIABLE game_runtime_hash_error
        GET "${game_bundle_manifest}" runtimeManifestSha256)
    if(game_runtime_hash_error OR NOT game_runtime_hash MATCHES "^[0-9a-f]{64}$")
        message(FATAL_ERROR "The prepared emulator bundle has no valid runtime manifest hash")
    endif()
    string(SUBSTRING "${game_runtime_hash}" 0 16 game_runtime_hash_short)
    install(DIRECTORY "${ISOLDE_GAME_RUNTIME_BUNDLE}/"
        DESTINATION "share/isolde/game-runtime-bundle/ubuntu-26.04-amd64-${game_runtime_hash_short}" OPTIONAL)
    install(FILES "${ISOLDE_GAME_RUNTIME_BUNDLE_PUBLIC_KEY}" DESTINATION share/isolde
        RENAME game-runtime-bundle.pub)
    configure_file("${ISOLDE_GAME_RUNTIME_BUNDLE_PUBLIC_KEY}"
        "${CMAKE_CURRENT_BINARY_DIR}/share/isolde/game-runtime-bundle.pub" COPYONLY)
elseif(ISOLDE_GAME_RUNTIME_BUNDLE_PUBLIC_KEY)
    message(FATAL_ERROR "ISOLDE_GAME_RUNTIME_BUNDLE_PUBLIC_KEY requires ISOLDE_GAME_RUNTIME_BUNDLE")
endif()
install(FILES tools/fetch-game-fixtures.py DESTINATION share/isolde)
install(FILES config/game-runtimes.json DESTINATION share/isolde)
install(FILES config/game-runtime-artifacts.json DESTINATION share/isolde)
configure_file(config/game-runtime-artifacts.json ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/game-runtime-artifacts.json COPYONLY)
configure_file(tools/build-emulator-payloads.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/build-emulator-payloads.py COPYONLY)
configure_file(tools/expanded-emulators.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/expanded-emulators.py COPYONLY)
configure_file(tools/emulator-session.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/emulator-session.py COPYONLY)
configure_file(tools/provision-games.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/provision-games.py COPYONLY)
configure_file(tools/build-ppsspp.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/build-ppsspp.py COPYONLY)
configure_file(tools/fetch-game-fixtures.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/fetch-game-fixtures.py COPYONLY)
configure_file(config/game-runtimes.json ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/game-runtimes.json COPYONLY)
install(FILES tools/provision-default-apps.py DESTINATION share/isolde)
install(FILES tools/provision-android.py DESTINATION share/isolde)
install(FILES tools/android-session.py DESTINATION share/isolde)
install(FILES tools/kodi-import.py DESTINATION share/isolde)
configure_file(tools/kodi-import.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/kodi-import.py COPYONLY)
install(FILES tools/android-store-transaction.py tools/android-setup.py DESTINATION share/isolde)
configure_file(tools/android-store-transaction.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/android-store-transaction.py COPYONLY)
configure_file(tools/android-setup.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/android-setup.py COPYONLY)
install(FILES tools/fdroid-store.py DESTINATION share/isolde)
configure_file(tools/fdroid-store.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/fdroid-store.py COPYONLY)
configure_file(tools/android-session.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/android-session.py COPYONLY)
install(FILES config/android-runtime.json DESTINATION share/isolde/config)
configure_file(tools/provision-android.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/provision-android.py COPYONLY)
configure_file(config/android-runtime.json ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/config/android-runtime.json COPYONLY)
install(FILES tools/vpn-setup.py DESTINATION share/isolde)
install(FILES config/vpn-providers.json DESTINATION share/isolde/config)
configure_file(tools/vpn-setup.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/vpn-setup.py COPYONLY)
configure_file(tools/provision-default-apps.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/provision-default-apps.py COPYONLY)
configure_file(config/vpn-providers.json ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/config/vpn-providers.json COPYONLY)
install(FILES tools/kodi-window.py DESTINATION share/isolde)
configure_file(tools/kodi-window.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/kodi-window.py COPYONLY)
configure_file(tools/component-health.py ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/component-health.py COPYONLY)
install(TARGETS isolde-recovery RUNTIME DESTINATION bin)
install(TARGETS isolde-native-host RUNTIME DESTINATION bin)
install(FILES config/apps.json DESTINATION bin/config)
install(FILES config/app-gallery.json DESTINATION bin/config)
install(FILES config/native-session-bus.conf DESTINATION bin/config)
install(FILES config/art-packs.json DESTINATION bin/config)
install(FILES config/default-apps.json DESTINATION bin/config)
install(FILES config/catalog.json DESTINATION bin/config)
install(FILES config/default-home-layout.json DESTINATION bin/config)
install(FILES config/studio-defaults.json config/quick-build-layouts.json DESTINATION bin/config)
install(DIRECTORY config/packages DESTINATION bin/config)
install(DIRECTORY config/skins DESTINATION bin/config)
install(DIRECTORY kodi/service.isolde.bridge DESTINATION share/isolde/kodi PATTERN "__pycache__" EXCLUDE)
foreach(bridge_file addon.xml bridge.py service.py playback.py artwork.py playlists.py sources.py)
    configure_file(kodi/service.isolde.bridge/${bridge_file} ${CMAKE_CURRENT_BINARY_DIR}/share/isolde/kodi/service.isolde.bridge/${bridge_file} COPYONLY)
endforeach()

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.4 REQUIRED COMPONENTS QuickTest)
    qt_add_executable(isolde_studio_quick_tests tests/studio/quicktest.cpp)
    qt_add_resources(isolde_studio_quick_tests "studio_app_icons" PREFIX "/" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${ISOLDE_APP_ICONS})
    target_link_libraries(isolde_studio_quick_tests PRIVATE isolde_core Qt6::QuickTest Qt6::Quick)
    target_compile_definitions(isolde_studio_quick_tests PRIVATE
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/studio"
        STUDIO_DEFAULTS="${CMAKE_CURRENT_SOURCE_DIR}/config/studio-test-baseline-home.json")
    add_test(NAME studio_quick COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_editor.qml)
    # Keep the aggregate wrapper bounded without cutting off its individually bounded UI cases.
    set_tests_properties(studio_quick PROPERTIES TIMEOUT 120 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_safety COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_safety.qml)
    set_tests_properties(studio_safety PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_selection COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_selection.qml)
    add_test(NAME studio_artwork COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_artwork.qml)
    add_test(NAME studio_workflows COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_workflows.qml)
    add_test(NAME studio_color_interactions COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_color_interactions.qml)
    set_tests_properties(studio_color_interactions PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_performance COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_performance.qml)
    set_tests_properties(studio_performance PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_reuse COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_reuse.qml)
    set_tests_properties(studio_reuse PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_designs COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_designs.qml)
    set_tests_properties(studio_designs PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_cutover COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_cutover.qml)
    set_tests_properties(studio_cutover PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_colors COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_colors.qml)
    add_test(NAME studio_shell COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_shell.qml)
    set_tests_properties(studio_shell PROPERTIES TIMEOUT 30 LABELS "shell;studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    if(ISOLDE_CAPTURE_SKIN_PAIR_GALLERY)
        add_test(NAME skin_pair_gallery COMMAND isolde_studio_quick_tests
            -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_skin_pair_gallery.qml)
        set_tests_properties(skin_pair_gallery PROPERTIES TIMEOUT 180
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    endif()
    add_test(NAME store_remote_ui COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_store.qml)
    add_test(NAME sources_remote_ui COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_sources.qml)
    set_tests_properties(sources_remote_ui PROPERTIES TIMEOUT 60 LABELS "sources;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    set_tests_properties(store_remote_ui PROPERTIES TIMEOUT 30 LABELS "store;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_gestures COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_gestures.qml)
    set_tests_properties(studio_gestures PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_grid COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_grid.qml)
    add_test(NAME studio_grid_controls COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_grid_controls.qml)
    set_tests_properties(studio_grid studio_grid_controls PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_destinations COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_destinations.qml)
    set_tests_properties(studio_destinations PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_ordered COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_ordered.qml)
    set_tests_properties(studio_ordered PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_policies COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_policies.qml)
    set_tests_properties(studio_policies PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_overlays COMMAND isolde_studio_quick_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/studio/tst_overlays.qml)
    set_tests_properties(studio_overlays PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    set_tests_properties(studio_selection studio_artwork studio_colors studio_workflows PROPERTIES TIMEOUT 60 LABELS "studio;quick;qml"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    # The recovered workflow suite adds rendering, skin lifecycle and playlist journeys.
    set_tests_properties(studio_workflows PROPERTIES TIMEOUT 90)
    qt_add_executable(isolde_tests
        tests/tst_isolde.cpp
    )
    target_link_libraries(isolde_tests PRIVATE isolde_core Qt6::Test)
    qt_add_executable(isolde_remote_binding_tests tests/remote_bindings.cpp)
    target_link_libraries(isolde_remote_binding_tests PRIVATE isolde_core Qt6::Test Qt6::Qml Qt6::Quick)
    target_compile_definitions(isolde_remote_binding_tests PRIVATE REMOTE_TEST_QML="${CMAKE_CURRENT_SOURCE_DIR}/tests/RemoteBindingTest.qml")
    add_test(NAME remote_bindings COMMAND isolde_remote_binding_tests)
    set_tests_properties(remote_bindings PROPERTIES TIMEOUT 45 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    qt_add_executable(isolde_t14_tests tests/tst_t14.cpp)
    target_link_libraries(isolde_t14_tests PRIVATE isolde_core Qt6::Test Qt6::Network Qt6::Qml Qt6::Quick)
    target_compile_definitions(isolde_t14_tests PRIVATE
        T14_SUBTITLE_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/SubtitleQueue.qml"
        T14_SUBTITLE_TRACK_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/SubtitleTrackPicker.qml")
    add_test(NAME t14_discovery_subtitles COMMAND isolde_t14_tests)
    set_tests_properties(t14_discovery_subtitles PROPERTIES TIMEOUT 60 LABELS "t14;media;offline"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    qt_add_executable(isolde_web_remote_tests tests/web_remote.cpp)
    target_link_libraries(isolde_web_remote_tests PRIVATE isolde_core Qt6::Test Qt6::Qml Qt6::Quick Qt6::WebEngineQuick)
    target_compile_definitions(isolde_web_remote_tests PRIVATE WEB_REMOTE_TEST_QML="${CMAKE_CURRENT_SOURCE_DIR}/tests/WebRemoteTest.qml")
    qt_add_resources(isolde_web_remote_tests "test_remote" PREFIX "/isolde" BASE src/input FILES src/input/web-remote.js)
    add_dependencies(isolde_web_remote_tests isolde-native-host)
    add_test(NAME web_remote COMMAND isolde_web_remote_tests)
    set_tests_properties(web_remote PROPERTIES TIMEOUT 180 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    qt_add_executable(isolde_desktop_mode_tests tests/tst_desktop_mode.cpp)
    target_link_libraries(isolde_desktop_mode_tests PRIVATE isolde_core Qt6::Test Qt6::Qml Qt6::Quick)
    target_compile_definitions(isolde_desktop_mode_tests PRIVATE STUDIO_DEFAULTS="${CMAKE_CURRENT_SOURCE_DIR}/config/studio-defaults.json" DESKTOP_RETURN_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/DesktopReturnWindow.qml")
    add_test(NAME desktop_mode COMMAND isolde_desktop_mode_tests)
    set_tests_properties(desktop_mode PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME isolde_tests COMMAND isolde_tests)
    qt_add_executable(isolde_capture_tests tests/tst_capture.cpp)
    target_link_libraries(isolde_capture_tests PRIVATE isolde_core Qt6::Test)
    add_test(NAME capture_protocol COMMAND isolde_capture_tests)
    qt_add_executable(isolde_serial_writer_tests tests/tst_serial_command_writer.cpp)
    target_link_libraries(isolde_serial_writer_tests PRIVATE isolde_core Qt6::Test)
    add_test(NAME capture_serial_writer COMMAND isolde_serial_writer_tests)
    qt_add_executable(isolde_component_tests tests/tst_component_contracts.cpp)
    qt_add_executable(isolde_layout_persistence_tests tests/tst_layout_persistence.cpp)
    qt_add_executable(isolde_studio_session_tests tests/tst_studio_session.cpp)
    qt_add_executable(isolde_game_library_tests tests/tst_game_library.cpp)
    qt_add_executable(isolde_settings_power_tests tests/tst_settings_power.cpp)
    qt_add_executable(isolde_software_updates_tests tests/tst_software_updates.cpp)
    target_link_libraries(isolde_software_updates_tests PRIVATE isolde_core Qt6::Test Qt6::Network)
    add_test(NAME software_updates COMMAND isolde_software_updates_tests)
    qt_add_executable(isolde_software_updates_qml_tests tests/tst_software_updates_qml.cpp)
    target_link_libraries(isolde_software_updates_qml_tests PRIVATE Qt6::Test Qt6::Qml Qt6::Quick)
    target_compile_definitions(isolde_software_updates_qml_tests PRIVATE UPDATES_QML_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml")
    add_test(NAME software_updates_qml COMMAND isolde_software_updates_qml_tests)
    set_tests_properties(software_updates_qml PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    qt_add_executable(isolde_guide_tests tests/tst_guide.cpp)
    target_link_libraries(isolde_guide_tests PRIVATE isolde_core Qt6::Test)
    qt_add_resources(isolde_guide_tests "guide_test_defaults" PREFIX "/" FILES config/studio-defaults.json)
    add_test(NAME guide_contracts COMMAND isolde_guide_tests)
    qt_add_executable(isolde_guide_ui_tests tests/guide_ui.cpp)
    target_link_libraries(isolde_guide_ui_tests PRIVATE isolde_core Qt6::Test Qt6::Qml Qt6::Quick)
    target_compile_definitions(isolde_guide_ui_tests PRIVATE GUIDE_DEFAULTS="${CMAKE_CURRENT_SOURCE_DIR}/config/studio-defaults.json" GUIDE_VIEW_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/GuideView.qml" GUIDE_RULE_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/GuideRuleEditor.qml" GUIDE_COMMAND_CENTER_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/CommandCenter.qml")
    add_test(NAME guide_remote_ui COMMAND isolde_guide_ui_tests)
    set_tests_properties(guide_remote_ui PROPERTIES TIMEOUT 45 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    set_tests_properties(guide_contracts PROPERTIES TIMEOUT 60 LABELS "guide;unit")
    qt_add_executable(isolde_games_ui_tests tests/games_ui.cpp)
    target_link_libraries(isolde_games_ui_tests PRIVATE isolde_core Qt6::Test Qt6::Qml Qt6::Quick)
    target_compile_definitions(isolde_games_ui_tests PRIVATE GAMES_WIDGET_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/GamesLibraryWidget.qml")
    add_test(NAME games_remote_ui COMMAND isolde_games_ui_tests)
    set_tests_properties(games_remote_ui PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    target_link_libraries(isolde_component_tests PRIVATE isolde_core Qt6::Test)
    add_test(NAME component_contracts COMMAND isolde_component_tests)
    target_link_libraries(isolde_layout_persistence_tests PRIVATE isolde_core Qt6::Test)
    add_test(NAME layout_persistence_contracts COMMAND isolde_layout_persistence_tests)
    target_link_libraries(isolde_studio_session_tests PRIVATE isolde_core Qt6::Test)
    add_test(NAME studio_session_contracts COMMAND isolde_studio_session_tests)
    target_link_libraries(isolde_game_library_tests PRIVATE isolde_core Qt6::Test)
    add_test(NAME game_library_contracts COMMAND isolde_game_library_tests)
    target_link_libraries(isolde_settings_power_tests PRIVATE isolde_core Qt6::Test)
    add_test(NAME settings_power_contracts COMMAND isolde_settings_power_tests)
    qt_add_executable(isolde_surface_appearance_tests tests/tst_surface_appearance.cpp)
    target_link_libraries(isolde_surface_appearance_tests PRIVATE isolde_core Qt6::Test)
    add_test(NAME surface_appearance_contracts COMMAND isolde_surface_appearance_tests)
    set_tests_properties(surface_appearance_contracts PROPERTIES TIMEOUT 30 LABELS "shell;unit")
    qt_add_executable(isolde_studio_design_tests tests/tst_studio_designs.cpp)
    target_link_libraries(isolde_studio_design_tests PRIVATE isolde_core Qt6::Test)
    qt_add_resources(isolde_studio_design_tests "studio_test_defaults" PREFIX "/" FILES config/studio-defaults.json config/quick-build-layouts.json)
    add_test(NAME studio_design_contracts COMMAND isolde_studio_design_tests)
    set_tests_properties(studio_design_contracts PROPERTIES TIMEOUT 60)
    add_test(NAME studio_unit COMMAND isolde_studio_session_tests
        studioSessionDraftUndoBoundsAndNoWrite studioCommandsAreAtomicAndProfileScoped
        studioApplyAtomicFailureAndFocusPreserved studioCollisionProposalsAndParity
        studioShiftCascadesAreBoundedAndAtomic studioScrollingPagesAreBoundedAndAtomic
        studioHomeDesignationIsAtomicAndProtected studioHeaderValidationAndDraftRollback
        studioPageDefaultsAreDraftOnlyAndScoped studioShapesLabelsAndReplacementAreAtomic
        studioButtonCollectionsAreBoundedAndAtomic studioGifArtworkIsBoundedStagedAndProfileScoped
        studioPastelPresetUsesEditableButtons studioStartingStylesAreValidatedDraftData)
    set_tests_properties(studio_unit PROPERTIES TIMEOUT 30 LABELS "studio;quick;unit")
    qt_add_executable(isolde_home_navigation_tests tests/tst_home_navigation.cpp)
    qt_add_resources(isolde_home_navigation_tests "test_app_icons" PREFIX "/" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${ISOLDE_APP_ICONS})
    target_link_libraries(isolde_home_navigation_tests PRIVATE isolde_core Qt6::Test Qt6::Qml Qt6::Quick)
    target_compile_definitions(isolde_home_navigation_tests PRIVATE HOME_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/HomeScreen.qml")
    target_compile_definitions(isolde_home_navigation_tests PRIVATE CUSTOMIZE_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/CustomizeHomeView.qml")
    target_compile_definitions(isolde_home_navigation_tests PRIVATE REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/visual/home-reference")
    target_compile_definitions(isolde_home_navigation_tests PRIVATE LIBRARY_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/KodiLibraryView.qml")
    target_compile_definitions(isolde_home_navigation_tests PRIVATE PLAYBACK_OPTIONS_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/PlaybackOptionsWindow.qml")
    target_compile_definitions(isolde_home_navigation_tests PRIVATE COMMAND_CENTER_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/CommandCenter.qml")
    target_compile_definitions(isolde_home_navigation_tests PRIVATE APP_GALLERY_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/AppGallery.qml")
    target_compile_definitions(isolde_home_navigation_tests PRIVATE KODI_SETTINGS_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/KodiSettingsView.qml")
    set(ISOLDE_RUNTIME_NAVIGATION_CASES
        allAppsGalleryUsesLocalFilterAndRestoresOrigin allAppsListNavigationUsesSingleRowStep allAppsGridColumnsMatchRemoteNavigationStep
        retainsExactOriginAndRecoversWithoutHomeButton repairsSourceWithRemoteAndCanCancel
        televisionLibraryRemoteFlow universalLocalSearchRemoteFlow pageScopedSourcesAppearInSearch
        searchHeaderSwitchRemoteFocusAndStableResults searchPreferenceProfileIsolationAndWriteFailure
        appSuppliedIconsUseManagedArtwork
        kodiSettingsFollowUserTheme appearancePreviewCancelAndApply composedReferenceNavigationAndGeometry
        pastelReferenceNavigationAndGeometry skinsAndDesignAreReachableFromSettings skinPickerPreviewsWithoutApplying
        placedMenuReachesAdjacentControls
        pageComposerAndIndependentKodiWidgets gridEditorMoveResizeDuplicateRemove)
    set(ISOLDE_STUDIO_NAVIGATION_CASES
        customizeOpensStudioAndPreservesDirtyExit studioRemoteDraftApplyAndCancel
        studioRemotePointerAndInspectorParity studioPreservesLegacyGridMetadataWithoutConversion
        studioSectionGeometryMatchesRuntime studioPageMenuCreatesAndDesignatesHome studioNamedPageViewportMatchesRuntime
        studioRemoteGesturesCollisionsAndAnchors studioRemoteSectionTransferAndCancel studioLegacyRemoteOrdering
        studioScrollingAddMoveAndCancel studioNestedGroupCanvasAndRemoteScope studioCatalogAndContextualInspector)
    add_test(NAME home_component_navigation COMMAND isolde_home_navigation_tests ${ISOLDE_RUNTIME_NAVIGATION_CASES})
    add_test(NAME studio_navigation COMMAND isolde_home_navigation_tests ${ISOLDE_STUDIO_NAVIGATION_CASES})
    # This aggregates remote workflows; per-operation QTRY deadlines still
    # detect stranded focus while the suite budget tolerates full-run load.
    set_tests_properties(studio_navigation PROPERTIES TIMEOUT 90 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME studio_behavior COMMAND isolde_home_navigation_tests
        studioRemoteDraftApplyAndCancel studioRemoteGesturesCollisionsAndAnchors
        studioRemoteSectionTransferAndCancel studioScrollingAddMoveAndCancel)
    set_tests_properties(studio_behavior PROPERTIES TIMEOUT 60 LABELS "studio;behavior"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    set_tests_properties(home_component_navigation PROPERTIES TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        add_test(NAME studio_cutover_report COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_studio_cutover_report.py)
        add_test(NAME backlog2_acceptance_gate COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_backlog2_acceptance.py)
        qt_add_executable(isolde_audio_tests tests/tst_audio.cpp)
        target_link_libraries(isolde_audio_tests PRIVATE isolde_core Qt6::Test)
        target_compile_definitions(isolde_audio_tests PRIVATE AUDIO_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/tests/fake-mixer.py")
        target_compile_definitions(isolde_audio_tests PRIVATE AUDIO_PLAYER_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/tests/fake-audio-player.py")
        add_test(NAME audio_backend COMMAND isolde_audio_tests)
        qt_add_executable(isolde_interface_sound_tests tests/tst_interface_sounds.cpp)
        target_link_libraries(isolde_interface_sound_tests PRIVATE isolde_core Qt6::Test)
        target_compile_definitions(isolde_interface_sound_tests PRIVATE INTERFACE_SOUND_DEFAULTS="${CMAKE_CURRENT_SOURCE_DIR}/config/interface-sounds.json")
        add_test(NAME interface_sounds COMMAND isolde_interface_sound_tests)
        set_tests_properties(interface_sounds PROPERTIES TIMEOUT 30)
        add_test(NAME appliance_installation COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_appliance_install.py)
        add_test(NAME desktop_deb_packaging COMMAND ${CMAKE_COMMAND} -E env
            "ISOLDE_TEST_BUILD_DIR=${CMAKE_BINARY_DIR}" ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_desktop_deb.py)
        add_test(NAME default_app_provisioning COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_default_apps.py)
        add_test(NAME android_provisioning COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_android_provisioning.py)
        add_test(NAME fdroid_store COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fdroid_store.py)
        add_test(NAME store_lifecycle COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_store_lifecycle.py)
        add_test(NAME kodi_import_contracts COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_kodi_import.py)
        add_test(NAME games_provisioning COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_games_provisioning.py)
        add_test(NAME steam_games COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_steam_games.py)
        add_test(NAME portable_game_installer COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_portable_game_installer.py)
        add_test(NAME optical_exec_adapter COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_optical_exec.py)
        add_test(NAME vpn_setup COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_vpn_setup.py)
        add_test(NAME signing_keys COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sign_release.py)
        add_test(NAME update_appliance COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_update_appliance.py)
        qt_add_executable(isolde_vpn_tests tests/tst_vpn.cpp)
        target_link_libraries(isolde_vpn_tests PRIVATE isolde_core Qt6::Test Qt6::Qml Qt6::Quick)
        target_compile_definitions(isolde_vpn_tests PRIVATE VPN_QML="${CMAKE_CURRENT_SOURCE_DIR}/qml/VpnSettingsView.qml")
        add_test(NAME vpn_launch COMMAND isolde_vpn_tests)
        set_tests_properties(vpn_launch PROPERTIES TIMEOUT 40 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
        add_test(NAME appliance_recovery COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_recovery.py)
        add_test(NAME kodi_local_bridge COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_kodi_bridge.py)
        add_test(NAME kodi_playback COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_kodi_playback.py)
        add_test(NAME guide_offline_sandbox COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/guide_offline.py --self-test-system-bwrap)
        set_tests_properties(guide_offline_sandbox PROPERTIES TIMEOUT 15 LABELS "guide;integration")
        add_test(NAME kodi_cached_artwork COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_kodi_artwork.py)
        add_test(NAME component_health COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_component_health.py)
        qt_add_executable(isolde_kodi_media_tests tests/tst_kodi_media.cpp)
        qt_add_executable(isolde_kodi_startup_smoke tools/kodi-startup-smoke.cpp)
        qt_add_executable(isolde_kodi_frontend_smoke tools/kodi-frontend-smoke.cpp)
        qt_add_executable(isolde_kodi_library_smoke tools/kodi-library-smoke.cpp)
        target_link_libraries(isolde_kodi_library_smoke PRIVATE isolde_core)
        add_dependencies(isolde_kodi_library_smoke isolde-native-host)
        target_link_libraries(isolde_kodi_frontend_smoke PRIVATE isolde_core)
        add_dependencies(isolde_kodi_frontend_smoke isolde-native-host)
        target_link_libraries(isolde_kodi_startup_smoke PRIVATE isolde_core)
        add_dependencies(isolde_kodi_startup_smoke isolde-native-host)
        target_link_libraries(isolde_kodi_media_tests PRIVATE isolde_core Qt6::Test)
        add_test(NAME kodi_media_client COMMAND isolde_kodi_media_tests)
        # Keep the expanded Kodi client registration bounded while collecting failures after the original 120-second cutoff.
        set_tests_properties(kodi_media_client PROPERTIES TIMEOUT 240)
        # Give every Backlog 2 card a product test entry point for focused repair.
        # The installed acceptance campaign separately exercises the deployed application.
        function(isolde_backlog2_test card target)
            add_test(NAME backlog2_${card} COMMAND ${target} ${ARGN})
            set_tests_properties(backlog2_${card} PROPERTIES
                TIMEOUT 90 LABELS "backlog2"
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
        endfunction()
        isolde_backlog2_test(F01 isolde_component_tests
            versionedFieldRoleSlotActionDefinitionsValidate singleAndSequenceUseTheSameOriginValidation)
        isolde_backlog2_test(F02 isolde_home_navigation_tests
            appearancePreviewCancelAndApply skinPickerPreviewsWithoutApplying kodiSettingsFollowUserTheme
            composedReferenceNavigationAndGeometry pastelReferenceNavigationAndGeometry)
        isolde_backlog2_test(B01 isolde_home_navigation_tests televisionLibraryRemoteFlow)
        isolde_backlog2_test(B02 isolde_kodi_media_tests
            searchHandlesAmbiguousTitles sortPreservesEqualValuesAcrossPages
            searchResumesAfterBackAndProfileSwitch searchHandlesMissingSelection
            searchEmptyVersusDisconnected searchLocalUnderNetworkDenial)
        isolde_backlog2_test(B03 isolde_kodi_media_tests metadataEditConfirmedAndRejected artworkSelectionCancellation)
        isolde_backlog2_test(B04 isolde_kodi_media_tests
            scansConfiguredSources observedScanCompletes rejectedScanIsNotSuccess
            cleanLibraryAcceptedAndRejected cancelledCleanLeavesOriginalState exportSettingsVerified)
        isolde_backlog2_test(B05 isolde_kodi_media_tests
            resumeRestartChoiceRespected seekPreviewCommitAndCancel nextEpisodeOptInAutoPlay
            playbackStaleSessionRecovery playbackExactFocusReturn chaptersListReturned chapterSeekSelected
            guideStreamSurvivesSlowKodiOpen)
        isolde_backlog2_test(B06 isolde_kodi_media_tests
            playlistPreviewLeavesSavedUntouched playlistStableShelfReferenceAcrossRename
            playlistIdenticalReorderAcrossInputs playlistInvalidNestedRulesRejected
            playlistStaleWriteRejected playlistReopenSavedQueue customLibraryNodePagesRestoreCatalogFocus)
        isolde_backlog2_test(B07 isolde_guide_ui_tests pvrPreviewMappingImportAndFailedRefreshPreserveCache)
        isolde_backlog2_test(B08 isolde_settings_power_tests
            settingsNavigationIsBoundedAndProfileLocal settingsRejectsUnsupportedValues
            settingsDeniedActionsAndProfileSwitch settingsRestrictionsCanBeCleared settingsRestrictionsPersistAfterReopen)
        isolde_backlog2_test(B09 isolde_kodi_media_tests
            musicAlbumsTracksAndKodiPlayback musicShuffleRepeatControls musicLyricsVisualizationSlots
            picturesSlideshowControls musicVideosPicturesLibraryViews musicCrossfadeAndReplayGain)
        qt_add_executable(isolde_native_smoke tools/native-session-smoke.cpp)
        target_link_libraries(isolde_native_smoke PRIVATE isolde_core)
        add_dependencies(isolde_native_smoke isolde-native-host)
        qt_add_executable(isolde_native_sandbox_tests tests/tst_native_sandbox.cpp)
        target_link_libraries(isolde_native_sandbox_tests PRIVATE isolde_core Qt6::Test)
        add_dependencies(isolde_native_sandbox_tests isolde-native-host)
        add_test(NAME native_profile_isolation COMMAND isolde_native_sandbox_tests)
        set_tests_properties(native_profile_isolation PROPERTIES TIMEOUT 90)
    endif()
    qt_add_executable(isolde_profile_browser_tests tests/profile_browser.cpp)
    target_link_libraries(isolde_profile_browser_tests PRIVATE Qt6::Qml Qt6::Quick Qt6::WebEngineQuick)
    target_compile_definitions(isolde_profile_browser_tests PRIVATE PROFILE_TEST_QML="${CMAKE_CURRENT_SOURCE_DIR}/tests/ProfileBrowserTest.qml")
    add_test(NAME profile_browser_isolation COMMAND isolde_profile_browser_tests)
    set_tests_properties(profile_browser_isolation PROPERTIES TIMEOUT 180 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
endif()
qt_add_executable(isolde_home_layout_tests tests/tst_home_layout.cpp)
target_link_libraries(isolde_home_layout_tests PRIVATE isolde_core Qt6::Test)
add_test(NAME home_layout COMMAND isolde_home_layout_tests)
