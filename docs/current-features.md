# Isolde feature catalog

**Version 0.0.1.11 · December 16, 2026**

Isolde is a remote-first Linux entertainment interface. It brings local media, TV channels, games, apps and connected inputs together on pages you can redesign for each profile. Kodi manages the media library and playback. Isolde manages the interface, navigation and connections between features.

This inventory covers user-facing features in the [current source version](../VERSION). It includes optional integrations and identifies their requirements. A feature can be implemented without every combination having passed an installed walkthrough. See [coverage and limits](#coverage-and-limits) for the main exceptions.

| I want to… | Go to |
| --- | --- |
| Start using Isolde | [Setup and profiles](#setup-and-profiles) · [Home and navigation](#home-and-navigation) |
| Watch or listen | [Media library](#media-library) · [Search and discovery](#search-and-discovery) · [Playback](#playback) · [Music](#music) · [Subtitles](#subtitles) · [TV Guide](#tv-guide-and-personal-channels) |
| Launch something | [Apps and Store](#apps-and-store) · [Games](#games) · [Inputs and devices](#inputs-and-devices) |
| Change the interface | [Skin Studio](#skin-studio) · [Component catalog](#component-catalog) · [Ambient mode](#ambient-mode-and-screensavers) |
| Manage the system | [Controls and accessibility](#controls-and-accessibility) · [Networking and casting](#networking-and-casting) · [Updates and recovery](#updates-and-recovery) |

## Setup and profiles

- Open the setup guide at first launch or revisit it from System & Support. Check the network, continue offline, choose an appearance and enter Home.
- Choose a layout and theme in either order. Adjust Background, Cards, Text and Accent colors, with Highlight available in advanced settings.
- Try the design with a remote, switch pages and toggle sample content before applying. The trial uses sample dialogs for actions.
- Start with the Household profile. Create, rename and switch profiles using the remote and on-screen keyboard. Isolde remembers the last selected profile.
- Keep separate Home layouts, categories, themes, widgets, ambient preferences, managed slideshows and web browser storage. A new profile starts with the default Home.
- Control editing permissions and restrict supported Kodi destinations by profile. A visual family preset alone provides no access control.

### Starting designs

| Choice | Available designs |
| --- | --- |
| Built-in skins | Cinema lounge, Pastel sky, Arctic |
| Additional layouts | Sidebar library, Streaming hub, Shortcut grid, Cinematic shelves, Compact launcher, Live TV dashboard, Music dashboard, Games dashboard |
| Start from scratch | Blank |
| Additional color palettes | Midnight, Porcelain, Forest, Ember, OLED, Violet |

The [layout catalog](../config/quick-build-layouts.json) and [built-in skins](../src/home/HomeSkins.cpp) supply the starting designs. Blank was added after the 12-layout gallery review.

## Home and navigation

- Open apps, pages, media, collections, TV Guide, games, inputs and settings from tiles, shelves, page menus and header shortcuts.
- Browse installed apps in All Apps, organize shortcuts in folders or carousels, and place selected apps directly on a page.
- Use the command center for search, setup and retry actions, connection status and shortcuts to common settings.
- Move between tabs, sidebars, grids, scrolling sections and overlays. Return to the originating page, selected item and scroll position on supported return paths.
- Open contextual menus for item actions, shelf options or **Edit this page**. Reach Settings and Home editing even when the layout is empty.
- Show detected discs, drives and folders in a dedicated region. Choose which sources appear and how notices are presented. Repair missing source links.

## Media library

| Task | Available features |
| --- | --- |
| Connect existing media | Grant folder access, add Kodi sources, configure content and metadata options, scan video or music folders, refresh the library connection and restart the Kodi background service. Empty library components offer setup directly. |
| Bring over an existing Kodi setup | Review an import from desktop Kodi and use the import rollback path. Keep existing media files in their original folders. |
| Browse video | Movies, TV shows, seasons, episodes, movie sets, collections, Recently Added, Continue Watching and paged results. Find the first unwatched season or play an unwatched episode. |
| Inspect and correct titles | View artwork, descriptions, year, rating, genre and progress. Change posters, edit supported Kodi metadata, reload confirmed values and mark titles watched or unwatched. |
| Organize a library | Browse saved collections and playlists, save playlists, create smart playlists and define filtered library views called nodes. |
| Build rules | Match all or any rules using supported fields such as title, release year, genre, play count, progress, last played, date added or saved playlist membership. Preview matches and choose sort direction. |
| Maintain the library | Refresh sources, review and confirm supported library cleanup operations, retry failed requests and inspect available Kodi capabilities. |

Kodi owns media identity, artwork, watched history, resume positions and playback. Available fields and operations depend on the connected library and media type.

## Search and discovery

- Search local Kodi movies, shows and episodes offline. Page through results, inspect details, browse collections and start playback.
- Find apps and actions through the command center. Launch an available app or open installation, setup or retry options.
- Turn Web search on or off from the header. With Web off, search stays local. Turning it off also suppresses outstanding online results.
- With Web enabled, check regional viewing options, provider availability, attribution and freshness. Open supported provider routes or a service search.
- Prefer matching local copies by default. Turn off **Always Play Locally When Available** to see viewing choices where supported. Library shelves still open local media directly.
- Add a search box and results to a custom page. This Studio component currently searches Kodi movies and TV shows. It can use its own toolbar or a linked action bar.

## Playback

- Play, pause, resume, restart, stop, seek, skip to the previous or next title, and select chapters where available.
- Review playback information, choose audio tracks, adjust audio synchronization and change playback speed.
- Select Normal, Zoom, Wide zoom or Original size for video.
- Select subtitle tracks, adjust subtitle timing and inspect language or forced-track indicators.
- Use resume prompts, watched progress, Continue Watching and optional next-item playback. Stop and return to the originating selection.
- Put playback controls, queue information and playback state on custom pages. The active player determines available controls.

## Music

- Browse artists, albums, songs, genres, playlists and ranked Top Songs. Change shelf filters and open album options.
- Start a song at its position in a chart or playlist. Kodi uses the selected list as the playback queue.
- Inspect Now Playing and Up Next, play a selected queue entry and browse while listening.
- Toggle shuffle, choose Repeat off, one or all, and adjust crossfade and ReplayGain by album or track.
- Combine album artwork, song lists, playlists, queue and transport controls on a Music dashboard.

## Subtitles

- Choose existing subtitle tracks during playback and adjust their timing.
- Use Linguist to queue supported subtitle generation or SRT translation jobs, review results and cancel work.
- Use installed language resources offline. Keep original subtitle files, Unicode text and information about how new results were produced.

## TV Guide and personal channels

- Browse a compact channel widget, an overlay or the full electronic program guide. See program progress, inspect details, find a channel or time, choose groups and watch available live channels.
- Use supported TV sources and listings, review channel mappings and browse cached listings when a source is unavailable.
- Build personal channels from local media with matching rules. Preview matches, assign channel numbers, edit channels and regenerate future programming.
- Set calendar blocks by day, choose matching rules for each block and insert filler or short clips between programs.
- Choose schedule behavior including real-time progression, pause while off, fixed ordering and shuffle. Saved schedules survive restarts.
- Import local channel packages, review media mappings and replace missing programs through the repair workflow.
- Embed the Guide in a page alongside navigation and channel management controls.

## Apps and Store

- Browse the curated Store, search and refresh online catalogs, inspect app status, install supported packages, retry setup, update and remove managed apps.
- Use verified package updates and rollback where supported. Configure Android support and browse supported F-Droid packages.
- Open web apps in a Chromium-based view with profile-specific sign-ins, remote input and full-screen controls. Launch supported desktop and Android sessions.
- Enter Desktop mode and use the configurable **Return to Isolde** action to come back from supported external sessions.

| Packaged integration | Entries in the [Store catalog](../config/catalog.json) |
| --- | --- |
| Web | Plex, Home Assistant |
| Desktop and service launchers | Kodi, Spotify, FreeTube, CBC Gem, Prime Video, Disney+, Paramount+, Crunchyroll, Netflix, Peacock |
| Android | SmartTube |
| Games | Steam, SuperTux and the runtimes listed below |
| Demo entries only | Weather, Radio, Photos and Retro Arcade use mock sessions. The separate ambient photo slideshow works with local images. |

Catalog entries provide setup or launch paths. External services can require installation, a compatible runtime, internet access, an account, a subscription, regional availability or DRM support.

## Games

- Maintain a profile-specific catalog of games, editions, installations and sources. Add titles manually, preview background imports, edit metadata and assign artwork.
- Browse All, Favorites, Recent, Recently Added and Continue Playing. Search locally, filter by platform, franchise or tag, and organize collections.
- Open game details, choose an edition or installation, launch it, track activity and return to the library. Keep installed gaming apps on a separate shelf if desired.
- Discover supported Steam installations and launch through Steam. Add installed or portable PC games independently of Steam.
- Review supported local installers, prerequisites and destinations before installation. Recognize supported optical media, prompt for required discs and handle disc changes without autorun.
- Set up supported emulators, check formats and required firmware, configure input and review launch failures.

### Emulator catalog

| Runtime | Target systems |
| --- | --- |
| RetroArch | NES, Game Boy, Game Boy Color, Game Boy Advance, SNES, PlayStation, Nintendo DS, Virtual Boy |
| PPSSPP, PCSX2, RPCS3, shadPS4, Vita3K | PSP, PlayStation 2, PlayStation 3, PlayStation 4, PS Vita respectively |
| Dolphin, Cemu | GameCube and Wii through Dolphin, Wii U through Cemu |
| xemu, Xenia Canary | Original Xbox and Xbox 360 respectively |

The [runtime matrix](../config/game-runtimes.json) specifies formats, packages and firmware requirements. Compatibility varies by title and system. Users supply their games and any required firmware.

## Inputs and devices

- Select a capture card, video format and HDMI audio source. Preview staged settings, apply or discard changes, refresh devices and release the card.
- Name and select up to eight HDMI switcher inputs. Configure the serial port, speed and command format, then test switching with compatible equipment.
- Open a capture preview independently of Kodi and place input shortcuts or device controls on a page.
- Choose audio output and startup preferences, adjust volume and use supported audio routes.
- Check HDMI-CEC availability and test TV power or standby commands on compatible systems.

## Skin Studio

### Pages and layout

- Start from a skin, template or blank design. Create, name, duplicate, reorder, edit and remove pages. Set up navigation between them.
- Follow all pages automatically or curate an ordered subset. Use text, cards or round buttons for page links and arrange them in rows or columns.
- Edit on a canvas with a remote or desktop pointer. Select, move, resize, duplicate, replace and delete components. Zoom the canvas and inspect nested groups and layers.
- Preview how neighboring items move to make space. Confirm the entire move or cancel it. Review conflicts before accepting an alternative placement.
- Configure section size, spacing, alignment, scrolling and responsive rules. Preview wide, square and tall viewports.
- Set directional focus links, review navigation and control how focus returns after closing overlays.

### Appearance and behavior

- Change palettes, backgrounds, text, accent and highlight colors using named swatches and a color wheel.
- Set artwork, framing, crop, fit, labels, typography, density, opacity, corners, spacing and focus styling where supported.
- Share theme settings across Home, pages and supported shell surfaces. Override individual components or reset them to the theme.
- Style active, loading, empty, error, retry, expanded, pending, successful, playing, paused, buffering, ended, progress, completed, checked, indeterminate, offline, stale and hover states where applicable.
- Link a selected shelf item to a featured panel, details or action bar. Connect filters, sorting and search results to compatible components. Combined Watched filtering currently applies to movie views.
- Assign shortcuts and supported action sequences. Reuse an actionable page button in the header. Configure content slots and replace compatible items in place.

### Reuse, preview and recovery

- Copy and paste appearance, save shared styles, link or detach instances and reset local overrides.
- Save designs to **My components**, insert independent copies or linked instances, and update linked copies together.
- Use templates, reusable sections, content slots and shared design values. Import and export supported skin packages with managed artwork.
- Lock the editor against accidental changes. Test navigation, stress-test content and inspect page health before applying.
- Choose a private reference image, adjust its opacity and show or hide it while editing.
- Undo and redo draft changes, preview without saving, cancel, apply, reopen, save named versions and restore earlier designs.
- Reset a page or recover a working layout. Isolde validates changes before saving and falls back to packaged defaults if a stored layout is unusable.

Layouts are data. The editor supports up to 64 pages per profile, grids of 4–16 columns by 3–10 rows, and layout limits of 4 MiB, 1,024 components and 128 categories.

## Component catalog

All 30 entries from the [Studio component picker](../config/studio-defaults.json) are grouped here by use. Some entries open a selection of more specific widgets.

| Use | Components |
| --- | --- |
| Structure and decoration | Page panel, Adaptive container, Shape, Text, Image |
| Navigation and commands | Button, Button shelf, Page tabs, Page menu, Header and action bar |
| Browsing and selection | Media shelf, Filter and sort bar, Search box and results, Featured panel, Media details panel |
| Apps and sources | App carousel, App folder, Source notice slot, Detected sources |
| Entertainment | Recently viewed, Music library, TV Guide, Playback bar and queue |
| Overlays and feedback | Dialog, Drawer, Status and progress |
| Utilities | Widgets, Device and quick settings |
| Moving backgrounds and media | Slideshow, Looping video |

## Ambient mode and screensavers

- Set an idle timeout, select a visual mode, preview it immediately or activate ambient mode with a remote shortcut.
- Choose a managed or selected photo folder, import sample photos, rescan, shuffle, set slideshow speed and change image fit.
- Show or hide the clock, date and system hints.
- Design profile-specific screensaver pages using supported widgets, text, artwork, managed GIFs and slideshows. Select and rotate pages or restore defaults.

## Controls and accessibility

- Navigate with directional buttons, Confirm, Back, Menu and Search. Use keyboard, pointer, media remote, simple TV remote or supported gamepad controls.
- Choose a remote profile, listen for and test buttons, review custom bindings, change power behavior and restore defaults.
- Enter text with the on-screen keyboard or physical keyboard. Configure how keyboard keys act while typing.
- Adjust safe area, interface scale, text size, contrast and reduced motion. Customize focus indicators through the theme.
- Select interface sound themes, navigation feedback and sound level independently of media controls.

## Networking and casting

- Check wired and Wi-Fi connection state, connect to wireless networks and manage saved networks.
- Set up supported Surfshark VPN connections, save locations, switch locations and disconnect. Provider access is required.
- Enable **TV view** to stream the Isolde display and local audio to one compatible browser on the private network.
- Enable **Phone remote** to control the running Isolde session from a phone browser. TV view and Phone remote can run independently.
- Use separate session passwords and verify the local HTTPS certificate fingerprint. Casting starts off and stops on profile switch or restart.

See [local casting requirements](local-cast.md) for browser, display and network requirements. These controls do not establish support for sending an arbitrary video from a phone app to Isolde.

## Updates and recovery

- Review the installed version, acknowledgments, diagnostics and setup guide under System & Support.
- Check for software updates, review or dismiss notifications, save the current version, install an update and restart Isolde.
- Use the previous-release recovery option on supported appliance installations. See the [installation and update guide](install-release-update.md).
- Refresh power capabilities and choose suspend, restart or shutdown where the operating system permits.
- Continue using local media, saved artwork, local search, installed subtitle resources, layouts and recovery offline. Online catalogs, provider lookups and downloads require connectivity.

## Coverage and limits

- **Recent setup changes.** The revised folder-to-source-to-scan path has focused navigation coverage. A real import and scan through that exact sequence remains unverified.
- **Studio.** Installed Lounge and Pastel save, reopen and reset journeys passed. Independent blank-page builds of the smart TV hub, streaming, Live TV, music and games references remain open. Trial content does not prove live playback.
- **Hardware and external services.** VM evidence covers software paths, including virtual devices. It cannot guarantee a particular capture card, switcher, TV, streaming account or game will work.
- **Scope.** This inventory excludes roadmap-only proposals such as full parent-managed child accounts, universal maturity filtering and phone-initiated media casting. It makes no claim of a complete screen-reader installation walkthrough.

### Sources for maintaining this list

- [Implementation and VM evidence](agent-backlog.md) · [Profile behavior](profiles.md) · [Kodi capability catalog](../config/kodi-capabilities.json)
- [Setup controls](../qml/SetupWizard.qml) · [Studio controls](../qml/StudioInspector.qml) · [Shared actions and settings](../config/studio-defaults.json)
- [Library](../qml/KodiLibraryView.qml) · [Playback](../qml/PlaybackOptionsWindow.qml) · [Guide](../qml/GuideView.qml) · [Games](../qml/GamesLibraryWidget.qml)
- [Capture](../qml/CaptureSettingsView.qml) · [Remote setup](../qml/RemoteSettingsView.qml) · [Ambient settings](../qml/AmbientSettingsView.qml) · [Software updates](../qml/SoftwareUpdatesView.qml)
