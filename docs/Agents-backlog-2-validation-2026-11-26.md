# Independent validation of Agents backlog 2

## Final candidate reconciliation — 2026-12-02

The exact committed candidate `ceaf869c9bb79dcc43d8ea03068352910e70cc97` is
accepted for the Backlog 2 software boundary. VM run
`backlog2-accepted-20261202-ceaf869` passed all 84 CTest registrations and its
exact installed release completed all 22 production journey batches.

The candidate-bound exporter created all 36 required installed scenario
receipts under `report/backlog2/`. Each receipt binds the frozen source
manifest, tested executable, installed release, reviewed capture, journey
trace and the card's named assertions. The generated
`backlog2-acceptance.json` reports `passed: true`, `scenariosPassed: 36`, and
`scenariosRequired: 36`.

The corrected candidate preserves content-slot metadata through schema and
Studio design normalization, accepts Kodi and Fanart.TV artwork sources, and
uses explicit Backup-row retries after Kodi's asynchronous safe shutdown.
The installed Kodi Import journey verifies preview/no-write, backup, import,
rollback, malformed export refusal, export restore and exact Desktop return.

Evidence: `build/vm-oracle/backlog2-accepted-20261202-ceaf869/report/ctest.xml`,
`report/backlog2/`, `report/backlog2-visual-*.json` and
`backlog2-acceptance.json`.

Reviewed November 26, 2026. Candidate `6f7fffb6d486339e294e0ec8e581bb3127ca2ec9` on `backlog-cards-complete`. This review changed documentation only.

## Verdict

The claim that the backlog is fully implemented and tested is contradicted by both the candidate's source and its VM receipts. No card was validated as complete. There is reusable code and prior verified work, including normalized episode watch state and the first themed hierarchy slices. These narrower results do not close the integrated cards.

| Exact candidate VM run | Result | Evidence |
| --- | --- | --- |
| `20261126-194915-fdd35b` | 40 passed, 31 failed, 1 timed out, 72 total | [CTest](../build/vm-oracle/20261126-194915-fdd35b/report/ctest.log), [snapshot HEAD](../build/vm-oracle/20261126-194915-fdd35b/snapshot/head.txt) |
| `20261126-191206-5cbb6a` | Same totals on a second clean snapshot of the same commit | [CTest](../build/vm-oracle/20261126-191206-5cbb6a/report/ctest.log), [snapshot HEAD](../build/vm-oracle/20261126-191206-5cbb6a/snapshot/head.txt) |

Both snapshots report an empty working-tree status. The full-suite gate has two matching failures, so this review reused the receipts without launching another unchanged full run. I found no reviewed installed two-skin candidate receipt closing the hierarchy journey or a completed support matrix substantiating the conditional operations. Earlier focused receipts cover their recorded sources only. The dated A00 inventory remains a useful baseline. Entries in progress notes that cite a method or test name establish discoverability, and still require passing integration and runtime evidence.

## Card findings

