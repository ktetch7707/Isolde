#!/usr/bin/env python3
"""Check all Backlog 2 acceptance evidence for a single installed VM candidate."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import xml.etree.ElementTree as ET


# Each case defines the observations its production-path test must make.
CASES = {
    "F01": {
        "bindings": ("typed-media-channel-playlist-player", "unknown-distinct-from-zero", "older-skin-compatible"),
        "dispatch": ("same-action-across-entry-points", "unauthorized-stale-disabled-denied-without-kodi-write"),
    },
    "F02": {
        "templates": ("all-shared-slots-editable", "two-structurally-distinct-skins", "missing-invalid-version-fallback"),
        "studio": ("preview-cancel-byte-identical", "atomic-failed-apply-and-retry", "profile-local-reopen"),
        "lounge": ("reference-and-reset-reviewed", "focus-legibility-contrast"),
        "pastel": ("reference-and-reset-reviewed", "focus-legibility-contrast", "music-games-guide-routes"),
        "accessibility": ("long-labels-scale-motion", "disabled-selection-error-states", "remote-recovery"),
    },
    "B01": {
        "hierarchy": ("both-skins-grid-list-details", "show-season-episode-metadata", "nested-back-and-playback-origin"),
        "watched": ("studio-checkmark-and-outline-options", "unknown-counts-not-zero", "mark-and-refresh-episode-counts-shelves"),
        "history": ("resume-and-in-progress", "first-unwatched-season-and-episode", "recently-added-and-watched"),
        "assets": ("kodi-sets-distinct-from-playlists", "selected-version-and-extra-playback", "unsupported-assets-offer-no-action"),
    },
    "B02": {
        "browsing": ("all-declared-sorts-filters-facets", "multi-page-offline-search-all-enabled-types", "grid-list-info"),
        "queue-order": ("themed-context-actions", "queue-and-play-from-here-preserve-query-order"),
        "navigation": ("profile-section-preferences-cold-reopen", "empty-versus-unavailable", "exact-anchor-return-and-removed-item-fallback"),
    },
    "B03": {
        "metadata": ("local-nfo-and-scraper", "provider-language-capabilities", "refresh-and-allowed-edit-confirmed", "denied-edit-retains-value"),
        "artwork": ("all-named-art-roles-including-cast-and-episodes", "role-crop-and-fallback", "supported-override-and-cancel", "cold-offline-cache"),
    },
    "B04": {
        "sources": ("supported-local-network-remote-matrix", "themed-add-edit-remove-and-content-assignment", "file-browse-and-play"),
        "maintenance": ("scan-progress-scheduling-and-retry", "multipart-and-multi-episode", "clean-mismatch-confirm-and-cancel"),
        "portability": ("supported-import-export-round-trip", "preview-and-cancel-no-write", "malformed-input-and-rollback"),
    },
    "B05": {
        "transport": ("real-play-pause-stop-skip-and-timeline", "seek-preview-cancel-commit", "resume-restart-and-opt-in-next", "queue-info-and-origin-return"),
        "chapters": ("real-chapter-list-and-exact-seek", "bookmarks-round-trip"),
        "subtitles": ("track-toggle-local-load-and-timing", "placement-style-and-template", "external-search-opt-in-and-web-off"),
        "audio-display": ("audio-track-language-and-sync", "supported-speed-aspect-zoom"),
        "recovery": ("malformed-overlay-fallback-during-playback", "stale-track-session-actions-denied", "error-retry-and-focus"),
    },
    "B06": {
        "playlist-editor": ("create-rename-delete-and-add-remove", "stable-shelf-identity", "remote-pointer-identical-order", "cancel-and-stale-save-safe"),
        "queue": ("supported-audio-and-video-queue-reopen", "order-and-repeats-preserved", "play-shuffle-repeat"),
        "rules-nodes": ("bounded-preview-no-write", "supported-nested-combined-rules-and-custom-nodes", "unsupported-imported-rules-retained"),
    },
    "B07": {
        "guide": ("lineup-number-icon-epg-now-next-jump", "program-details-live-status-and-surf-history", "editable-guide-slots"),
        "groups": ("real-local-group-add-remove-and-cold-reopen", "provider-group-and-all-channels-denied", "focus-return-and-supported-favorites"),
        "dvr": ("timeshift-recording-timer-reminder-series-capabilities", "supported-confirmed-writes", "denied-actions-not-dispatched"),
        "offline": ("installed-pseudotv-tune-refresh-cold-reopen", "missing-epg-buffer-unavailable-reconnect-distinct"),
    },
    "B08": {
        "profiles-recovery": ("profile-switch-and-stale-reconnect-isolated", "locked-content-hidden-and-denied", "invalid-settings-fallback-and-media-retry"),
        "inputs": ("remote-keyboard-gamepad-pointer-touch-parity", "mappings-accessible-names-and-focus-return"),
        "capabilities": ("supported-kodi-audio-passthrough-and-display", "explicit-remote-web-enablement", "supported-addon-config-launch-and-return"),
    },
    "B09": {
        "music": ("artist-album-song-genre-and-artwork", "supported-rating-play-count", "queue-shuffle-repeat-and-audio-settings", "lyrics-and-visualization-provider-or-unavailable"),
        "videos-pictures": ("real-music-video-and-picture-slideshow", "three-media-templates", "disabled-domains-hidden-with-preferences-retained"),
    },
}

# Existing registrations are prerequisites. A passing registration alone never closes a case.
REGISTRATIONS = ("component_contracts", "studio_selection", "home_component_navigation",
                 "settings_power_contracts", "kodi_media_client", "kodi_playback", "kodi_local_bridge",
                 "kodi_cached_artwork", "kodi_import_contracts", "guide_contracts", "guide_remote_ui",
                 "backlog2_acceptance_gate")

# Reuse the reference runner's objective checks. The visual observations still
# require review of the captured reference and reset frames for this run.
REFERENCE_RESULTS = ("functional_journey_passed", "settings_skin_round_trip",
                     "saved_skin_survives_reset", "reset_verified")

# Verify concrete assertions produced by existing VM journeys in addition to
# the complete per-card receipts. These subsets cannot credit the larger case.
REQUIRED_JOURNEY_OBSERVATIONS = {
    ("F02", "studio"): ("studio", ("preview_cancel_preserved_bytes", "atomicFailureRetry", "reopen_preserved_bytes")),
    ("F02", "lounge"): ("lounge", REFERENCE_RESULTS),
    ("F02", "pastel"): ("pastel", REFERENCE_RESULTS + ("provider_requests_verified",)),
    ("F02", "accessibility"): ("themefaults", ("busyRefreshDenied", "longLabelAndSelectionCaptured", "layoutBytesUnchanged")),
    ("F02", "templates"): ("themes", ("templateFallbackNoWrite",)),
    ("B01", "hierarchy"): ("themes", ("freshProfile", "layoutBytesUnchanged", "scopedTelevisionHierarchy")),
    ("B01", "history"): ("history", ("realKodiPlayback", "kodiOwnedLastplayed", "exactHistoryReturn",
                                        "firstUnwatchedSeasonAndEpisode", "kodiInProgressFixture")),
    ("B02", "browsing"): ("local-search", ("realKodi", "mediaUnchanged", "freshProfile")),
    ("B03", "metadata"): ("movieart", ("scrapedByKodi",)),
    ("B03", "artwork"): ("movieart", ("remotePosterPreviewNoWrite", "remotePosterCancelNoWrite",
                                     "remotePosterApplied")),
    ("B04", "sources"): ("movieart", ("freshSourceSetupThroughIsolde", "sourcePreviewCancelNoWrite",
                                     "remoteMusicSourceBrowsePlayback")),
    ("B04", "maintenance"): ("movieart", ("nativeSourceWriteFailureRecovery",)),
    ("B04", "portability"): ("kodi-import", ("importRollback", "desktopExactReturn", "exportConfirmed",
                                           "exportCancelNoWrite", "exportRoundTrip", "malformedExportRejected", "mediaUnchanged")),
    ("B05", "transport"): ("movieart", ("playbackVerified", "actualKodiResumeSavedAndRestored",
                                        "freshPlaybackReturnThroughIsolde")),
    ("B05", "audio-display"): ("audio-display", ("realAudioTrackSelection", "realAudioLanguageAndOffset", "realSpeedAspectZoom")),
    ("B05", "subtitles"): ("playlist-playback", ("remoteSubtitles", "controlsCloseRestoresVideoFocus")),
    ("B06", "playlist-editor"): ("playlists", ("real_kodi_saved_playlist", "playlist_cancel_no_write",
                                                "member_reorder_remote_cancel_commit", "member_pointer_parity",
                                                "member_stale_save_preserved", "member_add_remove", "stableShelfIdentity",
                                                "rename_collision_preserved", "importedRulesReadOnlyAndPreserved")),
    ("B06", "rules-nodes"): ("playlists", ("nestedRulesPreviewAndReopen", "importedRulesReadOnlyAndPreserved",
                                         "nativeLibraryNodeReadback", "nativeLibraryNodeAuthored")),
    ("B07", "groups"): ("guide-features", ("protectedPvrGroupWritesDenied",)),
    ("B07", "guide"): ("guide-lifecycle", ("surfaceJourneyInputAcknowledged", "actualPvrPlayback",
                                          "automaticNativeReturn", "remoteSurf")),
    ("B07", "offline"): ("guide-reopen", ("actualColdReopen", "offlineSocketFilter", "actualLocalElapsedSeek",
                                           "committedSevenDaySlotsUnchanged")),
    ("B08", "profiles-recovery"): ("studio-search", ("coldPreferenceVerified", "profileSwitchVerified",
                                                    "preferenceWriteFailureVerified")),
}

REQUIRED_JOURNEY_PHASES = {
    ("F02", "templates"): {"fallbackmissing", "fallbackinvalid", "fallbackobsolete"},
    ("B01", "hierarchy"): {palette + page for palette in ("dark", "pastel", "custom")
                            for page in ("shows", "seasons", "episodes", "episodedetails", "seasonreturn", "showreturn")},
    ("B06", "rules-nodes"): {"playlistreadonly", "librarynodecatalog", "librarynoderesults", "librarynodereturned",
                            "librarynodedraft", "librarynodepreview", "librarynodesaved",
                            "playlistnestedpicker", "playlistnestedpreview"},
}

QUEUE_JOURNEY_OBSERVATIONS = {
    "music-transport": ("audioQueueOrderPreserved", "restoredAudioQueuePlayed", "remoteShuffleRepeatConfirmed",
                        "remoteNativeAudioQueueNavigationConfirmed"),
    "playlist-playback": ("videoQueueOrderPreserved", "restoredVideoQueuePlayed", "restoredVideoQueueFocusReturned",
                          "remoteVideoQueueModesConfirmed", "remoteNativeQueueNavigationConfirmed"),
}

QUEUE_JOURNEY_PHASES = {
    "music-transport": {"audioqueuereview", "audioqueuenextone", "audioqueuenexttwo",
                        "audioqueuepreviousone", "audioqueuepreviouszero"},
    "playlist-playback": {"videoqueuereview", "videoqueuenextone", "videoqueuenexttwo", "videoqueuepreviousone",
                          "videoqueuepreviouszero", "videoqueueshuffle", "videoqueuerepeat", "videoqueuereturned"},
}


def read_json(path):
    """Return no evidence for absent or unreadable JSON."""
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        return {}


def digest(path):
    """Bind receipts and reviewed artifacts to the candidate that produced them."""
    try:
        return hashlib.sha256(path.read_bytes()).hexdigest()
    except OSError:
        return None


def candidate_errors(run, test, deployment):
    """Require the runner's exact full-suite snapshot and a matching installed artifact."""
    errors = []
    source = digest(run / "snapshot" / "files.sha256")
    if not source or test.get("sourceDigest") != source or test.get("passed") is not True or test.get("fullSuite") is not True:
        errors.append("Missing matching passing full Isolde-Test receipt")
    try:
        tests = ET.parse(run / "report" / "ctest.xml").findall(".//testcase")
        passed = {row.get("name") for row in tests
                  if row.get("status") == "run" and not any(
                      child.tag in ("failure", "error", "skipped") for child in row)}
        required = set(REGISTRATIONS) | {f"backlog2_{card}" for card in CASES}
        if not tests or len(tests) != test.get("tests") or len(tests) != len(passed) or required - passed:
            errors.append("CTest XML does not prove all required registrations passed")
    except (OSError, ET.ParseError):
        errors.append("Missing or invalid CTest XML")
    service = deployment.get("service")
    if (not isinstance(deployment.get("release"), str) or not deployment["release"].startswith("/")
            or not isinstance(service, dict) or service.get("ActiveState") != "active"):
        errors.append("Missing installed VM deployment receipt")
    payload = test.get("payload", {})
    executable = payload.get("bin/isolde") if isinstance(payload, dict) else None
    if not isinstance(executable, str) or re.fullmatch(r"[0-9a-f]{64}", executable) is None:
        errors.append("Missing tested executable digest")
    return errors, executable


