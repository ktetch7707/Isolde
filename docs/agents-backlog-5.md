# Agents backlog 5 — Build any TV interface in Skin Studio

Planning companion to the [current Isolde backlog](agent-backlog.md), [Backlog 4](Agents-backlog-4.md), and the [Studio builder specification](studio-builder.md).

## Goal

A first-time user can pick a layout and colors, try the interface, and save it. Later, that same user can move one button, change the links in a sidebar, or add a shelf. A more experienced user can build a complete smart TV hub or streaming interface from a blank page. Every path produces the same editable design.

Use major TV hubs and streaming services as references for interaction patterns and visual hierarchy. Build original reference designs with lawful demo assets. Provider capabilities, account access, and content availability continue to come from their supported adapters.

## Where Studio falls short

- **Quick setup is fragmented.** Studio has starters, reusable components, shared color schemes, live previews, and version history. Choosing a layout and palette still requires separate workflows.
- **Authors cannot easily predict remote behavior.** Spatial focus works across many layouts, but the Music fixes showed how an empty shelf, a late-mounted component, or playback return can break an otherwise convincing design.
- **Appearance is ahead of composition.** Studio can draw the parts of a streaming interface. It needs easier ways to connect a highlighted shelf item to a featured panel, open a reusable detail view for that item, and apply actions to the current selection.
- **Visible controls still live partly in shell layouts.** The movable, editable Page menu is the model for exposing headers, filter strips, and other navigation surfaces as components while keeping routing, playback, and recovery in the shell.

## Quick setup and the path into editing

1. **Choose a layout.** Ship eight starters. Begin with a shortcut grid, a sidebar library, a top-tab streaming hub, and cinematic shelves. Add a live TV dashboard, compact launcher, music dashboard, and games dashboard after the first four pass. Preview each with representative sample content, long labels, and clear focus.
2. **Choose colors.** Offer named palettes and four swatches labelled **Background**, **Cards**, **Text**, and **Accent**. Derive supporting text, borders, selected fills, and a legible focus ring from those roles. Studio already supports five shared color roles. Keep **Highlight** available in advanced editing for users who want separate accent and focus colors. Preview results across more than one page of the selected layout.
3. **Try and apply.** Use the real renderer and D-pad routing in preview. Show focus, scroll, overlays, and empty states. Apply the layout and palette together as one undoable, profile-local change. Back cancels the draft.
4. **Edit one thing later.** Open Studio from the focused component via **Menu → Edit this page**. Put Move, Resize, Appearance, and Action within reach as applicable. Retain the component’s identity when it moves, and preserve saved placement and deliberate color overrides when the shared palette changes.

## Implementation sequence

### H5-01 — Quick setup and first edit

#### H5-01.01 — Starter picker

- [ ] **P0** · Depends on none
- **Work** — Show the first four starters with representative content and focus in the real renderer.
- **Done when** — An agent can compare and select all four starters with D-pad and Back, with no profile changes before Apply.

#### H5-01.02 — Four-color palette

- [ ] **P0** · Depends on H5-01.01
- **Work** — Offer named palettes, four editable swatches, linked supporting colors, and advanced Highlight.
- **Done when** — Changing each swatch previews across multiple pages and keeps text and focus legible.

#### H5-01.03 — Try and apply setup

- [ ] **P0** · Depends on H5-01.02
- **Work** — Preview remote navigation and save layout and palette as one profile-local version.
- **Done when** — Back cancels the preview; Apply, undo, and reopen reproduce the expected design on a clean VM.

#### H5-01.04 — Edit the focused component

- [ ] **P0** · Depends on H5-01.03
- **Work** — Open Studio on the focused item with Move, Resize, Appearance, and Action as applicable.
- **Done when** — Using a remote, move one button, undo, and verify that changing the shared palette later retains placement and deliberate color overrides.

### H5-02 — Remote navigation

#### H5-02.01 — Shared focus contract

- [ ] **P0** · Depends on none
- **Work** — Define how components enter, consume, and release focus, including scrolling, empty states, nested groups, overlays, and playback return.
- **Done when** — Remote test cases cover each boundary and restore the exact initiating item after dismissal or playback when it still exists.

#### H5-02.02 — Test navigation mode

- [ ] **P0** · Depends on H5-02.01
- **Work** — Show D-pad destinations and flag unreachable controls in Studio.
- **Done when** — Authors can inspect every direction and locate an intentionally unreachable control before applying.

