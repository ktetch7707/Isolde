"""Verify that the Backlog 2 acceptance gate fails closed."""

import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


spec = importlib.util.spec_from_file_location(
    "backlog2_acceptance", Path(__file__).resolve().parents[1] / "tools/backlog2-acceptance.py"
)
gate = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gate)
export_spec = importlib.util.spec_from_file_location(
    "export_backlog2_receipts", Path(__file__).resolve().parents[1] / "tools/export-backlog2-receipts.py"
)
exporter = importlib.util.module_from_spec(export_spec)
export_spec.loader.exec_module(exporter)
REQUIRED_REGISTRATIONS = (*gate.REGISTRATIONS, *(f"backlog2_{card}" for card in gate.CASES))


class AcceptanceGateTests(unittest.TestCase):
    """Exercise receipt validation without counting these fixtures as product evidence."""

    def test_receipt_export_covers_every_declared_scenario_once(self):
        """Keep campaign export in lockstep with the complete 36-case acceptance inventory."""
        expected = {(card, case) for card, cases in gate.CASES.items() for case in cases}
        actual = {(card, case) for card, cases in exporter.EVIDENCE_MAP.items() for case in cases}
        self.assertEqual(actual, expected)
        for cases in exporter.EVIDENCE_MAP.values():
            for journey, keyword in cases.values():
                self.assertTrue(journey)
                self.assertTrue(keyword)

    def test_no_vm_receipts_blocks_every_card(self):
        """Keep a missing runtime test red even if the production code exists."""
        with tempfile.TemporaryDirectory() as directory:
            result = gate.evaluate(Path(directory))
            self.assertFalse(result["passed"])
            self.assertEqual(len(result["cards"]), 11)
            for cases in result["cards"].values():
                self.assertTrue(all(errors for errors in cases.values()))

    def test_case_requires_matching_claims_and_artifact_hashes(self):
        """Reject incomplete assertions, altered captures, and stale candidates."""
        with tempfile.TemporaryDirectory() as directory:
            run = Path(directory)
            case = run / "report/backlog2/B07/groups"
            case.mkdir(parents=True)
            (case / "guide.png").write_bytes(b"capture")
            (case / "trace.log").write_text("trace", encoding="utf-8")
            assertions = gate.CASES["B07"]["groups"]
            receipt = {
                "card": "B07", "case": "groups", "sourceDigest": "source",
                "executableSha256": "executable", "release": "/vm/release",
                "installed": True, "passed": True, "assertions": dict.fromkeys(assertions, True),
                "artifacts": {name: gate.digest(case / name) for name in ("guide.png", "trace.log")},
                "review": {"passed": True, "findings": []},
            }

            def evaluate(source="source"):
                """Write the synthetic receipt and check its exact acceptance errors."""
                (case / "result.json").write_text(json.dumps(receipt), encoding="utf-8")
                return gate.case_errors(run, "B07", "groups", assertions, source, "executable", "/vm/release")

            self.assertEqual(evaluate(), [])
            self.assertIn("failed or from a different candidate", evaluate("new-source"))
            receipt["assertions"][assertions[0]] = False
            self.assertIn("missing, unexpected, or failed assertions", evaluate())
            (case / "guide.png").write_bytes(b"changed")
            self.assertIn("missing or changed evidence artifact", evaluate())
            receipt["review"]["findings"] = ["focus missing"]
            self.assertIn("visual review missing or has unresolved findings", evaluate())

    def test_full_ctest_receipt_accepts_junit_and_rejects_skips(self):
        """Match the VM runner's JUnit format and require every test to run."""
        with tempfile.TemporaryDirectory() as directory:
            run = Path(directory)
            (run / "snapshot").mkdir()
            (run / "report").mkdir()
            manifest = run / "snapshot/files.sha256"
            manifest.write_text("manifest", encoding="utf-8")
            test = {"passed": True, "fullSuite": True, "sourceDigest": gate.digest(manifest),
                    "tests": len(REQUIRED_REGISTRATIONS), "payload": {"bin/isolde": "a" * 64}}
            deployment = {"release": "/vm/release", "service": {"ActiveState": "active"}}
            xml = run / "report/ctest.xml"
            content = "<testsuite>" + "".join(
                f'<testcase name="{name}" status="run"/>' for name in REQUIRED_REGISTRATIONS
            ) + "</testsuite>"
            xml.write_text(content, encoding="utf-8")
            self.assertEqual(gate.candidate_errors(run, test, deployment)[0], [])
            xml.write_text(content.replace('status="run"', 'status="notrun"', 1), encoding="utf-8")
            self.assertIn("CTest XML does not prove all required registrations passed",
                          gate.candidate_errors(run, test, deployment)[0])
            xml.write_text(content.replace('<testcase name="backlog2_B09" status="run"/>', ''),
                           encoding="utf-8")
            test["tests"] -= 1
            self.assertIn("CTest XML does not prove all required registrations passed",
                          gate.candidate_errors(run, test, deployment)[0])

    def test_installed_journey_requires_exact_artifact_and_source(self):
        """Keep installed observations tied to the runner's tested release."""
        with tempfile.TemporaryDirectory() as directory:
            report = Path(directory)
            result = {"case": "history", "installed": True, "passed": True,
                      "sourceDigest": "source", "executableSha256": "app",
                      "release": "/vm/release", "results": [{"realKodiPlayback": True}]}
            (report / "backlog2-visual-history.json").write_text(json.dumps(result), encoding="utf-8")
            self.assertEqual(gate.installed_journeys(report, "source", "app", "/vm/release"),
                             {"history": result["results"]})
            self.assertEqual(gate.installed_journeys(report, "other", "app", "/vm/release"), {})
            self.assertEqual(gate.installed_journeys(report, "source", "other", "/vm/release"), {})
            self.assertEqual(gate.installed_journeys(report, "source", "app", "/vm/other"), {})

    def test_gate_requires_every_case_even_with_a_passing_vm_and_journeys(self):
        """Verify the green path and show that removing one case turns the campaign red."""
        with tempfile.TemporaryDirectory() as directory:
            run = Path(directory)
            snapshot = run / "snapshot"
            snapshot.mkdir()
            manifest = snapshot / "files.sha256"
            manifest.write_text("synthetic source manifest", encoding="utf-8")
            report = run / "report"
            report.mkdir()

            def write(path, value):
                """Store synthetic evidence without awarding product acceptance."""
                path.write_text(json.dumps(value), encoding="utf-8")

            source = gate.digest(manifest)
            executable = "1" * 64
            release = "/vm/test-release"
            write(report / "test-result.json", {"passed": True, "fullSuite": True, "sourceDigest": source,
                                               "tests": len(REQUIRED_REGISTRATIONS),
                                               "payload": {"bin/isolde": executable}})
            write(report / "deploy-result.json", {"release": release, "service": {"ActiveState": "active"}})
            (report / "ctest.xml").write_text("<testsuite>" + "".join(
                f'<testcase name="{name}" status="run"/>' for name in REQUIRED_REGISTRATIONS
            ) + "</testsuite>", encoding="utf-8")

            runtime = {"installed": True, "passed": True, "release": release,
                       "sourceDigest": source, "executableSha256": executable}
            journeys = {}
            for case, (name, checks) in gate.REQUIRED_JOURNEY_OBSERVATIONS.items():
                result = journeys.setdefault(name, {})
                result.update(dict.fromkeys(checks, True))
                phases = gate.REQUIRED_JOURNEY_PHASES.get(case)
                if phases:
                    result["phases"] = sorted(set(result.get("phases", [])) | phases)
            journeys["history"]["exactEpisodeReturn"] = True
            journeys["guide-features"].update(actualNoEpgPlayback=True, distinctBufferingAndReconnect=True)
            for journey, checks in gate.QUEUE_JOURNEY_OBSERVATIONS.items():
                journeys.setdefault(journey, {}).update(dict.fromkeys(checks, True))
                journeys[journey]["phases"] = sorted(gate.QUEUE_JOURNEY_PHASES[journey])
            for journey, checks in journeys.items():
                write(report / f"backlog2-visual-{journey}.json", {**runtime, "case": journey, "results": [checks]})

            for card, cases in gate.CASES.items():
                for name, claims in cases.items():
                    path = report / "backlog2" / card / name
                    path.mkdir(parents=True)
                    (path / "frame.png").write_bytes(b"synthetic frame")
                    write(path / "trace.json", {"case": name})
                    write(path / "result.json", {**runtime, "card": card, "case": name,
                                                 "assertions": dict.fromkeys(claims, True),
                                                 "review": {"passed": True, "findings": []},
                                                 "artifacts": {file: gate.digest(path / file)
                                                               for file in ("frame.png", "trace.json")}})
            self.assertTrue(gate.evaluate(run)["passed"])
            music_receipt = report / "backlog2-visual-music-transport.json"
            write(music_receipt, {**runtime, "case": "music-transport", "results": [{
                **journeys["music-transport"], "restoredAudioQueuePlayed": False,
            }]})
            self.assertEqual(gate.evaluate(run)["cards"]["B06"]["queue"], [
                "missing themed queue restore and playback observations from installed music-transport",
            ])
            write(music_receipt, {**runtime, "case": "music-transport", "results": [{
                **journeys["music-transport"], "phases": ["audioqueuereview"],
            }]})
            self.assertEqual(gate.evaluate(run)["cards"]["B06"]["queue"], [
                "missing required queue focus captures from installed music-transport",
            ])
            write(music_receipt, {**runtime, "case": "music-transport", "results": [journeys["music-transport"]]})
            (report / "backlog2/B09/music/result.json").unlink()
            result = gate.evaluate(run)
            self.assertFalse(result["passed"])
            self.assertEqual(result["candidateErrors"], [])
            self.assertEqual(result["cards"]["B09"]["music"], ["missing installed test receipt"])
            self.assertEqual(result["scenariosPassed"], result["scenariosRequired"] - 1)

            journeys["themes"]["phases"].remove("pastelseasons")
            write(report / "backlog2-visual-themes.json", {**runtime, "case": "themes", "results": [journeys["themes"]]})
            self.assertEqual(gate.evaluate(run)["cards"]["B01"]["hierarchy"],
                             ["missing required capture phases from installed themes"])
            journeys["history"]["exactEpisodeReturn"] = False
            write(report / "backlog2-visual-history.json", {**runtime, "case": "history", "results": [journeys["history"]]})
            self.assertIn("missing exact episode return from installed Kodi playback",
                          gate.evaluate(run)["cards"]["B01"]["hierarchy"])
            (report / "ctest.xml").unlink()
            invalid_candidate = gate.evaluate(run)
            self.assertTrue(invalid_candidate["candidateErrors"])
            self.assertEqual(invalid_candidate["scenariosPassed"], 0)


if __name__ == "__main__":
    unittest.main()