def case_errors(run, card, case, assertions, source, executable, release):
    """Require every assertion and hashed VM evidence for this installed case."""
    path = run / "report" / "backlog2" / card / case
    receipt = read_json(path / "result.json")
    if not receipt:
        return ["missing installed test receipt"]
    errors = []
    identity = {"card": card, "case": case, "sourceDigest": source, "executableSha256": executable,
                "release": release, "installed": True, "passed": True}
    if not all(value is not None and receipt.get(key) == value for key, value in identity.items()):
        errors.append("failed or from a different candidate")
    results = receipt.get("assertions")
    if not isinstance(results, dict) or set(results) != set(assertions) or any(results[key] is not True for key in assertions):
        errors.append("missing, unexpected, or failed assertions")
    artifacts = receipt.get("artifacts")
    if not isinstance(artifacts, dict) or len(artifacts) < 2:
        errors.append("missing VM trace and reviewed capture")
    else:
        for name, expected in artifacts.items():
            if Path(name).name != name or name in (".", "..", "result.json") or not expected or digest(path / name) != expected:
                errors.append("missing or changed evidence artifact")
                break
        if not any(name.endswith(".png") for name in artifacts) or not any(name.endswith((".log", ".json")) for name in artifacts):
            errors.append("expected both capture and trace")
    review = receipt.get("review")
    if not isinstance(review, dict) or review.get("passed") is not True or not isinstance(review.get("findings"), list) or review["findings"]:
        errors.append("visual review missing or has unresolved findings")
    return errors


