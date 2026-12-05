# Agents backlog 3 — HDMI inputs and low-latency viewing

Planning companion to the [current Isolde backlog](agent-backlog.md) and [Backlog 2](Agents-backlog-2.md). The IDs and priorities below apply within Backlog 3. T10 retains its accepted scope and evidence, and the current execution queue and 25-task Coding% retain their existing meaning.

## Proposal review

| Proposal area | Current implementation | Improvement to carry forward |
| --- | --- | --- |
| In-Isolde playback and hardware abstraction | Qt Multimedia already previews video in Isolde independently of Kodi. Video and audio adapters are injectable. The production video adapter attaches one capture session to one output. | Reuse the Qt path as the baseline. Give presentation and capture an explicit session contract before introducing another backend. |
| Direct capture and multiple devices | Device and format discovery, manual selection, editable input labels and serial switching already work. Home readiness depends on input 1 being switchable, and all eight routes use one video-device mapping. A capture-only preview is available in Settings. | Make a directly connected capture card launchable from a normal card without serial configuration. Add stable per-input routes and availability so distinct cards can target different receivers. Preserve existing switch routes. |
| Low latency and audio sync | The controller samples switch-to-first-valid-callback time, callback FPS and frame gaps. The current Qt path delegates buffering and presentation. Optional audio input routes to the default output on supported Qt builds. | Measure software stages and frame age before changing buffering. Add an explicit low-latency policy only where it can be enforced, with an honest fallback and observable audio timing. |
| Skin integration | Existing HDMI shortcuts, fallback art, transitions and origin return provide a usable full-screen workflow. The session viewport fixes its fit mode, and its control/status visuals use fixed values. | Make the full-screen surface and dismissible controls Studio-editable. Add an explicitly activated embedded surface using the same route, status and appearance contracts. |
| Recovery, identity and profile safety | The controller exposes frame loss, missing devices, audio errors and serial retry. The viewer confirms the picture after a switch. Capture configuration uses a user-level settings store and a controller shared across profile runtimes. | Keep host endpoints distinct from profile-owned routes and presentation. Invalidate stale callbacks on session and profile changes. Improve restart, reconnect and format-change behavior without treating frame arrival as proof of signal identity. |
| Compatibility and privacy | T10 accepts the virtual capture, audio and serial software boundary. The preview path is local. | Publish tested software capabilities and fallback behavior. Keep diagnostics local and content-free. Record physical capture latency and compatibility through H04. |

Baseline references: [capture workflow and H04](capture.md), [T10 VM acceptance](t10-final-acceptance-2026-12-02.md), [capture controller](../src/media/CaptureController.cpp), [Qt video adapter](../src/media/QtVideoCaptureAdapter.cpp), [Qt audio adapter](../src/media/QtAudioCaptureAdapter.cpp), [capture session UI](../qml/CaptureSessionView.qml), and [profile runtime](../src/main.cpp).

## Implementation sequence

| ID | Priority | Depends on | Deliverable |
| --- | --- | --- | --- |
| H3-01 | P0 | — | Reproducible Qt baseline and stage diagnostics |
| H3-02 | P0 | — | Direct capture and profile-safe route mappings |
| H3-03 | P0 | H3-02 | Session lifecycle, audio routing and recovery |
| H3-04 | P0 | H3-02, H3-03 | Complete full-screen workflow inside the active skin |
| H3-05 | P1 | H3-01, H3-03 | Bounded low-latency and standard playback policies |
| H3-06 | P1 | H3-04 | Live surface on compatible Studio pages |
| H3-07 | P1 | H3-04, H3-05, H3-06 | Installed VM acceptance and H04 handoff |

Start with H3-02's direct-input slice and H3-01's baseline contract. The first usable release slice is **Settings → configure a direct input → place or bind a card → Confirm to watch with audio where supported → Back to the exact card**, including the existing switch path as a regression case.

### H3-01 — Capture a reproducible baseline

- [ ] Define the timestamps and clock domains used for capture arrival, sink delivery, render submission and presentation when observable. Label each stage separately. Keep command-to-first-frame separate from steady-state frame age. Mark unavailable timestamps and GPU counters explicitly.
- [ ] Add bounded, opt-in diagnostics and a repeatable VM run with a timestamped or sequenced virtual source, fixed workload and known frame cadence. Publish median and p95 for observed stages, dropped-frame counts where measurable, frame gaps, CPU use and A/V offset where measurable. Record runtime, backend, negotiated format and compositor. Keep captured content and persistent media buffers out of logs and diagnostics.
- [ ] Verify with an injected delay, counter gaps and a sustained producer/consumer imbalance. Record the existing Qt result as the comparison for H3-05. Treat one refresh interval of additional software delay as a provisional target, with its measured endpoints and conditions stated.

### H3-02 — Model and launch direct and switched inputs

The profile runtime owns the capture controller and its configuration file. Legacy settings serve as a read-only fallback. Per-slot direct mappings override the configured connection type and preserve numbered Home and custom-page bindings. The shared RS-232 route can serve slots without an override. Only one receiver is active at a time.

- [x] Implement and verify the single-device direct transport. Isolde-Test run `backlog3-direct-b` passed 4/4 focused CTest registrations, including the direct launch and profile isolation test with injected adapters. All 20 capture-related JavaScript checks passed on the host. The broader JavaScript run reported eight failures that also reproduce on committed HEAD in game setup, keyboard, collection focus, discovery and App Gallery. Evidence is in the [focused VM report](../build/vm-oracle/backlog3-direct-b/report/ctest.log) and [individual test results](../build/vm-oracle/backlog3-direct-b/report/LastTest.log).
- [x] Implement and verify per-slot receiver mappings and per-card availability. Run `backlog3-receiver-mappings-b` passed 4/4 focused CTest registrations. The capture fixture exercised two receivers, reopen, retry of the active receiver, hot-unplug, staged removal, edits with the shared receiver disconnected, and failed-save rollback. All 21 capture-related JavaScript checks passed. The first VM build exposed a conversion warning in route validation, corrected in `-b`. Installed journeys and real HDMI qualification remain open. [Focused VM report](../build/vm-oracle/backlog3-receiver-mappings-b/report/ctest.log)