| Card | Validation and blocker |
| --- | --- |
| **F01 — Versioned bindings and actions** | Partial. Watch-state normalization and action validation code exist. The candidate fails its own versioned field/role/slot/action contract test with “Inspector field contains unknown key.” No passing cross-surface contract proves the stale or unauthorized action behavior. [Component contract evidence](../build/vm-oracle/20261126-194915-fdd35b/report/ctest.log#L3164) |
| **F02 — Templates, editor and recovery** | Regressed. The Studio slot inspector throws null/undefined errors, deployed defaults are rejected under test, and the component slot validation test rejects its allowed fixture. The new `StudioSlotInspector.qml` is instantiated in Studio, but is absent from the app's explicit QML module file list. Tests loading source files can see components the packaged app omits. [Studio inspector](../qml/StudioInspector.qml#L901), [module list](../CMakeLists.txt#L197) |
| **B01 — Video library and viewing history** | Partial and failing. The candidate's mark-watched regression fails before observing the expected bridge method. The TV remote-flow test reaches the wrong media kind at its music handoff. Earlier themed episode and season slices are supported by narrower receipts. The current card still lacks installed two-skin acceptance, verified watched badge/count/shelf refresh, and the supported sets/version/extra matrix. [VM results](../build/vm-oracle/20261126-194915-fdd35b/report/ctest.log#L3335) |
| **B02 — Search, browsing and actions** | Regressed. The search test subscribes to a five-argument signal and production emits six. The registration fails. The Kodi client suite also reports ambiguous-title, paging/sort, and missing-selection failures. The C++ facet path adds a `facetfilters` property with no matching managed bridge translation and the added context-menu QML has no production instantiation. [Search signal](../qml/CommandCenter.qml#L71), [facet request](../src/media/KodiMedia.cpp#L1218) |
| **B03 — Metadata and art** | Partial and failing. The edit test fails. The controller exposes a TV-show metadata branch, while the bridge admits only movie and episode writes. Real NFO and cached-artwork offline journeys for the expanded roles remain unproven. The existing cached-artwork registration passed, which is reusable evidence at its own scope. [Controller](../src/media/KodiMedia.cpp#L2075), [bridge allowlist](../kodi/service.isolde.bridge/bridge.py#L164) |
| **B04 — Sources and maintenance** | Broken paths. Clean sends `showdialogs: false` from C++, and the bridge rejects any caller-supplied parameter for that method. Export invokes the helper with `export`, which the helper's argument parser rejects. The managed bridge test also observed a scan-boundary request accepted where denial was expected. [Clean client](../src/media/KodiMedia_sources.cpp#L112), [Clean bridge](../kodi/service.isolde.bridge/bridge.py#L328), [export call](../src/media/KodiImporter.cpp#L386), [helper choices](../tools/kodi-import.py#L272) |
| **B05 — Player and OSD** | Partial and failing. Seek and opt-in tests fail. The next-episode callback changes index, loads a page and returns without dispatching next playback. `ResumeRestartDialog.qml` is used by Main and is missing from the explicit QML module list. Track and ordinary playback code exist, and the bridge playback registration passed. The required installed stale-session, fallback and full option journey remains unverified. [Next-episode callback](../src/media/KodiMedia_execute.cpp#L1405), [dialog use](../qml/Main.qml#L800), [module list](../CMakeLists.txt#L197) |
| **B06 — Queue and playlists** | Partial. Existing playlist operations are substantial. The new restore path reads playlist order into Isolde's `m_queueMembers`; it does not repopulate the Kodi player's active queue. The timed-out Kodi client registration cannot substantiate queue, stale-write or remote/pointer parity claims. [Queue request](../src/media/KodiMedia_collections.cpp#L658), [queue response](../src/media/KodiMedia_execute.cpp#L1017) |
| **B07 — Live TV and PVR** | Partial and failing. T11 Guide/PseudoTV behavior is prior evidence. The current Guide contract fails on packaged Studio options. New group and recording methods forward PVR calls, but no reviewed supported-backend matrix or provider positive/denied receipts establish recordings, timers, groups or timeshift as working. Group selection also has a getter that ignores its group ID. [PVR paths](../kodi/service.isolde.bridge/playback.py#L531), [group getter](../src/media/KodiMedia.cpp#L2635) |
| **B08 — Settings and restrictions** | Partial and failing. Four settings tests fail at profile creation before reaching any of the claimed settings scenarios. The new restriction helper is used to edit and render restrictions in Kodi Settings. That does not prove locked media is filtered out before bindings or denied at dispatch. [Settings UI](../qml/KodiSettingsView.qml#L34), [VM results](../build/vm-oracle/20261126-194915-fdd35b/report/ctest.log#L3245) |
| **B09 — Music, videos and pictures** | Partial with false-success behavior. The slideshow method accepts a path and mutates an Isolde flag without a Kodi request. Shuffle and repeat only update local fields; lyrics and visualization return local values rather than fetching provider output. Config entries advertise routes, and one changed the existing remote music handoff to Pictures in the failing UI test. No installed media fixture proves the additional workflows. [Music and slideshow implementation](../src/media/KodiMedia_collections.cpp#L721), [TV remote result](../build/vm-oracle/20261126-194915-fdd35b/report/ctest.log#L3335) |

## Failure inventory and verification gaps

- Studio Quick, safety, selection, artwork, workflows, color interactions, performance, reuse, designs, cutover, colors, shell, gestures, grid, grid controls, destinations, ordered insertion, policies, overlays, unit, navigation and behavior registrations failed. Observed failures include null slot properties, missing inspector data, refused placement, missing presets, and lost or incorrect editor focus.
- Sources Remote UI, Guide Contracts, Component Contracts, Studio Session Contracts, Settings Power Contracts, Studio Design Contracts, and Home Component Navigation also failed. Home reports the unexpected Pictures route and search-signal mismatch.
- Appliance Installation reported an error in restoring the current release. Kodi Local Bridge rejected the scan-boundary expectation. Kodi Media Client timed out after reporting failures in media folder permissions, mark watched, ambiguous-title search, equal sort values across pages, missing selection, empty/disconnected distinction, metadata edit, clean acceptance, clean cancellation, seek, and autoplay. Individual assertions and locations are retained in the [full CTest log](../build/vm-oracle/20261126-194915-fdd35b/report/ctest.log).
- The release gate bars deployment of a failed candidate. No new feature credit is awarded on this review. First fix the Studio/schema and packaging regressions, then the Kodi boundary and false-success paths. Re-run affected registrations before spending another full-suite run, then exercise the installed real-Kodi scenarios and independent skins required by the backlog.

## Repair checkpoint on the same branch

The first repair batch preserves the branch history and its implementation. It brings the Studio catalog back within the existing 128 KiB cap without changing the parsed catalog data and accepts both legacy and explicit v1 action categories. It packages the slot inspector and resume dialog, handles an empty slot selection, and makes Back cancel the resume prompt. Clean now uses the bridge-owned confirmation parameters and the existing scalar acknowledgement path. Its UI requires an explicit confirmation and respects profile editing permission. The watched-write adapter translates Isolde's edit object into Kodi's top-level parameters and refreshes the active page after Kodi confirms. The library exposes the action on episode and movie details.

The two targeted Python bridge tests passed on the host. Windows lacks the Unix socket and POSIX ownership APIs used by other bridge tests, so their verdict belongs to the Linux VM. The unchanged full-suite failure receipts above remain the comparison baseline. The first repair attempt stopped during snapshot creation because a source file changed while the archive was being generated. The next run uses the frozen batch.

### Follow-up evidence

- [Media repairs B](../build/vm-oracle/backlog2-repair-foundation-b/report/ctest.log) built the app and passed six of eight registrations. Studio navigation and the bridge passed. Home navigation and Kodi client remained open.
- [Studio repairs C](../build/vm-oracle/backlog2-repair-studio-c/report/ctest.log) passed eleven of twelve registrations. Home navigation, Studio navigation and behavior passed. Component contracts retained a fixture that requested source validation without supplying a source. The fixture now uses the normal source-derivation path and requires a new run.
- [Media repairs D](../build/vm-oracle/backlog2-repair-media-d/report/ctest.log) built the app and passed seven of eight registrations. The Kodi client timed out. Before timing out, it passed watched-write dispatch, search/sort, source Clean, metadata boundary, and seek cases. Remaining failures include autoplay, stale session, exact playback return, and playlist fixtures. This snapshot includes the private export helper and its disposable file round-trip test.
- The next-episode opt-in now reuses Kodi's paged adjacent playback only on a natural end from an ordered season. Shuffle and repeat now dispatch to the owned audio player and require Kodi read-back. The standalone Python playback suite passed 36 cases. See the [Kodi player RPC contract](https://kodi.wiki/view/JSON-RPC_API/v13.5#Player).
- The full suite and installed visual journeys remain open, as do the unresolved capabilities in the card findings. No candidate has been deployed.
- [Kodi repairs E](../build/vm-oracle/backlog2-repair-kodi-e/report/ctest.log) passed Linux import and local bridge registrations. The client passed natural autoplay across the episode-page boundary, explicit-stop handling, playback return, and the confirmed music shuffle/repeat path before reaching the default 120-second cutoff. Remaining failures in session recovery, playlist cases and audio offset were recorded. The client registration now has a bounded 240-second timeout so later otherwise-unreported cases can run.
- The latest batch translates audio delay milliseconds to Kodi's seconds, reads back its accepted offset, and uses Kodi's supported integer speed steps. Its standalone Python playback suite passed 37 cases. The new presentation bindings expose numeric values to QML and reset on playback stop.
- [Kodi repairs F](../build/vm-oracle/backlog2-repair-kodi-f/report/ctest.log) completed in 193 seconds without a timeout. The Kodi client reported 69 passes and 13 failures, including stale-session control, playlist reorder/nesting/stale write/queue restore, subtitle delay, next-unwatched selection, versions, chapter seek, music settings and PVR groups. Import and local bridge registrations passed. This is the first complete failure inventory for this client registration after the branch expansion.
- [Component repairs G](../build/vm-oracle/backlog2-repair-components-g/report/ctest.log) passed the component contract registration, including the corrected slot fixture. Latest PVR read changes use the documented Kodi channel-group and channel methods, and the standalone playback bridge suite passed 38 cases. PVR group mutation and the installed Guide integration remain open. [Kodi PVR RPC contract](https://kodi.wiki/view/JSON-RPC_API/v13.5#PVR)
- [Guide repairs H](../build/vm-oracle/backlog2-repair-guide-h/report/ctest.log) built the branch and passed four of five registrations, including Guide contracts, Guide remote UI, Kodi bridge and playback. The Kodi client finished with 72 passing cases and 10 failures. The PVR group and scoped-member reads and stale-session control now pass. The remaining cases cover playlist reorder, nested rules, stale write, queue restore, subtitle delay, next unwatched, versions, chapter seek, music settings, and PVR group writes.
- After H's snapshot was frozen, browse filters were corrected to preserve title search and translate watched/movie facets to a bounded Kodi compound filter. Three targeted host bridge checks passed. This last edit still needs Linux VM and installed verification.

### B01 next-unwatched repair

Episode details now offers a separate find and confirm action for the first unwatched episode in that season. Kodi supplies the result with a one-row request scoped to show and season and ordered by episode number. The bridge translates the private option to Kodi's play-count filter. The client rejects missing or nonzero play counts and expires the candidate when the browse generation changes. The first-unwatched-season option and installed walkthrough remain open.
- [Media run A](../build/vm-oracle/backlog2-next-unwatched-a/report/ctest.log) passed the Next Unwatched backend case, including rejecting a watched response, launching the confirmed movie, limiting episodes to the open season and discarding the candidate on Back. Seven of eight CTest registrations passed. The Kodi client completed with 73 passes and nine other failures.
- [Navigation run B](../build/vm-oracle/backlog2-next-unwatched-ui-b/report/ctest.log) passed Home and Studio navigation. Its remote test verifies the first Confirm finds an unwatched episode without playback and the second Confirm starts that episode.
- The season-level counterpart now uses Kodi's season order and watched/episode counts in pages of at most 50. It leaves the open page and focused item intact until confirmation. Missing counts or an inconsistent page produce an unavailable result. It uses the same two-step remote action. The focused media run checks a match on the second page and the themed season dialog path. [Kodi season response contract](https://kodi.wiki/view/JSON-RPC_API/v13.5#VideoLibrary.GetSeasons)
- [Season media run B](../build/vm-oracle/backlog2-first-unwatched-season-b/report/ctest.log) passed Home/Studio navigation and the Kodi client case covering the new season path, including a first match on page two and refusal when Kodi omits a count. Seven of eight registrations passed. The Kodi client reported 73 passes and nine existing failures. Attempt A caught compile errors on a newer branch commit. The retry fixed duplicate media definitions and kept artwork requests in the existing KodiArtwork controller. Installed verification remains open.

### B01 movie versions and extras

The previous client treated Kodi's movie-set membership as an asset list and attempted to set membership when selecting an edition. Both paths were removed. The client reports unavailability and leaves Kodi untouched. LIB-13 is open. Kodi Omega's public JSON-RPC schema lacks an asset selection method, while Kodi's native movie version manager uses the Kodi video-asset API. [Kodi Omega JSON-RPC methods](https://raw.githubusercontent.com/xbmc/xbmc/Omega/xbmc/interfaces/json-rpc/schema/methods.json), [Kodi Omega video version manager](https://raw.githubusercontent.com/xbmc/xbmc/Omega/xbmc/video/dialogs/GUIDialogVideoManagerVersions.cpp).

For the production slice, verify whether Kodi can expose the native asset list through a supported interface, then add bounded movie-scoped listing and playback to the managed bridge. Keep asset identity scoped to its movie and asset type. Re-resolve membership at activation and reject stale or foreign identities before handing playback to Kodi. Keep asset paths private to Kodi. Wire the chooser into the movie detail surface with declarative presentation, explicit confirmation and return focus. Cover two versions, an extra, an empty list, cross-movie refusal, stale selection, playback confirmation and default-version preservation in VM fixtures.

- [Movie version safety VM run](../build/vm-oracle/backlog2-version-safety-a/report/ctest.log) built successfully. The zero-request version regression passed. Two of three CTest registrations passed. The Kodi client reported 74 passing cases and eight existing failures across playlist reorder, nested rules, stale writes, queue restore, subtitle delay, chapter seek, music settings and PVR group writes. No deployment.

### B06 playlist revisions

The client validates full reorder drafts and expires a rejected write's revision, preserving the loaded smart-playlist draft. The fixtures exercise the actual loaded revision, rejected nested input, a stale edit response and refused retry before reload. [Focused VM run](../build/vm-oracle/backlog2-playlist-revisions-a/report/ctest.log) built successfully and passed those three cases plus the import and bridge registrations. The client finished with 77 passes and five existing failures: queue restore, subtitle delay, chapter seek, music settings and PVR group writes. No deployment. The queue round trip and installed editor parity remain open.

### B05 subtitle timing

The subtitle timing page offers Earlier and Later. The private bridge dispatches only Kodi's two native actions for an owned video player and confirms the direction from Kodi's subtitle-delay label. Missing timing data leaves the other playback options available. [Kodi action definitions](https://raw.githubusercontent.com/xbmc/xbmc/Omega/xbmc/input/actions/ActionTranslator.cpp), [Kodi delay label](https://raw.githubusercontent.com/xbmc/xbmc/Omega/xbmc/guilib/guiinfo/PlayerGUIInfo.cpp).

The [focused VM run](../build/vm-oracle/backlog2-native-subtitle-delay-a/report/ctest.log) built successfully and passed both client subtitle timing cases and the bridge playback suite. Four of five registrations passed. The Kodi client recorded 78 passes with four existing failures: queue restore, chapter seek, music settings and PVR group writes. Installed subtitle playback and presentation verification remain open.

### B05 chapters

The chapter picker now requests the owned video's Kodi chapter inventory on open and confirms selection by rereading Kodi after an exact chapter seek. The managed Kodi overlay uses the demuxer's chapter names and native seek operation. Stock Kodi reports unavailability because its public RPC lacks that inventory. [Kodi player implementation](https://raw.githubusercontent.com/xbmc/xbmc/Omega/xbmc/cores/VideoPlayer/VideoPlayer.cpp).

- [Native source audit](../build/vm-oracle/backlog2-kodi-chapter-source-a/report/kodi-native-source-audit.json) applied the overlay twice to a scratch copy of the authenticated distribution source and verified identical output plus the bounded chapter schema. The native binary has not been built or installed for this change.
- [Guide run A](../build/vm-oracle/backlog2-kodi-chapter-picker-a/report/ctest.log) passed the Python playback registration and identified a duplicate C++ fixture still replying with the previous chapter contract. [Client run B](../build/vm-oracle/backlog2-kodi-chapter-picker-b/report/ctest.log) passed both chapter cases after removing that fixture. The client finished with 79 passes and three existing failures covering queue restore, music settings and PVR group writes. Real chaptered media and bookmarks remain open.

### B09 music playback settings

The Music settings page exposes Kodi's crossfade duration and ReplayGain mode while a managed song is playing. The bridge reads each setting independently, accepts only native supported values and confirms a write by reading it back. Kodi Omega exposes no independent gapless setting. Its audio player prepares eligible next streams for gapless playback when crossfade is inactive. [Kodi settings schema](https://raw.githubusercontent.com/xbmc/xbmc/Omega/system/settings/settings.xml), [Kodi audio player](https://raw.githubusercontent.com/xbmc/xbmc/Omega/xbmc/cores/paplayer/PAPlayer.cpp).

The [focused VM run](../build/vm-oracle/backlog2-kodi-music-settings-a/report/ctest.log) built successfully and passed the Kodi playback bridge registration and the crossfade/ReplayGain client case. Four of five registrations passed. The client reported 80 passes and two existing failures covering queue restore and PVR group writes. Installed music settings navigation and audio transition verification remain open.

### B06 saved Kodi video queue

The saved playlists dialog can name and save the Kodi video queue and explicitly replace the current queue with a saved one. The bridge takes bounded snapshots, writes a playable M3U inside the managed Kodi profile and revalidates the stored library identities before restoring. It verifies order with repeated entries and attempts to restore the previous queue if Kodi refuses the write. [Kodi playlist RPC implementation](https://raw.githubusercontent.com/xbmc/xbmc/Omega/xbmc/interfaces/json-rpc/PlaylistOperations.cpp).

- [Home and Studio navigation run](../build/vm-oracle/backlog2-native-video-queue-a/report/ctest.log) passed both registrations.
- [Queue client and bridge run](../build/vm-oracle/backlog2-native-video-queue-b/report/ctest.log) passed the queue client regression and bridge fixtures that publish a real playlist file and exercise ordered restore and rollback. Kodi client finished at 81 passes with one existing PVR group-write failure. Installed verification against a real Kodi queue, audio queues and queue entry operations remain open.

### B07 Kodi channel groups

Kodi Omega's public JSON-RPC schema has group and channel reads. The proposed add/remove methods do not exist. Isolde now refuses writes at the client and bridge boundaries. The regression verifies zero local socket connections and the bridge verifies zero Kodi RPC calls. [Kodi Omega JSON-RPC methods](https://raw.githubusercontent.com/xbmc/xbmc/Omega/xbmc/interfaces/json-rpc/schema/methods.json).

The in-Isolde editor should use the managed Kodi extension to call the membership operations used by Kodi's own group manager. The Guide opens a skinnable editor for the selected channel. Show existing members and eligible groups, require confirmation, and restore focus to the same channel after Back, save or a reported error. Resolve the channel and destination in Kodi by their current stable identities. Check the native membership support flags and restrict the first implementation to editable local groups. Use Kodi's native persist and invalidation behavior, reread membership before reporting success, and retain the draft with an explicit retry on a rejected write. Verify add, remove, duplicate submission, a read-only group, failure recovery and cold reopen in the VM. Keep all interactions inside Isolde. [Kodi group manager](https://raw.githubusercontent.com/xbmc/xbmc/Omega/xbmc/pvr/dialogs/GUIDialogPVRGroupManager.cpp).

### Repaired branch integration

The [full Isolde-Test run](../build/vm-oracle/backlog2-repair-integration-a/report/ctest.log) built the frozen repaired worktree and passed 69 of 72 registrations. Kodi media client, local bridge, Guide and component contracts passed. Remaining failures were Studio's playlist shelf draft placement test, four Settings Power cases at profile fixture creation, and the appliance restore test calling an absent installer function. No timeouts. The prior audited candidate passed 40 of 72. The failing run did not produce a deployable candidate, and installed two-skin and native managed Kodi verification remain open.

The [next frozen integration run](../build/vm-oracle/backlog2-repair-integration-b/report/ctest.log) passed all 72 registrations and staged its exact application payload. It fixes the packaged Studio playlist label encoding and corrects the Settings profile and appliance-update fixtures. The Settings cases use disposable profile roots and real generated IDs. Their successful policy assertions do not prove UI pointer or D-pad parity. The full rerun was required because the previous full gate failed and the corrected packaged configuration also feeds Studio. See the staged visual result separately.

The staged [Lounge retry](../build/vm-oracle/backlog2-repair-integration-b/visual/lounge/attempt-20261127-070949-224/lounge-output.log) passed the scripted reference journey after accounting for Arctic in the skin picker. The reviewed custom capture shows readable navigation, visible focus and artwork. The runner still marks broader visual review and semantic acceptance pending. Pastel passed the saved-skin round trip and exposed a later navigation mismatch: the Music shortcut sequence activated Spotify. The [TV pages retry](../build/vm-oracle/backlog2-repair-integration-b/visual/pages/attempt-20261127-070744-912/pages-output.log) used local NFO scanning through the managed bridge and verified real Kodi seasons, episodes and local artwork. Its Studio entry landed in Settings under stale positional input. The helper now derives the Edit Home selection from the layout's header-control order. The new route still needs a staged replay. Runtime logs also exposed layout warnings in the Kodi restriction panel and resume dialog. No installed or two-skin acceptance is claimed.

The [third TV pages attempt](../build/vm-oracle/backlog2-repair-integration-b/visual/pages/attempt-20261127-111738-201/pages-output.log) again verified the real Kodi hierarchy and artwork. Screenshot review shows the updated editor route reached a component context instead of the named-page authoring menu. The positional sequence did not apply a named page. The runner verified restoration, and this attempt did not reach playback or dialog acceptance.

The [dialog layout follow-up](../build/vm-oracle/backlog2-dialog-layout-a/report/ctest.log) built and passed both focused navigation registrations. It corrects invalid positioning in Content Restrictions and Resume/Restart. These QML changes follow the 72-test snapshot. Installed visual verification and TV-06 remain open.

### B07 managed Kodi membership editor

The Guide now opens **Edit Kodi group membership** from an imported Kodi TV channel. It lists Kodi's TV groups, checks membership and editability before offering Add or Remove, and carries the observed membership into the write so Kodi can refuse stale edits. Its native method resolves both IDs in Kodi, restricts writes to editable local TV groups, and uses the Kodi group model to persist membership. The bridge rereads before confirming the change. Existing Isolde Guide labels remain available from **Channel groups**.

- [Authenticated source audit](../build/vm-oracle/backlog2-group-membership-source-a/report/kodi-native-source-audit.json) verified the overlay against distribution source.
- [Focused Guide run](../build/vm-oracle/backlog2-channel-group-edit-a/report/ctest.log) passed all five registrations, including the bridge compare-and-set fixture that exercises denied stock access, add, stale refusal and removal.
- [Managed Kodi build receipt](../build/vm-oracle/backlog2-channel-group-native-a/report/kodi-managed-result.json) records compilation and installation of the updated guest-only Kodi dependency. The updated Isolde application has not been deployed. Real PVR add/remove and cold reopen, group lifecycle, and favorites verification remain open.

The [membership confirmation follow-up](../build/vm-oracle/backlog2-channel-group-confirmation-b/report/ctest.log) passed all five focused registrations. Its new client case verifies no write to a read-only group, unchanged presentation while adding, refusal of contradictory Kodi read-back, and successful removal after reloading the observed state. The Guide shows the confirmation in its feedback area. Installed PVR mutation and cold reopen are still open.

### Backlog 2 acceptance gate

The [acceptance gate](../tools/backlog2-acceptance.py) defines 36 required installed scenarios across all 11 cards. The [campaign runner](../tools/test-backlog2.ps1) runs the full VM suite, deploys the passing candidate, executes existing installed workflows, and reports missing coverage per card. The frozen 72-pass snapshot established the earlier CTest baseline. Five local gate tests verify missing-evidence behavior, artifact and candidate matching, JUnit skip handling, installed-release identity, and failure when an otherwise green campaign loses one scenario receipt.

The Guide fixture now asks real Kodi to reject changes to its all-channels and IPTV provider groups, then reads both memberships back. Local bridge regressions also passed for protected group refusal, unrelated group isolation, and a write acknowledgment followed by contradictory read-back. The new installed fixture still needs VM execution. Editable local-group add, remove, and cold reopen remain open. The campaign reports unproven scenarios as failures.

The first Backlog 2 campaign candidate passed all [73 CTest registrations](../build/vm-oracle/backlog2-acceptance-campaign-a/report/ctest.log) and [deployed in Isolde-Test](../build/vm-oracle/backlog2-acceptance-campaign-a/report/deploy-result.json). That candidate predates the expanded episode watch-style and protected group fixtures. Its CTest pass by itself does not close the installed acceptance scenarios.

The [Lounge evidence bundle](../build/vm-oracle/backlog2-acceptance-campaign-a/report/backlog2/F02/lounge/result.json) records the installed Settings skin round trip, scoped reset, and capture review. The review covers focus and legibility on Home and Studio, the reset choices, and the packaged Home after reset.

The installed [Pastel journey](../build/vm-oracle/backlog2-acceptance-campaign-a/visual/pastel/attempt-20261127-123509-728/pastel-output.log) failed waiting for an album request. The framebuffer recorded under App Overflow is the Recently viewed page, and the history-link frame highlights a card instead of the section's See All control. The three D-pad routes were a row too low. The updated helper moves each route up a row and captures the focused Music launcher and resulting page before checking the Kodi request.

The Guide now suppresses the group mutation action at the UI boundary when the selected group is read-only or its capabilities are still unknown. The regression drives Confirm on both a protected and an editable group and verifies Back restores the selected group and the Guide context item. This change follows the 73-pass snapshot.

The [focused card suite](../build/vm-oracle/backlog2-card-tests-b/report/ctest.log) passed 12 registrations covering all 11 product cards and the gate checker. The completion gate now requires all 11 card registrations to appear in the candidate's full CTest report. Music-video browse, artwork and playback regressions exercise Kodi's typed music-video identity. The bridge tests reproduced missing browse and artwork routes and passed after the routes were wired. The installed media scenarios remain open.

The installed playlist playback journey now checks Kodi's paused clock during remote seek preview, after Back cancels, and after Confirm commits. It saves each step's framebuffer and requires the observed seek to match the preview. The VM receipt rejects a playback run that omits those checks.

The channel browse client now excludes locked, hidden and malformed Kodi rows before exposing them to skins. The playback bridge refuses direct tuning until Kodi explicitly confirms both visibility and unlock status. The bridge regression passed locally using false, true and malformed capability values. The Qt browse test and these later product changes require a VM run against their updated snapshot.

The TV-show metadata transport now uses Kodi's `tvshowid` for edits and reloads. The bridge tests reproduced the missing write path, then passed for a confirmed title edit, a contradictory Kodi read-back, and rejection of an unsupported field without sending a Kodi request. The expanded Qt test covers both caller selectors. Installed editing through the themed interface still needs coverage.

The [full campaign candidate](../build/vm-oracle/backlog2-card-campaign-c/report/ctest.log) passed all 84 CTest registrations and [deployed in Isolde-Test](../build/vm-oracle/backlog2-card-campaign-c/report/deploy-result.json). It includes the 11 card registrations and the music-video browse, artwork and playback changes. Later channel visibility and metadata refresh changes are outside that frozen snapshot.

The same candidate passed the installed [Pastel](../build/vm-oracle/backlog2-card-campaign-c/report/backlog2/F02/pastel/result.json) and [Lounge](../build/vm-oracle/backlog2-card-campaign-c/report/backlog2/F02/lounge/result.json) scenarios. Pastel captures show that the corrected D-pad sequence opens App Overflow, the history section, and Music through their intended routes. The fixture observed Kodi album and track requests, and the review verified Games, the themed Guide, and the scoped reset. Lounge review verified the reference rendering, Studio focus, and packaged Home after the scoped reset. F02's remaining scenarios are tracked independently.

The F01 regression now drives both single and ordered actions through the production dispatcher. Both reject an invalid focus origin before emitting a navigation signal and forward the valid origin. The shared guard fixes the bypass in the sequence entry point. This change has not reached a VM test snapshot.