def installed_journeys(report, source, executable, release):
    """Collect only the exact candidate's runner-issued installed journey receipts."""
    journeys = {}
    if not all((source, executable, release)):
        return journeys
    for path in sorted(report.glob("backlog2-visual-*.json")):
        receipt = read_json(path)
        journey = receipt.get("case")
        if (isinstance(journey, str) and path.name == f"backlog2-visual-{journey}.json" and
                receipt.get("sourceDigest") == source and receipt.get("executableSha256") == executable and
                receipt.get("release") == release and receipt.get("installed") is True and
                receipt.get("passed") is True and isinstance(receipt.get("results"), list) and receipt["results"]):
            journeys[journey] = receipt["results"]
    return journeys


def evaluate(run):
    """Report closure only when the full VM run and every card case pass."""
    report = run / "report"
    test = read_json(report / "test-result.json")
    deployment = read_json(report / "deploy-result.json")
    errors, executable = candidate_errors(run, test, deployment)
    journeys = installed_journeys(report, test.get("sourceDigest"), executable, deployment.get("release"))
    cards = {}
    for card, cases in CASES.items():
        cards[card] = {case: case_errors(run, card, case, assertions, test.get("sourceDigest"),
                                        executable, deployment.get("release"))
                       for case, assertions in cases.items()}
    for (card, case), (journey, checks) in REQUIRED_JOURNEY_OBSERVATIONS.items():
        if journey == "themes" and "theme-hierarchy" in journeys:
            journey = "theme-hierarchy"
        observations = journeys.get(journey)
        required_phases = REQUIRED_JOURNEY_PHASES.get((card, case))
        if not observations or not all(isinstance(result, dict) and all(result.get(key) is True for key in checks)
                                       for result in observations):
            cards[card][case].append(f"missing passed observations from installed {journey}")
        elif required_phases and not all(isinstance(result.get("phases"), list)
                                         and all(phase in result["phases"] for phase in required_phases)
                                         for result in observations):
            cards[card][case].append(f"missing required capture phases from installed {journey}")
    history = journeys.get("episode-return") or journeys.get("history", [])
    if not history or not all(isinstance(result, dict) and result.get("exactEpisodeReturn") is True
                              for result in history):
        cards["B01"]["hierarchy"].append("missing exact episode return from installed Kodi playback")
    guide = journeys.get("guide-features", [])
    if not guide or not all(isinstance(result, dict) and result.get("actualNoEpgPlayback") is True
                            and result.get("distinctBufferingAndReconnect") is True for result in guide):
        cards["B07"]["offline"].append("missing no-EPG, buffering and reconnect observations from installed Guide")
    for journey, checks in QUEUE_JOURNEY_OBSERVATIONS.items():
        observations = journeys.get(journey, [])
        if not observations or not all(isinstance(result, dict) and all(result.get(key) is True for key in checks)
                                       for result in observations):
            cards["B06"]["queue"].append(f"missing themed queue restore and playback observations from installed {journey}")
        elif not all(isinstance(result.get("phases"), list) and
                     all(phase in result["phases"] for phase in QUEUE_JOURNEY_PHASES[journey]) for result in observations):
            cards["B06"]["queue"].append(f"missing required queue focus captures from installed {journey}")
    total = sum(len(cases) for cases in cards.values())
    passed = 0 if errors else sum(not failures for cases in cards.values() for failures in cases.values())
    return {"passed": not errors and passed == total,
            "candidateErrors": errors, "installedJourneys": sorted(journeys),
            "scenariosPassed": passed, "scenariosRequired": total, "cards": cards}


def main():
    """Make missing acceptance evidence a failing exit status."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path, help="Host evidence directory from vm-test.ps1")
    args = parser.parse_args()
    result = evaluate(args.run)
    print(json.dumps(result, indent=2))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
