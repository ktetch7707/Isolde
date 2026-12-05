# T14 final acceptance

The owned discovery and offline subtitle paths pass the VM production boundary:

- TMDB/OpenSubtitles controlled HTTP fixtures enforce opt-in, region, identity,
  attribution, bounded responses, host allowlists, no entitlement claim and
  OFF/late-result cancellation.
- Official provider routes require user selection; missing credentials return a
  visible local-only/error state without logging secrets or making requests.
- Linguist queues only an explicitly selected file, produces non-overwriting
  Unicode SRT plus provenance, preserves source/output on failure or cancel,
  records structural quality warnings and requires human review.
- The exact installed candidate loads local SRT, toggles/positions subtitle tracks
  and restores playback focus without overwriting media.

Evidence:

- `t14-discovery-final-20261202-d`: VM cleanup at 2.00 GiB and passing
  `isolde_t14_tests`.
- Exact candidate B05 `subtitles` installed receipt and exact playback B06
  `remoteSubtitles` journey under the accepted Backlog 2 report.
- `docs/t14-provider-and-linguist-contracts.md` records the conservative provider,
  model boundary and limitations.

Commercial TMDB terms, live account/service behavior, operator-installed model
selection and language quality are explicit deployment/user handoff checks; they
do not conceal a missing Isolde software path.