#### H5-02.03 — Directional overrides

- [ ] **P0** · Depends on H5-02.02
- **Work** — Add optional Studio-authored focus targets with validated identities and safe fallback.
- **Done when** — An unusual layout follows an override; deleting its target restores normal spatial navigation and access to recovery.

### H5-03 — Component composition

#### H5-03.01 — Shared item bindings and actions

- [ ] **P1** · Depends on H5-02.01
- **Work** — Expose typed bindings for focused item, selected item, active destination, and filters through the existing renderer and dispatcher.
- **Done when** — A feature panel follows a shelf, a details panel gets the selected item, and an invalid reference reports a Studio error.

#### H5-03.02 — Component implementation and integration

- [ ] **P1** · Depends on H5-03.01
- **Work** — Complete the component cards below and integrate them into two starter journeys.
- **Done when** — Studio can author a streaming browse-to-play flow and a device hub app/input flow using the same renderer and navigation engine.

### H5-04 — Shared visual states

#### H5-04.01 — State schema, rendering, and preview

- [ ] **P1** · Depends on H5-02.01, H5-03.01
- **Work** — Add shared state composition, styling, and Studio previews while preserving the existing six states.
- **Done when** — The preview and runtime agree for focused-and-selected and refreshing-with-content, including accessible labels and reduced motion.

#### H5-04.02 — Component state adoption

- [ ] **P1** · Depends on H5-04.01
- **Work** — Implement the visual-state cards below and connect each to production results.
- **Done when** — Representative components show the correct state transitions while keeping remote focus visible.

### H5-05 — Starter catalog and reference builds

#### H5-05.01 — Complete the eight starters

- [ ] **P1** · Depends on H5-01.03, H5-03.02, H5-04.02
- **Work** — Add the live TV, compact launcher, music, and games starters.
- **Done when** — All eight starters can be tried, recolored, rearranged, saved, and reopened.

#### H5-05.02 — Review builds authored from blank

- [ ] **P1** · Depends on H5-05.01
- **Work** — Run the reference cards below on clean installed VMs and record authoring gaps.
- **Done when** — Every reference has visual, input, and persistence evidence; each hand edit, code change, or workaround becomes a backlog item.



## Component backlog

Extend the current component when its data and interactions already match. Add a standalone component when authors need to place and reuse that surface independently.

### H5-C01 — Page menu and tabs

- [ ] **P0** · Depends on H5-02.01
- **Work** — Extend Page menu. Reuse its ordered page links, row/column placement, and entry styles. Add in-page section targets, a tab presentation, an optional back entry, and explicit edge behavior.
- **Done when** — Author a row and a column with selected page and section links, then verify remote movement and exit at their edges.

### H5-C02 — Header and action bar

- [ ] **P0** · Depends on H5-02.01
- **Work** — Add a placeable component. Arrange title, back, search, settings, and authored actions. Support top, bottom, and side placement, with layout-appropriate overflow. Reuse existing configurable header actions and retain a recovery route.
- **Done when** — Place the same bar at two edges, invoke an authored action by remote, and verify overflow and recovery.

### H5-C03 — Filter and sort bar

- [ ] **P0** · Depends on H5-03.01
- **Work** — Add a placeable component. Bind tabs, a cycle button, or chips to a shelf or group of shelves. Support single selection, optional multi-select, sorting, clearing, and combined filters where the provider supports them.
- **Done when** — Apply and clear a shared filter across two compatible shelves without losing focus.

### H5-C04 — Featured panel

- [ ] **P0** · Depends on H5-03.01
- **Work** — Extend the existing featured shelf presentation. Place artwork, title, summary, metadata, and calls to action independently. Bind the panel to a fixed item, a query, or a named shelf’s focused item. Respect motion preferences.
- **Done when** — Move across shelf items and verify the panel updates artwork, metadata, and action target to the focused item.

### H5-C05 — Media details panel

- [ ] **P0** · Depends on H5-03.01, H5-C06
- **Work** — Extend Page panel with typed item context. Open one reusable layout for a movie, episode, album, playlist, or game. Surface relevant metadata and actions such as Play, Resume, and Add to queue when available. Support nested views such as seasons and episodes.
- **Done when** — Open one details design for two different items and verify item-specific actions and focus restoration on Back.

### H5-C06 — Dialog and drawer

