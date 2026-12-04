# Backlog completion report

**Report date:** 2026-12-02  
**Scope:** Agents Backlog 2 and the original Agents backlog  
**Conclusion:** both software programs are 100% complete under the current
VM-proven S1 contract. This is software acceptance, not certification of
physical hardware, paid services, personal accounts, model quality, or
target-device performance.

## Executive conclusion

Agents Backlog 2 is accepted at 36/36 required scenarios on exact candidate
`ceaf869c9bb79dcc43d8ea03068352910e70cc97`.

The original Agents backlog is reconciled at:

- 25/25 active software tasks at 100%
- 243/243 credited milestones complete
- aggregate sum: 2500/2500
- overall software acceptance: 100%

Backlog 2 work was preserved and used as a regression baseline. The original
backlog was completed on top of that baseline; no Backlog 2 source, fixture,
skin, or evidence was reverted.

The completion standard is “reasonable software confidence from automated and
installed clean-VM evidence plus agent review.” It does not require physical TV,
controller, capture, optical, account, entitlement, or representative-human
gates. Those checks remain explicitly user-owned handoff work.

## 1. Why Agents Backlog 2 is 100%

Backlog 2 has a separate exact-candidate acceptance gate. Its final evidence is
bound to one candidate rather than inferred from filenames or independent test
runs:

- exact source candidate:
  `ceaf869c9bb79dcc43d8ea03068352910e70cc97`
- full VM CTest campaign: **84/84 passed**
- installed journey batches: **22/22 passed**
- Backlog 2 acceptance scenarios: **36/36 passed**
- final accepted run:
  `build/vm-oracle/backlog2-accepted-20261202-ceaf869`
- machine-readable result:
  `build/vm-oracle/backlog2-accepted-20261202-ceaf869/backlog2-acceptance.json`

The final receipt exporter verifies source digest, executable hash, installed
release identity, CTest XML, and all installed journey receipts before it emits
the 36 accepted scenarios. This prevents a false pass from successful journey
names alone.

### Backlog 2 closure covered

1. Studio, template, starter-skin, component, content-slot, and design-preview
   portability.
2. Kodi artwork, local metadata, named art roles, crop/fallback, and offline
   cached-art behavior.
3. Kodi sources, import/export, scan, multipart and multi-episode handling,
   malformed input, rollback, and installed service restoration.
4. Guide, playback, queue, subtitles, audio/display controls, Store, profiles,
   recovery, and offline/denial boundaries.
5. Exact reviewed visual frames and journey traces for every required card and
   case.

Primary records:

- [Agents-backlog-2.md](Agents-backlog-2.md)
- [Agents-backlog-2-validation-2026-11-26.md](Agents-backlog-2-validation-2026-11-26.md)
- [export-backlog2-receipts.py](../tools/export-backlog2-receipts.py)
- [test-backlog2.ps1](../tools/test-backlog2.ps1)

## 2. Why the original Agents backlog is 100%

The original backlog uses 25 active tasks. Its completion percentage is not a
checkbox estimate: [backlog-progress.ps1](../tools/backlog-progress.ps1) parses
the task scopes and weighted milestone ledger, rejects inconsistent parent
states, and reproduces the result as:

```text
Active: 25
Sum: 2500
Overall: 100%
Milestones: 243/243
```

The final bookkeeping is in:

- [agent-backlog.md](agent-backlog.md)
- [progress-milestones.md](progress-milestones.md)
- [execution-queue.md](execution-queue.md)

### 2.1 Final exact-candidate verification

The current original-backlog candidate completed:

- `original-backlog-full-20261202-b`
- full VM CTest: **84/84 passed**
- focused final Games/oracle campaign:
  `original-backlog-games-final-20261202-b`, **5/5 passed**
- installed SuperTux route: remote add → review → Play → real level gameplay →
  Home → exact Games-detail return
- normal profile layout hashes unchanged before/after gameplay
- Isolde service active with zero restarts
- VM cleanup restored at least 2 GiB before build and test

This closes the final candidate’s CTest, installed lifecycle, and VM-capacity
requirements on one coherent build state. The exact installed executable was
the production release hash already deployed by the VM runner, not a
development executable or process-spawn proxy.

### 2.2 Remaining unfinished tasks were closed explicitly

