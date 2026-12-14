#!/usr/bin/env python3
"""Compare composed starter skins with the original shipped layout and artwork."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]
BASELINE = "a4f2e268a51d45d570bde35ea41f427a864b5e11"
STARTERS = {
    "builtin-default": "config/default-home-layout.json",
    "builtin-lounge": "config/skins/lounge.json",
    "builtin-pastel": "config/skins/pastel.json",
    "builtin-arctic": "config/skins/arctic.json",
}


def read_original(path):
    """Read the frozen source even after production starter files change."""
    return json.loads(subprocess.check_output(
        ["git", "show", f"{BASELINE}:{path}"], cwd=ROOT, timeout=15
    ))


def rendered_document(document):
    """Compare the runtime layout and embedded assets, independent of the display name."""
    layout = document.get("layout", document)
    assets = document.get("assets", {})
    if not isinstance(layout, dict) or not isinstance(assets, dict):
        raise ValueError("Expected a skin with a layout object and optional assets object")
    return {"layout": layout, "assets": assets}


def pointer_token(key):
    """Escape one key so difference paths are unambiguous JSON Pointers."""
    return str(key).replace("~", "~0").replace("/", "~1")


def differences(original, candidate, path=""):
    """Yield exact changed paths, preserving array order and distinguishing missing values."""
    if type(original) is not type(candidate):
        yield path
    elif isinstance(original, dict):
        for key in sorted(original.keys() | candidate.keys()):
            child = f"{path}/{pointer_token(key)}"
            if key in original and key in candidate:
                yield from differences(original[key], candidate[key], child)
            else:
                yield child
    elif isinstance(original, list):
        for index, (before, after) in enumerate(zip(original, candidate)):
            yield from differences(before, after, f"{path}/{index}")
        for index in range(min(len(original), len(candidate)), max(len(original), len(candidate))):
            yield f"{path}/{index}"
    elif original != candidate:
        yield path


def value_digest(document, path):
    """Fingerprint one exact value, with a distinct marker for a missing field."""
    value = document
    try:
        for token in path.split("/")[1:]:
            key = token.replace("~1", "/").replace("~0", "~")
            value = value[int(key)] if isinstance(value, list) else value[key]
    except (IndexError, KeyError, TypeError, ValueError):
        return "missing"
    encoded = json.dumps(value, sort_keys=True, ensure_ascii=False, separators=(",", ":"))
    return hashlib.sha256(encoded.encode("utf-8")).hexdigest()


def main():
    """Reject any candidate differences beyond the explicitly listed layout bug fixes."""
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--composed-dir", type=Path, help="Directory of builtin-*.json composer exports")
    source.add_argument("--check-current", action="store_true", help="Check current packaged originals")
    parser.add_argument("--layout-fixes", type=Path,
                        help="JSON list of layout fixes with skin, path, bug, before and after digests")
    args = parser.parse_args()
    allowed = {}
    if args.layout_fixes:
        for fix in json.loads(args.layout_fixes.read_text(encoding="utf-8")):
            key = (fix["skin"], fix["path"])
            path = fix["path"]
            if (fix["skin"] not in STARTERS or not path.startswith("/layout/")
                    or path == "/layout/theme" or path.startswith("/layout/theme/")
                    or not fix["bug"].strip() or key in allowed):
                parser.error(f"Invalid or duplicate layout bug exception: {key}")
            allowed[key] = fix
    success = True
    for skin, path in STARTERS.items():
        candidate = ROOT / path if args.check_current else args.composed_dir / f"{skin}.json"
        before = rendered_document(read_original(path))
        after = rendered_document(json.loads(candidate.read_text(encoding="utf-8")))
        changes = list(differences(before, after))
        if not changes:
            print(f"{skin}: matches original")
        for change in changes:
            fix = allowed.pop((skin, change), None)
            original_digest = value_digest(before, change)
            candidate_digest = value_digest(after, change)
            if fix and (fix["before"], fix["after"]) == (original_digest, candidate_digest):
                print(f"{skin}{change}: documented layout fix ({fix['bug']})")
            else:
                print(f"{skin}{change}: unexpected difference ({original_digest} -> {candidate_digest})")
                success = False
    for (skin, path), fix in sorted(allowed.items()):
        print(f"{skin}{path}: unused exception ({fix['bug']})")
        success = False
    return 0 if success else 1


if __name__ == "__main__":
    raise SystemExit(main())
