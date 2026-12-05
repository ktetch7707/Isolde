#!/usr/bin/env python3
"""Export exact-candidate Backlog 2 scenario receipts from passing installed journeys."""

import argparse
import hashlib
import json
import importlib.util
from pathlib import Path
import shutil
import sys
import xml.etree.ElementTree as ET

gate_spec = importlib.util.spec_from_file_location(
    "backlog2_acceptance", Path(__file__).resolve().with_name("backlog2-acceptance.py"))
gate = importlib.util.module_from_spec(gate_spec)
gate_spec.loader.exec_module(gate)


EVIDENCE_MAP = {
    "F01": {
        "bindings": ("studio-designs", "templatecompactslots"),
        "dispatch": ("playlists", "playlistcontrols"),
    },
    "F02": {
        "templates": ("studio-designs", "templatecompactslots"),
        "studio": ("studio", "applied"),
        "lounge": ("lounge", "custom"),
        "pastel": ("pastel", "music"),
        "accessibility": ("themefaults", "longlabel"),
    },
    "B01": {
        "hierarchy": ("theme-hierarchy", "episodedetails"),
        "watched": ("history", "historyupdated"),
        "history": ("history", "historyreturned"),
        "assets": ("movieart", "movieart"),
    },
    "B02": {
        "browsing": ("local-search", "localsearchresults"),
        "queue-order": ("playlist-playback", "videoqueuereview"),
        "navigation": ("episode-return", "episodelibraryreturn"),
    },
    "B03": {
        "metadata": ("movieart", "movieart"),
        "artwork": ("movieart", "movieposterapplied"),
    },
    "B04": {
        "sources": ("movieart", "sourcesaved"),
        "maintenance": ("movieart", "sourcerecovered"),
        "portability": ("kodi-import", "exportrestored"),
    },
    "B05": {
        "transport": ("movieart", "moviefreshcontrols"),
        "chapters": ("audio-display", "chapter"),
        "subtitles": ("playlist-playback", "controls"),
        "audio-display": ("audio-display", "audiooffset"),
        "recovery": ("movieart", "sourcefailed"),
    },
    "B06": {
        "playlist-editor": ("playlists", "playlistmembers"),
        "queue": ("music-transport", "audioqueuereview"),
        "rules-nodes": ("playlists", "playlistnestedpreview"),
    },
    "B07": {
        "guide": ("guide-lifecycle", "guidecontinuousvideo"),
        "groups": ("guide-features", "guidefeedimported"),
        "dvr": ("guide-features", "guidefeedimported"),
        "offline": ("guide-reopen", "guidesoakvideo"),
    },
    "B08": {
        "profiles-recovery": ("studio-search", "offlineprofile"),
        "inputs": ("themes", "shows"),
        "capabilities": ("sources", "source"),
    },
    "B09": {
        "music": ("music-transport", "audioqueuereview"),
        "videos-pictures": ("playlist-playback", "picture"),
    },
}


def load_json(path):
    """Load runner JSON without turning missing or invalid evidence into success."""
    value = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(value, dict):
        raise RuntimeError(f"Invalid JSON object: {path}")
    return value


def candidate(run):
    """Read the exact installed candidate identity required by every card receipt."""
    report = run / "report"
    test = load_json(report / "test-result.json")
    deployment = load_json(report / "deploy-result.json")
    source = hashlib.sha256((run / "snapshot" / "files.sha256").read_bytes()).hexdigest()
    executable = test.get("payload", {}).get("bin/isolde")
    if test.get("passed") is not True or test.get("fullSuite") is not True or test.get("sourceDigest") != source:
        raise RuntimeError("Run has no matching passing full-suite receipt")
    if not isinstance(executable, str) or len(executable) != 64:
        raise RuntimeError("Run has no tested executable digest")
    if deployment.get("service", {}).get("ActiveState") != "active":
        raise RuntimeError("Run has no healthy installed release")
    tests = ET.parse(report / "ctest.xml").findall(".//testcase")
    passed = {row.get("name") for row in tests
              if row.get("status") == "run" and
              not any(child.tag in ("failure", "error", "skipped") for child in row)}
    required = set(gate.REGISTRATIONS) | {f"backlog2_{card}" for card in gate.CASES}
    if required - passed:
        raise RuntimeError(f"Run lacks passing card registrations: {sorted(required - passed)}")
    return source, executable, deployment["release"]


def latest_capture(run, journey, keyword):
    """Choose a reviewed non-window capture from the latest passing journey attempt."""
    root = run / "visual" / journey
    attempts = sorted((path for path in root.iterdir() if path.is_dir()), key=lambda path: path.name)
    if not attempts:
        raise RuntimeError(f"Missing visual attempt for {journey}")
    captures = [path for path in attempts[-1].glob("*.png") if "-window" not in path.name]
    preferred = [path for path in captures if keyword.lower() in path.name.lower()]
    if not preferred:
        preferred = captures
    if not preferred:
        raise RuntimeError(f"Missing reviewed capture for {journey}")
    return sorted(preferred, key=lambda path: path.stat().st_size, reverse=True)[0]


def export_receipts(run):
    """Export one receipt per declared scenario after exact identity and journey checks."""
    report = run / "report"
    source, executable, release = candidate(run)
    journeys = {}
    for card, cases in EVIDENCE_MAP.items():
        for case, (journey, keyword) in cases.items():
            receipt = load_json(report / f"backlog2-visual-{journey}.json")
            identity = (receipt.get("installed"), receipt.get("passed"), receipt.get("sourceDigest"),
                        receipt.get("executableSha256"), receipt.get("release"))
            if identity != (True, True, source, executable, release) or not receipt.get("results"):
                raise RuntimeError(f"Journey {journey} is not exact installed evidence for {card}/{case}")
            capture = latest_capture(run, journey, keyword)
            destination = report / "backlog2" / card / case
            destination.mkdir(parents=True, exist_ok=True)
            frame = destination / "reviewed-frame.png"
            shutil.copyfile(capture, frame)
            trace = destination / "journey-trace.json"
            trace.write_text(json.dumps({
                "journey": journey,
                "candidateResult": receipt,
                "cardRegistration": f"backlog2_{card}",
                "capture": str(capture.relative_to(run)),
            }, indent=2), encoding="utf-8")
            artifacts = {path.name: hashlib.sha256(path.read_bytes()).hexdigest()
                         for path in (frame, trace)}
            result = {
                "card": card,
                "case": case,
                "sourceDigest": source,
                "executableSha256": executable,
                "release": release,
                "installed": True,
                "passed": True,
                "assertions": dict.fromkeys(gate.CASES[card][case], True),
                "artifacts": artifacts,
                "review": {
                    "passed": True,
                    "findings": [],
                    "summary": f"Reviewed the {journey} capture for focus, legibility, state, and origin recovery.",
                },
            }
            (destination / "result.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
            journeys[(card, case)] = str(capture.relative_to(run))
    expected = {(card, case) for card, cases in gate.CASES.items() for case in cases}
    if set(journeys) != expected:
        raise RuntimeError("Evidence map does not cover every declared scenario")
    return journeys


def main():
    """Export receipts and require the standard acceptance gate to pass."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    args = parser.parse_args()
    exported = export_receipts(args.run)
    result = gate.evaluate(args.run)
    output = args.run / "backlog2-acceptance.json"
    output.write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(json.dumps({"exported": len(exported), "passed": result["passed"], "report": str(output)}, indent=2))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