- [ ] **P0** · Depends on H5-02.01
- **Work** — Add placeable overlay containers. Open from an authored action, keep focus inside while open, and restore the invoking component and item on dismissal. Cover confirmation, options, and contextual details.
- **Done when** — Open a confirmation and a context drawer, verify focus containment, and return to the invoking item.

### H5-C07 — Search box and results

- [ ] **P1** · Depends on H5-03.01
- **Work** — Expose the existing search surface as placeable parts. Bind query text to a results list or grid, with source filters, keyboard return, empty results, and retry.
- **Done when** — Search from a custom page, return from the keyboard to results, and exercise zero results and retry.

### H5-C08 — Media shelf and cards

- [ ] **P1** · Depends on H5-03.01
- **Work** — Extend the existing media components. Add dense lists, poster grids, landscape rows, and mixed featured layouts through shared presentation controls. Expose stable item bindings, progress, availability, and item actions across supported providers.
- **Done when** — Switch layout between list and grid and verify that the same item identity, action, and progress survive.

### H5-C09 — Playback bar and queue controls

- [ ] **P1** · Depends on H5-C08
- **Work** — Extend the current Music components. Reuse playback controls, progress, and queue selection across layouts. Expose Shuffle and Repeat for eligible audio queues, with playback return to the initiating item.
- **Done when** — Start playback from a queue row, exercise eligible playback modes, and return to that row.

### H5-C10 — Device and quick settings controls

- [ ] **P1** · Depends on H5-C02, H5-C06
- **Work** — Expose existing capabilities as components. Provide reusable inputs, device status, volume or audio controls, and profile shortcuts. Support optional drawers and visible confirmation or errors from the owning adapter.
- **Done when** — Switch an available fixture input and confirm the adapter’s actual status or error in the authored UI.

### H5-C11 — Adaptive container

- [ ] **P1** · Depends on H5-02.01
- **Work** — Extend the shared layout model. Choose row, column, grid, or stack at authored size thresholds. Control alignment, wrapping, overflow, scrolling, and visibility with matching editor and runtime behavior.
- **Done when** — Cross a configured size threshold and verify the preview and live page use the same layout and reachable controls.

### H5-C12 — Status, badge, and progress indicators

- [ ] **P2** · Depends on H5-04.01
- **Work** — Add shared presentation elements. Attach an indicator to a card or place it independently. Use consistent styling for progress, active input, availability, and other provider-confirmed status.
- **Done when** — Show provider-confirmed progress and active status both on a card and in an independently placed indicator.



### Behavior shared by these components

Use stable IDs for bindings such as **focused item**, **selected item**, **active destination**, and **applied filters**. Keep actions typed, validated, and scoped to the current page or profile as appropriate. Author focus targets and component bindings in Studio, with visible errors for broken references. Use the existing action dispatcher and provider adapters for navigation, playback, and device operations.

## Visual-state backlog

The current shared presentation schema already supports **Normal, Focused, Selected, Pressed, Disabled, and Unavailable**. Keep those six. Several components already display loading, playback, or error information locally. The work below makes those conditions available as shared rendering and editing contracts where they apply.

### H5-S01 — Active / current

- [ ] **P0** · Depends on H5-04.01
- **Work** — Apply to page links, tabs, inputs, queue rows. Show the open page, active input, or current item independently of D-pad focus and selection.
- **Done when** — Studio previews the state and the installed component renders it in the matching fixture without losing visible focus.

### H5-S02 — Loading

- [ ] **P0** · Depends on H5-04.01
- **Work** — Apply to shelves, search results, details, featured panels. Show a bounded placeholder for initial loading. During refresh, retain existing items and focus when possible.
- **Done when** — Studio previews the state and the installed component renders it in the matching fixture without losing visible focus.

### H5-S03 — Empty / no results

- [ ] **P0** · Depends on H5-04.01
- **Work** — Apply to shelves, search, collections, menus. Distinguish an empty library from a filter with no matches. Offer a relevant recovery action such as Clear filters or Add content.
- **Done when** — Studio previews the state and the installed component renders it in the matching fixture without losing visible focus.

### H5-S04 — Error / retrying

- [ ] **P0** · Depends on H5-04.01
- **Work** — Apply to provider surfaces and actions. Show concise failure feedback with a focusable Retry action when supported. Keep the retry visibly pending and retain context.
- **Done when** — Studio previews the state and the installed component renders it in the matching fixture without losing visible focus.

