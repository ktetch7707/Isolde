# AGENTS — Isolde coding agent entrypoint

> Persistent instruction. Do not delete.

## S1 / 100% is VM-proven software confidence — latest user authority

Latest scope and sequencing revision: **T13 and T31 are excluded from project requirements and Coding%**. The project Coding% averages the remaining 25 tasks; begin the testing-agent campaign only after that average reaches 100%, and report every bug found. Coding readiness is separate from VM acceptance. The current backlog supersedes older conflicting T13/T31 and task-count statements.

`docs/vm-software-completion.md` supersedes every conflicting acceptance requirement here and in linked task/design plans. 100% means reasonable belief the declared software is done, based entirely on automated/installed clean-VM evidence and agent review. Redesign every non-VM gate using that document: no physical equipment, actual-computer model, uncoached representative, user approval, unavailable paid account/entitlement/region or target-only runtime/performance requirement may block a T-task or its percentage. Use production-boundary fixtures, virtual devices, agent task walkthroughs and explicit supported matrices; never disguise known missing software or defects as external limits. H01–H05 and service/usability checks are a separate user-owned post-100% handoff, not prerequisites. S1 does not require the user to run a formal release-qualification campaign. Do not ask again to waive superseded gates.

## Autonomous backlog execution — 2026-10-29

When the user says “go”, “continue”, or “work on the backlog”, follow `docs/backlog-execution.md` and resume the current checkpoint in `docs/execution-queue.md`. They define work-item selection, the focused/integration/runtime/acceptance testing ladder, failure diagnosis, evidence reuse and handoff. Read the backlog's current sections and selected task, not all historical records. The existing authorized T11 closure is the current exception; afterward return to Studio priority. Do not ask for routine next-step confirmation. Do not silently skip blocked acceptance or start an unrelated track.

User revision (2026-10-29): “get this actually done” means persist through the selected task, not stop at each execution gate. Use focused checks after meaningful batches; default to one full CTest run at task closure, reusing existing applicable passes. A new candidate, small fix, commit, queue row or screenshot is not a reason for another full run. Repeat only for a demonstrated full-suite failure or a material cross-cutting change, with the reason recorded before launching. Documentation/harness-only changes require no application full run. Queue gates organize evidence; they are not permission requests or mandatory turn boundaries. Required final acceptance remains honest; T31 still tests one frozen final candidate. These rules supersede older per-slice/integration test-frequency wording below and in linked plans.

Progress revision: `docs/progress-milestones.md` defines independently creditable evidence milestones under each original Scope group's fixed weight. Credit a completed narrow milestone immediately; final feature/installed/soak/user acceptance remains separate and cannot erase unrelated earned credit. Before working on an unsplit broad group, split its outcomes under the same weight and reconcile existing evidence first. Run `tools/backlog-progress.ps1` to update task/Overall percentages. This supersedes simple checked-parent-box arithmetic; no additional full tests solely for accounting.

## Machine boundary — standing user preference (2026-10-21)

User revision (2026-12-03): After successfully testing Isolde application changes on Isolde-Test, deploy the latest passing build as the VM's normal running app and verify startup so the user can test it too. Use `tools/vm-test.ps1 Deploy -RunId <id>` for a staged passing payload or `-ManualTest` for a passing focused run covering the candidate. This is standing authorization for Isolde-Test. A failed build or suite still blocks deployment.

User revision (2026-11-07): routine `tools/vm-test.ps1 Test` automatically performs safe guest cleanup during low-space preflight. Use this single call; do not precede ordinary tests with separate Status/Configure cleanup calls. The runner verifies its self-tests and source-backup receipts, retains evidence/current and pinned candidates, and records reclaimed space. Cleanup targets 3 GiB; testing still requires 2 GiB. Never clean the host or suppress unsafe-path/checksum failures. Collect independent CTest failures in one bounded run; diagnose the batch before retrying. A failed build or suite blocks deployment.