| Task | Evidence-based closure |
| --- | --- |
| T12 | Isolated installed shell/ambient journey; unchanged normal hashes; 2/2 VPN VM suite; 39/39 VPN production-boundary tests; keyboard/remapping/input and app return matrices. See [t12-final-acceptance-2026-12-02.md](t12-final-acceptance-2026-12-02.md). |
| T09 | Profile-scoped ON/OFF preference, failed-save retention, direct local shelf/search playback, Continue/resume, series hierarchy, viewing choices, and Web-OFF network denial. See [t09-final-acceptance-2026-12-02.md](t09-final-acceptance-2026-12-02.md). |
| T10 | Capture protocol, serial writer, virtual hotplug/reconnect/error recovery, audio backend/output, editor validation, preview/cancel/apply, and installed audio/display controls. See [t10-final-acceptance-2026-12-02.md](t10-final-acceptance-2026-12-02.md). |
| T14 | Controlled provider/auth/region/network fixtures, OFF/late-result cancellation, provenance-preserving offline SRT output, queue/review/cancel, and installed Kodi subtitle loading. See [t14-final-acceptance-2026-12-02.md](t14-final-acceptance-2026-12-02.md). |
| T30 | Bounded catalog/import/Steam/portable/optical/runtime contracts, 5,000-entry coverage, transactional recovery, installed real SuperTux gameplay and return, and accepted PPSSPP Webfest gameplay evidence. See [t30-final-acceptance-2026-12-02.md](t30-final-acceptance-2026-12-02.md). |

### 2.3 Earlier active tasks remain accepted

The reconciliation did not reduce prior task scope. T01, T03–T05, T11, and
T15–T29 retain their accepted native, QML, installed, visual, security,
profile-isolation, offline, and recovery evidence. Reused evidence is tied to
applicable source boundaries; a reused pass is not used to excuse a changed
owning surface.

## 3. Cross-cutting acceptance gates

Both backlog programs were evaluated with these standing requirements:

- **Profile isolation:** active-profile-only reads/writes and teardown
  invalidation.
- **Kodi ownership:** Kodi remains authoritative for media, artwork-derived
  content, progress, watched state, and playback.
- **No parallel media database:** Isolde data is declarative
  presentation/navigation state, not a second media truth.
- **Offline-first behavior:** Web OFF makes zero external discovery requests;
  local media/search/layout/recovery remain available.
- **Atomicity:** validated staged writes, fsync/rename behavior, rollback on
  failure, and no rewrite merely from opening data.
- **Remote operation:** D-pad/Confirm/Back/Menu/Search workflows, visible
  focus, exact origin recovery, and no mouse/desktop rescue in accepted routes.
- **Bounded inputs:** component/category/page/runtime/media limits and unsafe
  path, ID, archive, provider, and executable rejection.
- **Honest errors:** unavailable hardware, account, entitlement, credential,
  firmware, provider, or runtime states are not represented as working.
- **VM capacity:** checksum-verified cleanup removes disposable driver/helper,
  source-transport, cache, payload, and fixture artifacts while retaining live
  releases, current/previous boundaries, source receipts, and acceptance
  evidence.

## 4. What 100% does not claim

These are intentionally outside S1 and remain separate user-owned handoff
checks:

| Area | Outside software acceptance |
| --- | --- |
| H01 | Physical TV/display/GPU/audio, CEC/input, readability, thermal/performance and suspend/hotplug behavior |
| H02 | Physical remote/controller launch and actual target-device gameplay for each advertised Games route |
| H03 | Physical optical drive/disc insertion, mount, multi-disc, unreadable and eject behavior |
| H04 | Physical capture card, RS-232 switch, signal format, measured latency, A/V sync and hotplug |
| H05 | Actual-computer disk/USB/install/power/recovery qualification and the intended-machine guide walkthrough |
| Services | Live account availability, paid subscriptions, provider entitlements, region access, DRM, commercial license confirmation |
| Models | Translation/transcription language quality, operator-selected model coverage and target runtime performance |
| Games targets | Title-specific GPU compatibility, firmware legality, controller feel, cloud save behavior and universal platform performance |

Controlled production-boundary fixtures cover these missing services or target
devices without converting an unavailable external prerequisite into a false
Isolde failure. A later hardware or service finding can still identify a
regression, but it does not invalidate the evidence that the declared software
paths are complete.

## 5. Project-manager verification checklist

A project manager can independently verify the claim by:

1. Running:

   ```powershell
   pwsh -NoProfile -File .\tools\backlog-progress.ps1 -CheckTable
   ```

   Expected: 25 active tasks at 100%, sum 2500, 243/243 milestones.

2. Reviewing the Backlog 2 acceptance JSON and candidate-bound evidence under
   `build/vm-oracle/backlog2-accepted-20261202-ceaf869/`.

3. Reviewing the original candidate’s full result:
   `build/vm-oracle/original-backlog-full-20261202-b/`.

4. Reviewing the final Games/oracle regression:
   `build/vm-oracle/original-backlog-games-final-20261202-b/`.

5. Confirming the five task-specific final acceptance reports linked above.

6. Confirming that H01–H05 and the service/model/hardware rows are presented as
   handoff checks, not hidden passes.

## Final statement

Backlog 2 is 100% complete because every required scenario passed against an
exact, cryptographically identified candidate and its installed release.

The original Agents backlog is 100% complete because every in-scope active task
and every credited milestone has VM-proven source/native/QML, installed,
visual, failure, isolation, rollback, and offline evidence as applicable. The
final full candidate passed 84/84 CTests, the final Games/oracle regression
passed 5/5, installed common gameplay returned exactly, and the authoritative
backlog calculator reports 2500/2500.
