"""Tests for the Isolde update appliance tool (tools/update-appliance.py).

Tests manifest validation, payload staging, and rollback using local files
instead of network downloads. No real release server is contacted.
"""

import hashlib
import importlib.util
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from pathlib import Path

TOOLS_DIR = Path(__file__).resolve().parent.parent / "tools"


def load_update_appliance():
    """Load tools/update-appliance.py as a module despite the hyphen in the filename."""
    spec = importlib.util.spec_from_file_location(
        "update_appliance", TOOLS_DIR / "update-appliance.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def make_payload(tmp_path):
    """Build a minimal valid appliance payload tree."""
    payload = tmp_path / "payload"
    (payload / "bin").mkdir(parents=True)
    (payload / "bin" / "isolde").write_text("fake-isolde-binary")
    (payload / "bin" / "isolde-native-host").write_text("fake-native-host")
    (payload / "bin" / "isolde-recovery").write_text("fake-recovery")
    (payload / "bin" / "config").mkdir()
    (payload / "bin" / "config" / "native-session-bus.conf").write_text("<bus></bus>")
    (payload / "share" / "isolde").mkdir(parents=True)
    return payload


def sign_digest(private_key, digest_file):
    """Sign a file with Ed25519, returning signature bytes."""
    sig_file = digest_file.with_suffix(".sig")
    subprocess.run(
        ["openssl", "pkeyutl", "-sign", "-inkey", str(private_key),
         "-rawin", "-in", str(digest_file), "-out", str(sig_file)],
        check=True, capture_output=True,
    )
    return sig_file


def make_keypair(tmp_path):
    private = tmp_path / "signing-key.pem"
    public = tmp_path / "signing-key.pub"
    subprocess.run(["openssl", "genpkey", "-algorithm", "ED25519", "-out", str(private)],
                   check=True, capture_output=True)
    subprocess.run(["openssl", "pkey", "-in", str(private), "-pubout", "-out", str(public)],
                   check=True, capture_output=True)
    return private, public


def setup_prefix_with_key(tmp_path):
    """Create an install prefix with the public key shipped, and return (prefix, private, public)."""
    prefix = tmp_path / "isolde-appliance"
    prefix.mkdir(parents=True)
    (prefix / "share" / "isolde").mkdir(parents=True)
    private, public = make_keypair(tmp_path)
    shutil.copy2(public, prefix / "share" / "isolde" / "isolde-signing-key.pub")
    return prefix, private, public


def stage_signed_payload(mod, payload, prefix, private):
    """Compute payload digest, sign it, and copy the signature into the prefix."""
    digest = hashlib.sha256()
    for path in sorted(payload.rglob("*")):
        if path.is_file():
            digest.update(str(path.relative_to(payload)).encode() + b"\0")
            digest.update(path.read_bytes())
    digest_file = prefix / "digest.txt"
    digest_file.write_text(digest.hexdigest())
    sig = sign_digest(private, digest_file)
    shutil.copy2(sig, prefix / "payload.sig")
    digest_file.unlink()


class UpdateApplianceTests(unittest.TestCase):

    def test_install_payload_stages_and_activates(self):
        """A signed payload is installed as a content-addressed release."""
        with tempfile.TemporaryDirectory() as td:
            tmp_path = Path(td)
            mod = load_update_appliance()
            prefix, private, public = setup_prefix_with_key(tmp_path)

            payload = make_payload(tmp_path)
            stage_signed_payload(mod, payload, prefix, private)

            release = mod.install_payload(payload, prefix, prefix / "payload.sig", public)
            self.assertTrue(release.is_dir())
            self.assertTrue((prefix / "current").is_symlink())
            self.assertEqual((prefix / "current").resolve(), release)
            self.assertTrue((release / "bin" / "isolde").is_file())

    def test_cli_installs_once_and_updates_signed_release(self):
        """Bootstrap startup once and prove a second signed release reuses it."""
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            prefix, private, public = setup_prefix_with_key(root)
            payload = make_payload(root)
            config = root / "config"
            commands = root / "systemctl.log"
            stubs = root / "stubs"
            stubs.mkdir()
            systemctl = stubs / "systemctl"
            systemctl.write_text('#!/bin/sh\nprintf "%s\\n" "$*" >> "$ISOLDE_TEST_SYSTEMCTL_LOG"\n')
            systemctl.chmod(0o700)
            env = dict(os.environ, XDG_CONFIG_HOME=str(config), ISOLDE_TEST_SYSTEMCTL_LOG=str(commands),
                       PATH=str(stubs) + os.pathsep + os.environ["PATH"])

            def install_version(version, *flags):
                """Sign each version separately so release switches exercise the real verifier."""
                (payload / "bin/isolde").write_text(version)
                stage_signed_payload(load_update_appliance(), payload, prefix, private)
                assets = root / version
                assets.mkdir()
                name = f"isolde-{version}-linux-amd64"
                archive = Path(shutil.make_archive(str(assets / name), "gztar", payload))
                shutil.copy2(prefix / "payload.sig", assets / (archive.name + ".sig"))
                manifest = assets / "update-manifest.json"
                manifest.write_text(json.dumps({
                    "schema": 1, "version": version, "architecture": "amd64", "type": "appliance",
                    "filename": archive.name, "size": archive.stat().st_size,
                    "sha256": hashlib.sha256(archive.read_bytes()).hexdigest(),
                }))
                shutil.move(sign_digest(private, manifest), assets / "update-manifest.sig")
                result = subprocess.run(
                    [sys.executable, str(TOOLS_DIR / "update-appliance.py"), "install", "--prefix", str(prefix),
                     "--release-url", assets.as_uri(), "--version", version, "--arch", "amd64",
                     "--public-key", str(public), *flags], capture_output=True, text=True, timeout=30, env=env)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual((prefix / "current/bin/isolde").read_text(), version)

            install_version("0.0.1.3", "--startup")
            first_release = (prefix / "current").resolve()
            service = config / "systemd/user/isolde.service"
            original_service = service.read_text()
            self.assertIn(str(prefix / "current/bin/isolde"), original_service)
            recovery = (config / "systemd/user/isolde-recovery.service").read_text()
            self.assertIn(f'--prefix "{prefix}" --ui "{first_release / "bin/isolde-recovery"}"', recovery)
            self.assertEqual(commands.read_text().splitlines(), [
                "--user daemon-reload", "--user enable isolde.service", "--user is-enabled --quiet isolde.service",
            ])
            (config / "profile-marker").write_text("keep my setup")
            original_commands = commands.read_text()

            install_version("0.0.1.4")
            self.assertEqual((prefix / "previous").resolve(), first_release)
            self.assertEqual(service.read_text(), original_service)
            self.assertEqual(commands.read_text(), original_commands)
            self.assertEqual((config / "profile-marker").read_text(), "keep my setup")

    def test_install_payload_rejects_unsigned(self):
        """A payload without a valid signature is rejected."""
        with tempfile.TemporaryDirectory() as td:
            tmp_path = Path(td)
            mod = load_update_appliance()
            prefix, private, public = setup_prefix_with_key(tmp_path)

            payload = make_payload(tmp_path / "unsigned-payload")
            bad_sig = tmp_path / "bad.sig"
            bad_sig.write_bytes(b"\x00" * 64)
            with self.assertRaises(RuntimeError):
                mod.install_payload(payload, prefix, bad_sig, public)

    def test_rollback_switches_to_previous(self):
        """Rollback exchanges current and previous release links."""
        with tempfile.TemporaryDirectory() as td:
            tmp_path = Path(td)
            mod = load_update_appliance()
            prefix, private, public = setup_prefix_with_key(tmp_path)

            payload1 = make_payload(tmp_path / "payload1")
            stage_signed_payload(mod, payload1, prefix, private)
            release1 = mod.install_payload(payload1, prefix, prefix / "payload.sig", public)

            payload2 = make_payload(tmp_path / "payload2")
            # Make payload2 different so it gets a different content-addressed digest.
            (payload2 / "bin" / "extra-file").write_text("extra-content-42")
            stage_signed_payload(mod, payload2, prefix, private)
            release2 = mod.install_payload(payload2, prefix, prefix / "payload.sig", public)

            self.assertEqual((prefix / "current").resolve(), release2)
            self.assertEqual((prefix / "previous").resolve(), release1)

            result = subprocess.run(
                [sys.executable, str(TOOLS_DIR / "update-appliance.py"), "rollback", "--prefix", str(prefix)],
                capture_output=True, text=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual((prefix / "current").resolve(), release1)
            self.assertEqual((prefix / "previous").resolve(), release2)

    def test_desktop_update_verifies_before_invoking_apt(self):
        """Exercise the published desktop manifest and reject tampered bytes before APT."""
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            private, public = make_keypair(root)
            package = root / "isolde_0.0.1.3_amd64.deb"
            package.write_bytes(b"verified desktop payload")
            manifest = root / "update-desktop-amd64.json"
            manifest.write_text(json.dumps({
                "schema": 1, "version": "0.0.1.3", "architecture": "amd64", "type": "desktop",
                "filename": package.name, "size": package.stat().st_size,
                "sha256": hashlib.sha256(package.read_bytes()).hexdigest(),
            }))
            sign_digest(private, manifest)
            mod = load_update_appliance()
            actual_run = mod.run
            installs = []

            def capture_install(*args, **kwargs):
                """Capture only the package manager call while running the real signature verifier."""
                if args[0] == "/usr/bin/apt-get":
                    installs.append(Path(args[-1]).read_bytes())
                else:
                    return actual_run(*args, **kwargs)

            argv = ["update-appliance.py", "install", "--type", "desktop",
                    "--prefix", str(root / "unused-appliance"), "--release-url", root.as_uri(),
                    "--version", "0.0.1.3", "--arch", "amd64", "--public-key", str(public)]
            with patch.object(sys, "argv", argv), patch.object(mod.os, "geteuid", return_value=0), \
                 patch.object(mod, "run", side_effect=capture_install):
                mod.main()
                self.assertEqual(installs, [b"verified desktop payload"])
                self.assertFalse((root / "unused-appliance").exists())
                package.write_bytes(b"tampered desktop payload")
                with self.assertRaisesRegex(RuntimeError, "SHA-256"):
                    mod.main()
                self.assertEqual(len(installs), 1)

    def test_bootstrap_packages_a_terminal_free_launcher_and_trusted_helper(self):
        """Verify the release bootstrap contains its fixed package helper and public key."""
        if not shutil.which("dpkg-deb"):
            self.skipTest("dpkg-deb is required to inspect the Ubuntu package")
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            subprocess.run([sys.executable, str(TOOLS_DIR / "build-desktop-installer.py"),
                            "--version", "0.0.1.3", "--arch", "amd64", "--output-dir", str(root)],
                           check=True, capture_output=True, timeout=30)
            package = root / "install-isolde_0.0.1.3_amd64.deb"
            extracted = root / "contents"
            subprocess.run(["dpkg-deb", "-x", str(package), str(extracted)],
                           check=True, capture_output=True, timeout=30)
            files = extracted / "usr/lib/isolde-installer"
            launcher = extracted / "usr/share/applications/org.isolde.Installer.desktop"
            self.assertIn("Terminal=false", launcher.read_text())
            self.assertIn("Exec=/usr/bin/python3 -I /usr/lib/isolde-installer/desktop-installer.py",
                          launcher.read_text())
            self.assertEqual((files / "release").read_text(), "0.0.1.3 amd64\n")
            self.assertEqual((files / "isolde-signing-key.pub").read_bytes(),
                             (TOOLS_DIR / "isolde-signing-key.pub").read_bytes())
            self.assertEqual((files / "update-appliance.py").read_bytes(),
                             (TOOLS_DIR / "update-appliance.py").read_bytes())

    def test_payload_digest_is_deterministic(self):
        """The same payload tree always hashes to the same digest."""
        with tempfile.TemporaryDirectory() as td:
            tmp_path = Path(td)
            mod = load_update_appliance()
            payload1 = make_payload(tmp_path / "p1")
            payload2 = make_payload(tmp_path / "p2")
            d1 = mod.payload_digest(payload1)
            d2 = mod.payload_digest(payload2)
            self.assertEqual(d1, d2)
            self.assertEqual(len(d1), 64)


if __name__ == "__main__":
    unittest.main()