The **Isolde-Test VM exists solely to test Isolde**. Necessary cleanup, build/test setup, test data and service changes **inside that guest** are authorized without repeated permission requests. Manage obsolete guest build artifacts proactively when space blocks work; preserve useful evidence and current acceptance data where practical. Verify resolved paths belong to the guest before destructive operations; never follow a shared-folder/mount path into the host. Continue using the bounded VM runner and recording what changed. This permission does not make a failed test a pass or waive verification.

The **Windows host is the user's personal machine and contains valuable data**. Limit host writes to the authorized Isolde workspace and explicitly requested artifact outputs. Do not clean unrelated host files, install host toolchains, change host services/settings/security/networking, or touch personal account data. Guest maintenance permission never authorizes host maintenance. Repository edits, Git operations and task evidence within the workspace remain authorized.

1. On session start, read `docs/agent-backlog.md` — it is the single source of truth for sequencing and percent completion.
Before VM actions, read `docs/vm-oracle.md`. Use `tools/vm-test.ps1` for Test/Visual/Deploy/Status/Cancel/Recover; do not hand-roll SSH/build/capture loops. Finish an edit batch before testing, reuse the incremental Linux cache, and collect independent failures. Continue visual cases only after verified restoration of the previous case; stop on failed prerequisites or unsafe restoration. Poll an existing tool session rather than starting another build; never interrupt a healthy build for optional polish. Explicit user-requested architecture/planning/testing reviews may inspect relevant plans and evidence without implementing the next feature. Preserve unrelated working-tree changes.

2. Follow the execution-priority table in `docs/agent-backlog.md`: core Skin Studio T15-T24 first, related shell fixes next, then remaining work. Task IDs are stable identifiers, not priority. Select the first unfinished ACTIVE row with completed Depends tasks; exclude struck/superseded tasks and report blockers rather than silently switching features. A planning-only request does not authorize application implementation.
3. Within a task, read ONLY its `Entry docs` + `Entry files`. Do not re-read the entire codebase or all planning docs.
4. Implement its `Scope` to satisfy its `Done when` gate, preserving standing gates (both visual fixtures, profile isolation, atomic save/rollback, Kodi media ownership, offline Generator Test).
5. Before finishing, run its `Verify` commands/tests and update `docs/agent-backlog.md`: check off sub-boxes, recompute that task's `%`, recompute `Overall %`.
6. Never mark acceptance `100%` without evidence paths (test logs, fixture screenshots, `/tmp/...` evidence). `100% x 25 ACTIVE software tasks = S1 software acceptance`; T02, T06–T08, T13 and T31 are excluded. Coding% is separate and triggers the testing-agent handoff when all in-scope tasks are coding-complete. T30 owns Games. H01–H05 are user-owned post-100% checks outside software acceptance; label virtual evidence honestly.
7. Sequencing authority: `docs/implementation-order.md`. Requirements: `docs/unified-master-plan.txt`, `docs/studio-builder.md`, `docs/master-roadmap.md`.
8. Core thesis — configurability + UI. Everything is configurable; nothing requires configuration. The default must be polished and TV-ready, and every tab, shelf, widget, color, density, and navigation choice must be rearrangeable via validated data. Layout is data, never executable QML/JS/shell. A theme/skin is declarative data, never code.
9. Configurability commands (must obey):
   - NEVER hard-code a layout, destination, tab, color, or category into QML/C++. Add it as validated schema + editor control + default preset value.
   - NEVER special-case `tests/visual/home-reference` or `home-pastel-reference` — both must pass from the same generic renderer.
   - Use component-based v2 layouts throughout. Save atomically. Invalid or obsolete layouts fall back to packaged defaults without rewriting the file at startup.
   - Every new visual component MUST expose its presentation choices through the shared appearance/composition model (size, art source/crop, labels, opacity, corners, focus, spacing). No scattered fixed values.
   - Validate at the boundary: `ComponentSchema` for data, `ActionDispatcher` for execution. Reject unknown versions/types, unsafe IDs/paths, overflow/collision, non-managed artwork. Surface failures via `errorString()` with atomic rollback.
   - Bound everything: layout 4 MiB / 1024 components / 128 categories; pages 64/profile; grid 4-16 x 3-10; artwork type/size limits. Warn and refuse invalid, never clamp silently or overwrite placement.