### H5-S05 — Open / expanded

- [ ] **P0** · Depends on H5-04.01
- **Work** — Apply to drawers, dialogs, menus, folders, accordions. Show which trigger owns the open surface. Apply strong focus to the active surface and restore focus to the trigger on close.
- **Done when** — Studio previews the state and the installed component renders it in the matching fixture without losing visible focus.

### H5-S06 — Pending / succeeded

- [ ] **P1** · Depends on H5-04.01
- **Work** — Apply to buttons, forms, installs, imports, device controls. Indicate that an operation is underway, prevent accidental duplicate activation, and confirm success using the result reported by the adapter.
- **Done when** — Studio previews the state and the installed component renders it in the matching fixture without losing visible focus.

### H5-S07 — Playing / paused / buffering / ended

- [ ] **P1** · Depends on H5-04.01
- **Work** — Apply to now playing, media cards, queue rows, transport. Show actual player state, including which item owns playback. Keep independent progress and position indicators.
- **Done when** — Studio previews the state and the installed component renders it in the matching fixture without losing visible focus.

### H5-S08 — In progress / completed

- [ ] **P1** · Depends on H5-04.01
- **Work** — Apply to media cards and resume shelves. Show watched, partially watched, or completed state from the provider. Distinguish resume progress from live playback.
- **Done when** — Studio previews the state and the installed component renders it in the matching fixture without losing visible focus.

### H5-S09 — Checked / indeterminate

- [ ] **P1** · Depends on H5-04.01
- **Work** — Apply to toggles, filters, multi-select controls. Provide persistent on, off, and mixed indicators with readable labels and accessible state.
- **Done when** — Studio previews the state and the installed component renders it in the matching fixture without losing visible focus.

### H5-S10 — Offline / stale

- [ ] **P1** · Depends on H5-04.01
- **Work** — Apply to provider-backed shelves, device panels, search. Distinguish usable cached content from unavailable live actions, with an explanation when reconnecting or refreshing is possible.
- **Done when** — Studio previews the state and the installed component renders it in the matching fixture without losing visible focus.

### H5-S11 — Hovered

- [ ] **P2** · Depends on H5-04.01
- **Work** — Apply to pointer-capable cards and controls. Give pointer feedback while keeping the remote focus target visually distinct.
- **Done when** — Studio previews the state and the installed component renders it in the matching fixture without losing visible focus.



Keep focus, interaction, data, and playback states composable. For example, a focused queue row may also be current and paused. Retain a visible focus outline, encode persistent state with a fill, badge, or icon, and pair meaning with text or an accessibility label. Studio should preview applicable single and combined states. Respect reduced motion, bound per-state appearance overrides, and give older layouts safe defaults.

## Reference builds and completion

### H5-R01 — Smart TV hub

- [ ] **P1** · Depends on H5-05.01
- **Work** — Author this reference from a blank page in Studio.
- **Done when** — Navigate between apps and inputs, open quick controls, and return to the originating tile.

### H5-R02 — Streaming browse and playback

- [ ] **P1** · Depends on H5-05.01
- **Work** — Author this reference from a blank page in Studio.
- **Done when** — Bind a featured panel to a shelf, open details for the selected title, resume playback, and return to the same item and scroll position.

### H5-R03 — Live TV

- [ ] **P1** · Depends on H5-05.01
- **Work** — Author this reference from a blank page in Studio.
- **Done when** — Place a guide, change the channel view, open programme details, and recover from a fixture-backed source outage.

### H5-R04 — Music

- [ ] **P1** · Depends on H5-05.01
- **Work** — Author this reference from a blank page in Studio.
- **Done when** — Browse albums, tracks, charts, and playlists. Play a selected chart track, use the native queue, and preserve focus on return.

### H5-R05 — Games

- [ ] **P1** · Depends on H5-05.01
- **Work** — Author this reference from a blank page in Studio.
- **Done when** — Browse and filter the catalog, open a game’s details or editions, and launch and return from a supported local fixture.



Have a separate agent build and review these on installed clean VMs using representative data and the normal Studio entry points. Capture UI and input evidence, record accidental activations and lost focus, and verify save, undo, reload, and profile isolation. Preserve the standing Arctic/default and Pastel visual reference and reset checks from the Studio specification. A starter passes only when its layout and interaction are both verified through the shared renderer.
