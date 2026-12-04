# T10 final acceptance

The exact accepted VM candidate passes the complete capture/audio software
boundary:

- capture protocol and asynchronous serial commands, including timeout,
  cancellation, malformed response and recovery;
- virtual discovery/hotplug, preview frame arrival/loss, independent audio
  monitoring and reconnect behavior;
- eight-input labels, command templates, capability-gated route selection,
  transition, fallback artwork and return policy;
- shared capture/audio editor schema and dispatch validation, preview/cancel and
  atomic apply;
- installed audio language, synchronization, speed, aspect and zoom controls
  with reviewed focus, legibility and exact origin return.

Evidence is the exact candidate's 84/84 CTest report and installed B05
`audio-display` receipt under
`build/vm-oracle/backlog2-accepted-20261202-ceaf869/report/`.

The H04 physical matrix and numeric procedure remain in `docs/capture.md`;
software acceptance does not qualify physical signal, latency, audio/video sync,
HDCP or hardware hotplug.