10. UI commands (remote-first TV product):
    - Every workflow MUST complete with D-pad + Confirm + Back + Menu/Search only. Desktop drag/inspector/zoom must produce byte-identical layout data to remote editing.
    - Focus MUST always be visible, restorable, and never stranded: restore exact component/tab origin after launch/playback/dialog; Up from first row reaches Settings/Edit Home; empty Home still reaches recovery; preview/cancel writes nothing.
    - TV-distance legibility: readable type, contrast, safe-area margins, no obscured field, no autoplay/ads/feeds in default. Reduced-motion and contrast options respected.
    - Editor UX: selected item, operation, edit mode, preview vs applied state, and consequences of remove must always be unambiguous. User UX revision (2026-10-20): Move previews validated neighbor reflow; Confirm accepts one complete draft transaction and Back restores all affected items. Use explicit alternatives/dialogs for invalid or ambiguous targets, never silent overwrite or routine-dialog interruption. Context is Move/Edit component/Duplicate/Delete; size belongs inside Edit component. Follow `docs/design/page-studio/usability-audit-2026-10-20.md`; named swatches and a remote-operable color wheel replace hex-first selection.
11. Engineering best practices (must obey):
    - Small vertical slices: remote input → data → visible result → error/retry → focus restored → test. One task at a time, ranked backlog priority, never task-number order.
    - Profile isolation: edits affect active profile only. No cross-profile reads/writes. Teardown invalidates clients.
    - Kodi owns media/progress/playback/artwork; Isolde owns presentation/navigation. No parallel media DB, no scraper, no Kodi DB/skin writes, no fake playback claims. Bounded read-only bridge calls (50/page).
    - Offline-first: Generator Test (cold boot, local media, saved art, local search, layouts, recovery) passes disconnected. Online features degrade independently; Web OFF issues zero external requests.
    - Atomicity: validate → write temp → fsync → rename → rollback on failure. Keep deterministic write-failure regression passing.
    - Tests before done: extend `tst_components` / `tst_kodi_media` / QML offscreen suites for each slice; run `ctest --test-dir build --output-on-failure` + task Verify tools; capture `/tmp/isolde-*` evidence.
    - No new dependencies, frameworks, or side services without task scope. Reuse `HomeLayout/ComponentSchema/HomePages/HomeSkins/PageData/ActionDispatcher`, `KodiMedia/KodiShelves/KodiService`, `InputManager`, `SessionManager`.
12. Committing:
    - One logical change per commit, prefixed with the task ID: `T05: description`.
    - Branch: commit on the current or user-requested branch, except `main`.
    - After committing, push that branch to `origin` and verify with `git log -1 --oneline` and `git status`.
    - Do not commit to `main`; it is the archived baseline.
    - Never include build artifacts, IDE files, or binary artwork in commits.
    - Keep commit messages short but descriptive; reference docs/task if relevant.
    - Accessibility/security: passwords masked, no credentialed URLs, no shell expansion of Exec lines, content-addressed managed artwork only, explicit consent for disk/install/update actions.
66:
67: 13. Code documentation (user revision 2026-11-17):
68:     - EVERY function MUST have a comment explaining what it does and why it exists.
69:     - Comments must explain intent and rationale, not just restate the code.
70:     - Document the "why" behind each function, not just the "what."

14. Restore consent (user revision 2026-11-18):
    - NEVER restore a previous version of any file (git checkout/restore/revert) without explicit human consent for that specific file.
    - Keep the refactoring done; fix problems properly rather than undoing changes.