- [ ] Define bounded, versioned routes with stable IDs. A direct route selects a discovered endpoint and format. A switched route adds the existing serial transport and switch input. Allow distinct routes to map to distinct receivers, with one active capture session in the first release. Resolve exact persisted identities when available and require explicit remapping when ambiguous or missing.
- [ ] Give Settings a remote-first add, edit, preview, apply and remove flow. Expose per-route availability to existing cards and the generic page renderer. Bind only validated IDs through the existing schema and dispatcher. Keep endpoint paths and commands outside declarative skin data.
- [ ] Store editable mappings and names under the active profile using existing atomic persistence patterns. Preserve legacy switched shortcuts and configuration via a documented compatibility path. Keep existing layouts loadable and leave failed or cancelled migrations and edits intact.
- [ ] Verify direct launch without a serial port, both legacy switch launch paths, two independently addressable virtual receivers, profile isolation, invalid/stale bindings, and write-failure rollback. Confirm direct launch performs zero serial writes.

### H3-03 — Recover video, audio and device resources predictably

- [ ] Track session and endpoint generations across start, stop, profile change, reconnect and format renegotiation. Keep the existing visual confirmation for serial routes. Distinguish waiting for frames, device missing or busy, format unsupported, stalled video and independently failed audio. Make retry idempotent and release resources on exit.
- [ ] Offer auto-association when the backend can identify matching audio, manual input/output selection where supported and explicit silence. Expose actual routing and capability state. Use Qt audio first and scope further Linux plumbing to measured or demonstrated gaps. Define a bounded renegotiation/restart policy and show the unavailable state when no valid format can be reopened.
- [ ] Verify disconnect/reconnect, unsupported format changes, stale frames, audio-only failures, device sharing, a switch timeout followed by retry, profile teardown, and reentry after a failed start. Use production-boundary virtual sources and retain the existing adapter tests for failures the virtual device cannot induce.

### H3-04 — Make full-screen viewing follow the active skin

- [ ] Reuse the existing full-screen session and Studio appearance model for video fit/crop, fallback art, labels, typography, spacing, focus, panel opacity, corners and transitions. Give users remote-accessible volume, mute, input selection and status controls. Provide a completely dismissible overlay and a stable remote action to recall it. Keep retry and Settings reachable during signal loss.
- [ ] Verify two contrasting skin compositions, both Home references through the generic renderer, exact origin restoration from Home and a custom page, accessible focus and TV-distance readability, reduced motion, and preview/cancel without writes. Verify the dismissed overlay leaves the video unobstructed.

### H3-05 — Prove the playback policies before selecting a fast path

- [ ] Compare the tuned Qt path with the H3-01 baseline. Offer per-input Standard and Low latency only when the selected backend can apply the policy. Standard uses bounded pacing and prioritizes stable synchronization. Low latency must bound pending work and favor the newest independently usable image. For inter-frame formats, preserve decode dependencies and drop only where safe. Define effective-policy and fallback reporting.
- [ ] Evaluate a Linux V4L2 fast path if Qt lacks the required queue control or shows a measurable bottleneck. Start with a single supported format and a bounded upload fallback. Add DMA-BUF import only where supported and justified by measurements. Keep any specialized PCIe, M.2, native or vendor path behind the adapter contract and schedule it only when the support case and verification boundary are documented.
- [ ] Verify queue bounds under overload, recovery after transient stalls, stable frame age during sustained playback, responsiveness while menus are open, and fallback on import/negotiation failure. Compare enabled policies under the same VM workload. Report missing presentation timing explicitly.

### H3-06 — Embed one live input through Studio

- [ ] Add a generic video surface component and validated input binding for compatible pages. Expose fit/crop, sizing, artwork, label and focus via shared controls. Keep a static fallback by default. Start capture on explicit activation. Share the active session when entering full-screen from the embedded surface, then restore its focus and release capture when the user exits the active viewing context.
- [ ] Verify remote and pointer authoring save equivalent data, embedded/full-screen handoff, two skin layouts, signal-loss fallback, leaving the page, switching profiles and returning to the prior card. Test resource contention with a second input card and document simultaneous rendering as a separate expansion.

### H3-07 — Close the installed software boundary and prepare physical qualification

- [ ] Record a Linux software support matrix covering backend and runtime, format, audio routing, effective playback policy and fallback. Include cold offline launch, both route types, custom skin navigation, loss/retry, old-layout compatibility and profile teardown in an installed Isolde-Test journey. Use virtual video/audio and serial boundaries, and review captures for focus, readability and unobstructed video.
- [ ] Use the [VM oracle](vm-oracle.md) and [execution test ladder](backlog-execution.md). Run focused checks after meaningful batches and use one applicable full CTest pass at closure. Attach candidate identity, logs, traces, captures and every bug found. Apply the [VM software completion rules](vm-software-completion.md) to the software gate.
- [ ] Extend the existing [H04 physical procedure](capture.md) with direct-HDMI versus Isolde measurements using the same source, display, resolution and refresh rate. Report median and p95 end-to-end delay, frame drops, A/V offset, resource use and stability, with the complete device and display chain and measurement method. Record outcomes separately for tested hardware and modes. Protected sources may be unavailable, and receiver/display features and passthrough claims require their own measured qualification.
