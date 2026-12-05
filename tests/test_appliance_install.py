import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch, call
import subprocess
import socket
import shutil

spec = importlib.util.spec_from_file_location("installer", Path(__file__).resolve().parents[1] / "tools/install-appliance.py")
installer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)
update_spec = importlib.util.spec_from_file_location("update_appliance", Path(__file__).resolve().parents[1] / "tools/update-appliance.py")
update_appliance = importlib.util.module_from_spec(update_spec)
update_spec.loader.exec_module(update_appliance)
display_spec = importlib.util.spec_from_file_location("display_waiter", Path(__file__).resolve().parents[1] / "tools/wait-for-display.py")
display_waiter = importlib.util.module_from_spec(display_spec)
display_spec.loader.exec_module(display_waiter)


class InstallationTests(unittest.TestCase):
    def test_media_engines_are_required_without_capture_hardware(self):
        for package in ("kodi", "gstreamer1.0-tools", "gstreamer1.0-plugins-base",
                        "gstreamer1.0-plugins-good", "gstreamer1.0-plugins-bad", "gstreamer1.0-libav"):
            self.assertIn(package, installer.DEPENDENCIES)
        for package in ("qt6-multimedia-dev", "qt6-serialport-dev", "qml6-module-qtmultimedia"):
            self.assertIn(package, installer.DEPENDENCIES)

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.payload = self.root / "payload"
        for file in ("bin/isolde", "bin/isolde-native-host", "bin/isolde-recovery", "bin/config/native-session-bus.conf"):
            path = self.payload / file
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("first release")
        self.prefix = self.root / "installed"

    def test_idempotent_install_and_offline_rollback(self):
        first = installer.install_payload(self.payload, self.prefix)
        self.assertIn("Name=Isolde", (self.prefix.parent / "applications/org.isolde.Isolde.desktop").read_text())
        self.assertEqual(first, installer.install_payload(self.payload, self.prefix))
        self.assertFalse((self.prefix / "previous").exists())
        (self.payload / "bin/isolde").write_text("second release")
        second = installer.install_payload(self.payload, self.prefix)
        self.assertNotEqual(first, second)
        self.assertEqual((self.prefix / "previous").resolve(), first)
        installer.rollback(self.prefix)
        self.assertEqual((self.prefix / "current").resolve(), first)
        self.assertTrue((second / "bin/isolde").exists())

    def test_bad_payload_does_not_replace_current(self):
        first = installer.install_payload(self.payload, self.prefix)
        (self.payload / "bin/isolde-native-host").unlink()
        with self.assertRaises(RuntimeError):
            installer.install_payload(self.payload, self.prefix)
        self.assertEqual((self.prefix / "current").resolve(), first)

    def test_existing_directory_not_overwritten(self):
        (self.prefix / "current").mkdir(parents=True)
        with self.assertRaises(RuntimeError):
            installer.install_payload(self.payload, self.prefix)
        self.assertTrue((self.prefix / "current").is_dir())

    def test_external_link_rejected(self):
        self.prefix.mkdir()
        (self.prefix / "current").symlink_to(self.payload)
        with self.assertRaises(RuntimeError):
            installer.install_payload(self.payload, self.prefix)

    def test_startup_is_bounded_and_does_not_start_during_install(self):
        config = self.root / "config"
        installer.install_payload(self.payload, self.prefix)
        installer.install_startup(self.prefix, config)
        service = (config / "systemd/user/isolde.service").read_text()
        self.assertIn("StartLimitBurst=3", service)
        self.assertIn("KillMode=control-group", service)
        self.assertIn("Restart=always", service)
        self.assertIn("OnFailure=isolde-recovery.service", service)
        self.assertIn("wait-for-display.py", service)
        self.assertTrue((self.prefix / "support/wait-for-display.py").is_file())
        recovery = (config / "systemd/user/isolde-recovery.service").read_text()
        self.assertNotIn("current/bin/isolde-recovery", recovery)
        self.assertIn("Restart=no", recovery)
        self.assertTrue((config / "autostart/isolde.desktop").exists())
        self.assertIn("Name=Isolde", (self.prefix.parent / "applications/org.isolde.Isolde.desktop").read_text())
        self.assertIn("NoDisplay=true", (self.prefix.parent / "applications/isolde.desktop").read_text())

    def test_startup_is_enabled_and_verified_without_starting_app(self):
        with patch.object(installer, "run") as run:
            installer.enable_startup()
        self.assertEqual(run.call_args_list, [
            call("systemctl", "--user", "daemon-reload"),
            call("systemctl", "--user", "enable", "isolde.service"),
            call("systemctl", "--user", "is-enabled", "--quiet", "isolde.service"),
        ])

    def test_enablement_failure_is_not_reported_as_success(self):
        for failing_call in (2, 3):
            results = [None] * (failing_call - 1) + [subprocess.CalledProcessError(1, "systemctl")]
            with patch.object(installer, "run", side_effect=results):
                with self.assertRaises(subprocess.CalledProcessError):
                    installer.enable_startup()

    def test_display_waits_for_socket_not_just_environment(self):
        environment = {"XDG_RUNTIME_DIR": str(self.root), "WAYLAND_DISPLAY": "wayland-test"}
        self.assertFalse(display_waiter.display_ready(environment))
        path = self.root / "wayland-test"
        path.write_text("not a socket")
        self.assertFalse(display_waiter.display_ready(environment))
        path.unlink()
        with socket.socket(socket.AF_UNIX) as server:
            server.bind(str(path))
            self.assertTrue(display_waiter.display_ready(environment))

    def test_display_import_only_accepts_display_fields(self):
        result = display_waiter.import_display({"PATH": "/usr/bin"}, 'DISPLAY=:0\nWAYLAND_DISPLAY=wayland-0\nPATH=/bad\nLD_PRELOAD=/bad\n')
        self.assertEqual(result['DISPLAY'], ':0')
        self.assertEqual(result['WAYLAND_DISPLAY'], 'wayland-0')
        self.assertEqual(result['PATH'], '/usr/bin')
        self.assertNotIn('LD_PRELOAD', result)

    def test_install_with_invalid_signature_is_rejected(self):
        signature = self.root / "payload.sig"
        signature.write_bytes(b"\x00" * 64)
        public_key = self.root / "signing-key.pub"
        public_key.write_text("not-a-real-key")
        with patch.object(installer, "run") as run:
            run.return_value.returncode = 1
            with self.assertRaises(RuntimeError) as context:
                installer.install_payload(self.payload, self.prefix, signature=signature, public_key=public_key)
        self.assertIn("signature", str(context.exception).lower())
        self.assertFalse((self.prefix / "current").exists())

    def test_install_with_missing_signature_file_is_rejected(self):
        signature = self.root / "missing.sig"
        with self.assertRaises(RuntimeError) as context:
            installer.install_payload(self.payload, self.prefix, signature=signature)
        self.assertIn("lacks a trusted signature", str(context.exception))

    def test_install_with_valid_signature_passes(self):
        signature = self.root / "payload.sig"
        signature.write_bytes(b"\x00" * 64)
        public_key = self.root / "signing-key.pub"
        public_key.write_text("not-a-real-key")
        with patch.object(installer, "run") as run:
            run.return_value.returncode = 0
            release = installer.install_payload(self.payload, self.prefix, signature=signature, public_key=public_key)
        self.assertIsNotNone(release)
        run.assert_called_once()
        args = run.call_args[0]
        self.assertIn("openssl", args)
        self.assertIn("-verify", args)
        self.assertIn("-sigfile", args)

    def test_install_with_bad_signature_and_mocked_failure_is_rejected(self):
        signature = self.root / "payload.sig"
        signature.write_bytes(b"\x00" * 64)
        public_key = self.root / "signing-key.pub"
        public_key.write_text("not-a-real-key")
        with patch.object(installer, "run") as run:
            run.return_value.returncode = 1
            with self.assertRaises(RuntimeError) as context:
                installer.install_payload(self.payload, self.prefix, signature=signature, public_key=public_key)
            self.assertIn("signature", str(context.exception).lower())


    def test_install_requires_recovery_binary(self):
        (self.payload / "bin/isolde-recovery").unlink()
        with self.assertRaises(RuntimeError) as context:
            installer.install_payload(self.payload, self.prefix)
        self.assertIn("isolde-recovery", str(context.exception))
        self.assertFalse((self.prefix / "current").exists())

    @unittest.skipUnless(shutil.which("openssl"), "OpenSSL required for real signature verification")
    def test_real_signature_accepts_original_and_rejects_tampering(self):
        private = self.root / "private.pem"
        public = self.root / "public.pem"
        message = self.root / "digest"
        signature = self.root / "payload.sig"
        subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519", "-out", str(private)], check=True, capture_output=True)
        subprocess.run(["openssl", "pkey", "-in", str(private), "-pubout", "-out", str(public)], check=True, capture_output=True)
        message.write_text(installer.payload_digest(self.payload))
        subprocess.run(["openssl", "pkeyutl", "-sign", "-inkey", str(private), "-rawin", "-in", str(message), "-out", str(signature)], check=True, capture_output=True)
        release = installer.install_payload(self.payload, self.prefix, signature, public)
        (self.payload / "bin/isolde").write_text("tampered")
        with self.assertRaisesRegex(RuntimeError, "signature does not match"):
            installer.install_payload(self.payload, self.prefix, signature, public)
        self.assertEqual((self.prefix / "current").resolve(), release)

    def test_signature_digest_does_not_follow_predictable_scratch_link(self):
        sentinel = self.root / "sentinel"
        sentinel.write_text("preserve")
        scratch = self.root / ".isolde-digest-payload"
        scratch.symlink_to(sentinel)
        signature = self.root / "payload.sig"
        signature.write_bytes(b"\0" * 64)
        public = self.root / "public.pem"
        public.write_text("fixture")
        with patch.object(installer, "run") as run:
            run.return_value.returncode = 0
            installer.verify_payload_signature(self.payload, signature, public)
        self.assertEqual(sentinel.read_text(), "preserve")
        self.assertTrue(scratch.is_symlink())

    def _make_release(self, version):
        release = self.prefix / "releases" / version
        (release / "bin").mkdir(parents=True)
        (release / "version").write_text(version + "\n")
        (release / "bin" / "isolde").write_text("payload")
        return release

    def test_list_releases_marks_current_and_pinned(self):
        r1 = self._make_release("0.0.1.2")
        r2 = self._make_release("0.0.1.3")
        (self.prefix / "current").symlink_to(r1)
        entries = update_appliance.list_releases(self.prefix)
        self.assertEqual(len(entries), 2)
        self.assertEqual([e["version"] for e in entries], ["0.0.1.2", "0.0.1.3"])
        self.assertTrue(entries[0]["current"])
        self.assertFalse(entries[0]["pinned"])
        self.assertFalse(entries[1]["current"])
        self.assertFalse(entries[1]["pinned"])

    def test_save_drop_and_list_versions(self):
        self._make_release("0.0.1.2")
        self._make_release("0.0.1.3")
        pinned = update_appliance.save_version(self.prefix, "0.0.1.2")
        self.assertEqual(pinned, ["0.0.1.2"])
        pinned = update_appliance.save_version(self.prefix, "0.0.1.3")
        self.assertEqual(pinned, ["0.0.1.2", "0.0.1.3"])
        entries = update_appliance.list_releases(self.prefix)
        self.assertTrue(all(e["pinned"] for e in entries))
        pinned = update_appliance.drop_version(self.prefix, "0.0.1.2")
        self.assertEqual(pinned, ["0.0.1.3"])
        entries = update_appliance.list_releases(self.prefix)
        self.assertTrue(entries[0]["pinned"] is False)
        self.assertTrue(entries[1]["pinned"])

    def test_save_refuses_duplicate_and_unknown_version(self):
        self._make_release("0.0.1.2")
        update_appliance.save_version(self.prefix, "0.0.1.2")
        with self.assertRaises(RuntimeError):
            update_appliance.save_version(self.prefix, "0.0.1.2")
        with self.assertRaises(RuntimeError):
            update_appliance.save_version(self.prefix, "0.0.1.9")

    def test_save_limited_to_three_versions(self):
        for v in ("0.0.1.2", "0.0.1.3", "0.0.1.4", "0.0.1.5"):
            self._make_release(v)
        update_appliance.save_version(self.prefix, "0.0.1.2")
        update_appliance.save_version(self.prefix, "0.0.1.3")
        update_appliance.save_version(self.prefix, "0.0.1.4")
        self.assertEqual(len(update_appliance.load_pinned(self.prefix)), 3)
        with self.assertRaises(RuntimeError):
            update_appliance.save_version(self.prefix, "0.0.1.5")
        self.assertEqual(len(update_appliance.load_pinned(self.prefix)), 3)

    def test_restore_switches_current_release(self):
        r1 = self._make_release("0.0.1.2")
        r2 = self._make_release("0.0.1.3")
        (self.prefix / "current").symlink_to(r1)
        update_appliance.save_version(self.prefix, "0.0.1.3")
        update_appliance.restore_version(self.prefix, "0.0.1.3")
        self.assertEqual((self.prefix / "current").resolve(), r2)
        # Restoring the already-current version is rejected.
        with self.assertRaises(RuntimeError):
            update_appliance.restore_version(self.prefix, "0.0.1.3")
        # Restoring an unsaved version is rejected.
        with self.assertRaises(RuntimeError):
            update_appliance.restore_version(self.prefix, "0.0.1.2")


if __name__ == "__main__":
    unittest.main()
