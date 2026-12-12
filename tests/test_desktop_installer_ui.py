"""Drive the packaged GTK installer without desktop clicks or administrator credentials."""

import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[1]


class InstallerJourney(unittest.TestCase):
    """Run the real launcher UI with a controlled privileged-process boundary."""

    def test_install_after_cancel_and_open(self):
        """Follow confirmation, cancellation, retry, progress, success and first launch."""
        from gi.repository import Gio, GLib

        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            dist = root / "dist"
            subprocess.run([
                sys.executable, str(ROOT / "tools/build-desktop-installer.py"),
                "--version", "0.0.1.10", "--arch", "amd64", "--output-dir", str(dist),
            ], check=True, timeout=20)
            subprocess.run([
                "dpkg-deb", "-x", str(dist / "install-isolde_0.0.1.10_amd64.deb"), str(root),
            ], check=True, timeout=20)
            script = root / "usr/lib/isolde-installer/desktop-installer.py"
            spec = importlib.util.spec_from_file_location("desktop_installer", script)
            installer = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(installer)

            app = installer.Installer()
            self.assertTrue(app.register())
            app.activate()
            self.addCleanup(app.quit)
            self.addCleanup(app.window.destroy)
            self.assertEqual(app.heading.get_text(), "Install Isolde")
            self.assertEqual(app.primary.get_label(), "Install")

            progress_seen = threading.Event()

            def reported_stages():
                """Keep the fake install busy until the test observes progress on screen."""
                yield "ISOLDE_STAGE download\n"
                progress_seen.wait(timeout=5)
                yield "ISOLDE_STAGE verify\n"
                yield "ISOLDE_STAGE install\n"

            with patch.object(installer.subprocess, "Popen") as popen:
                process = popen.return_value.__enter__.return_value
                process.stdout = iter(())
                process.wait.return_value = 126
                app.primary.emit("clicked")
                self.assertEqual(app.state, "installing")
                self.wait_for(GLib, lambda: app.state == "retry",
                              lambda: f"authorization cancellation, state={app.state}, helper={popen.call_count}")
                self.assertEqual(app.heading.get_text(), "Installation canceled")
                self.assertEqual(app.primary.get_label(), "Try again")

                process.stdout = reported_stages()
                process.wait.return_value = 0
                app.primary.emit("clicked")
                try:
                    self.wait_for(GLib, lambda: "Downloading Isolde" in app.detail.get_text(),
                                  lambda: f"download progress, state={app.state}, text={app.detail.get_text()}")
                    self.assertTrue(app.progress.get_spinning())
                    self.assertFalse(app.primary.get_visible())
                    self.assertFalse(app.cancel.get_sensitive())
                finally:
                    progress_seen.set()
                self.wait_for(GLib, lambda: app.state == "installed",
                              lambda: f"install completion, state={app.state}")
                self.assertEqual(app.heading.get_text(), "Isolde is ready")
                self.assertEqual(app.primary.get_label(), "Open Isolde")
                self.assertEqual(popen.call_count, 2)
                self.assertEqual(popen.call_args.args[0], [
                    "/usr/bin/pkexec", "--disable-internal-agent", "/usr/bin/python3", "-I",
                    str(script.with_name("update-appliance.py")), "install", "--type", "desktop",
                    "--version", "0.0.1.10", "--arch", "amd64", "--public-key",
                    str(script.with_name("isolde-signing-key.pub")), "--release-url",
                    "https://github.com/ktetch7707/Isolde/releases/download/v0.0.1.10",
                ])

            with patch.object(installer.Gio.Subprocess, "new") as launch:
                app.primary.emit("clicked")
                launch.assert_called_once_with(
                    ["/opt/isolde/bin/isolde", "--windowed"], Gio.SubprocessFlags.NONE)

    def wait_for(self, glib, predicate, checkpoint):
        """Pump GTK's event loop until the visible checkpoint or a bounded failure."""
        loop = glib.MainLoop()
        completed = False

        def observe():
            """Exit as soon as GTK has applied the worker's progress notification."""
            nonlocal completed
            if predicate():
                completed = True
                loop.quit()
            return glib.SOURCE_CONTINUE

        poll = glib.timeout_add(20, observe)
        deadline = glib.timeout_add_seconds(5, loop.quit)
        loop.run()
        glib.source_remove(poll)
        if completed:
            glib.source_remove(deadline)
        else:
            self.fail(f"Installer did not reach {checkpoint()}")


def main():
    """Isolate the test display and report missing GUI tools as a CTest skip."""
    if "--isolated-display" in sys.argv:
        sys.argv.remove("--isolated-display")
        unittest.main(verbosity=2)
    tools = ("xvfb-run", "xauth", "dbus-run-session", "dpkg-deb")
    try:
        import gi
        gi.require_version("Gtk", "4.0")
    except (ImportError, ValueError):
        print("Installer UI test requires python3-gi and gir1.2-gtk-4.0.")
        return 77
    if missing := [tool for tool in tools if not shutil.which(tool)]:
        print(f"Installer UI test requires {', '.join(missing)}.")
        return 77
    with tempfile.TemporaryDirectory() as home:
        return subprocess.run([
            "xvfb-run", "-a", "dbus-run-session", "--", sys.executable,
            str(Path(__file__).resolve()), "--isolated-display",
        ], env={**os.environ, "HOME": home, "GDK_BACKEND": "x11", "GTK_A11Y": "none",
                "GIO_USE_VFS": "local"},
            check=False, timeout=55).returncode


if __name__ == "__main__":
    raise SystemExit(main())
