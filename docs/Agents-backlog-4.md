# Agents backlog 4 — Casting and parent-managed profiles

Planning companion to the [current Isolde backlog](agent-backlog.md) and [Backlog 3](Agents-backlog-3.md). This backlog has its own priorities and acceptance evidence.

## Phone-to-TV casting

Start something on a phone, select Isolde as the playback destination, and watch it on the TV. The phone and TV remote can both control the same playback session. Stopping the cast returns the TV to the page and selection it came from.

Isolde already provides [TV view and a phone remote](local-cast.md). TV view sends the Isolde display and audio to another browser, and Phone remote controls a session already running on Isolde. Backlog 4 adds the opposite direction: the phone initiates media playback on Isolde.

## Implementation sequence

| ID | Priority | Depends on | Deliverable |
| --- | --- | --- | --- |
| H4-01 | P0 | — | Select an interoperable sender and receiver path and document the first supported device and media matrix |
| H4-02 | P0 | H4-01 | Discover or pair with Isolde and start a supported item from the phone |
| H4-03 | P0 | H4-02 | Shared playback controls, session ownership, and exact TV focus return |
| H4-04 | P0 | H4-02, H4-03 | Installed VM verification, clear error recovery, and compatibility notes |
| H4-05 | P0 | — | Parent-authorized editing of another profile’s pages, playlists, channels, and sources |
| H4-06 | P0 | H4-05 | Keep or copy layouts and apply a simple Kodi-based maturity filter |
| H4-07 | P0 | H4-05, H4-06 | Enforce child permissions at playback and settings boundaries, then verify the installed family workflow |

### H4-01 — Define the supported casting path

- [ ] Evaluate documented sender and receiver options for Android and iOS. Select an initial standards-based route or an Isolde-controlled phone interface based on demonstrated interoperability. Record the exact sender, discovery or pairing method, media source, and supported media types.
- [ ] Keep Google Cast, AirPlay, and commercial streaming-app compatibility as separately proven capabilities. A dedicated Isolde sender satisfies the first milestone only if someone can select an item and start it on the TV from the phone.

### H4-02 — Start playback from the phone

- [ ] Add an optional receiver, off by default. Show how to find or pair with this Isolde box from a phone. Keep access local and profile-scoped, with a way to disconnect or revoke a sender from the TV.
- [ ] Start playback for one documented supported media source through Isolde’s existing playback boundary. Give clear feedback when the TV is busy, the media is unavailable or unsupported, or the phone loses its connection. Confirm replacement before interrupting active playback.

### H4-03 — Own the cast session

- [ ] Keep play, pause, seek where supported, and stop synchronized between the phone and TV remote. Show the active item and sender on the TV. Give the TV remote a reliable way to stop casting and return to the exact prior focus.
- [ ] Define what happens on phone disconnect, reconnect, profile switch, and receiver shutdown. Reject stale or unpaired commands and release the session and its resources on exit.

### H4-04 — Verify and document

- [ ] Run an installed Isolde-Test journey with a supported sender and media fixture. Exercise pairing, start, control from both ends, occupied-TV confirmation, stop, and exact focus return. Preserve profile data and existing TV view and Phone remote behavior.
- [ ] Cover disabled receiver, unpaired sender, unsupported media, network loss, reconnect, profile switch, and retry. Record a supported sender and media matrix with VM evidence. Keep work that requires particular phone models, provider certification, DRM, or paid accounts outside the initial software acceptance scope.

## Parent-managed child profiles

A parent can configure a child’s Home, named pages, playlists, and channels from the parent’s own profile. A child can use the resulting layout and approved content without access to the setup tools. Parents can keep an existing layout or start from a copy of another profile’s layout, then set one maturity limit to filter what its shelves and destinations show.

The [current profile controls](../qml/ProfileSettingsView.qml) cover editing, installs, and destination restrictions. Extend them with explicit parent authorization and child-mode enforcement. Kodi remains authoritative for media metadata, playlists, and playback.

### H4-05 — Manage a child profile from the parent profile

- [ ] Add a remote-first, PIN-protected management flow. From their own profile, a parent selects a child profile and edits its Home, named pages, playlists, channels, and approved apps or sources. Show the target profile throughout preview and Apply. Keep the active profile unchanged and limit reads and atomic writes to the authorized target.
- [ ] Let the parent create or change a child profile, preserve its current layout, or copy a layout from another profile. Copy layout design and bindings through validated imports. Resolve playlists, channels, and destinations against the child’s allowed sources without copying credentials, watch history, or private media access.
- [ ] Require parent authorization to enter an unrestricted profile, change restrictions, or open an editing or management route. Keep everyday child playback, navigation, and approved content available.

### H4-06 — Keep the layout and filter by content rating

- [ ] Add a single maturity-limit setting for the child profile. Use Kodi’s content classification metadata. Verify fields for movies, shows, and episodes, and define the supported rating systems and rules for conflicting or missing classifications. Treat unrated or unrecognized content as blocked by default unless the parent explicitly approves it.
- [ ] Apply the filter to what appears inside existing shelves and pages without rewriting the layout. Cover search, Continue Watching, collections, playlists, episode lists, and Guide entries where ratings exist. Provide a useful empty state when everything is filtered. For unrated channels or sources, use explicit parent approval.

### H4-07 — Enforce restrictions and prove the family workflow

- [ ] Validate restrictions again when launching or resuming content. Cover direct links, saved shortcuts, autoplay, queue advancement, alternate pages, and casting when available. Require parent authorization for editing, installs, account or profile switching, and any route into unrestricted source or player controls. Treat external apps as unapproved unless a parent explicitly enables them. Document which restrictions those apps enforce themselves.
- [ ] In Isolde-Test, use two isolated profiles and Kodi fixtures with allowed, restricted, and unrated titles. From the parent profile, reuse a layout, set the rating limit, configure a playlist and channel, apply, and reopen. Verify the child sees the same page structure, can play approved content, and cannot reach the editor or play restricted content through any tested route. Verify that cancel, failed saves, profile switching, and reboots preserve the intended policy and leave the parent’s layout and media state intact.
