# T30 final acceptance

The Games software matrix is complete within the supported VM boundary.

- The bounded 5/5,000-entry catalog covers games, editions, metadata/art,
  relinking, deduplication, folders, portable installs, Steam, optical sources,
  collections, filters, backup/restore and transactional recovery.
- Production Steam, portable installer and optical controllers enforce
  explicit consent, verified identities, private source/save boundaries,
  cancel/retry/failure behavior and exact lifecycle cleanup.
- PPSSPP, Dolphin, PCSX2, RetroArch, RPCS3, shadPS4, Vita3K, xemu, Xenia and
  Cemu have typed version/path/format/firmware/input/save/session/error
  adapters. Locked package, signature, mutation, update and rollback contracts
  pass with conservative title/GPU/firmware support labels.
- The exact installed candidate passes a remote-only Games add/review/Play
  SuperTux journey with real level play, Home return and exact restored focus.
  The accepted PPSSPP Webfest journey proves meaningful emulator gameplay
  (movement and score change) with source preservation and exact return.

Evidence:

- `original-backlog-full-20261202-b`: 84/84 full VM CTest, installed release
  `104222d516450a59e1aba13e`.
- `t30-games-contracts-20261202`: 5/5 Games VM registrations.
- Installed `games` visual attempt `20261202-113622-817`: passing
  `gameplayVerified`, unchanged normal-layout hashes and zero service restarts.
- Existing `emulators-20261026-full-i` accepted PPSSPP Webfest gameplay receipt.
- `docs/games-page/emulator-runtime-contract-2026-11-09.md` and
  `docs/games-page/expanded-runtimes-2026-11-10.md`.

Physical controller/remote, actual user game/account/save, console firmware
legality, target-GPU rendering/performance and physical optical behavior remain
H02/H03/user handoff checks. The incomplete historical optional expanded-binary
bundle is not used to claim a live title or hardware pass.
