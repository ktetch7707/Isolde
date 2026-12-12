#!/usr/bin/python3
"""Run the branded desktop installer from its system-installed launcher."""

import subprocess
import threading
from pathlib import Path

import gi

gi.require_version("Gtk", "4.0")
from gi.repository import Gio, GLib, Gtk


class Installer(Gtk.Application):
    """Keep authorization and package installation separate from the desktop UI."""

    def __init__(self):
        """Read the release identity from the root-owned bootstrap package."""
        super().__init__(application_id="org.isolde.Installer")
        self.files = Path(__file__).resolve().parent
        self.version, self.arch = (self.files / "release").read_text().split()
        self.window = None
        self.state = "ready"

    def do_activate(self):
        """Present one installer window with ordinary keyboard-accessible controls."""
        if self.window:
            self.window.present()
            return
        self.window = Gtk.ApplicationWindow(application=self, title="Install Isolde")
        self.window.set_default_size(500, 310)
        self.window.connect("close-request", lambda *_: self.state == "installing")
        body = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=18)
        for edge in ("top", "bottom", "start", "end"):
            getattr(body, f"set_margin_{edge}")(28)
        self.window.set_child(body)
        brand = Gtk.Label(label="✦  Isolde", xalign=0)
        brand.add_css_class("title-2")
        body.append(brand)
        self.heading = Gtk.Label(xalign=0, wrap=True)
        self.heading.add_css_class("title-1")
        body.append(self.heading)
        self.detail = Gtk.Label(xalign=0, wrap=True)
        self.detail.set_selectable(True)
        body.append(self.detail)
        self.progress = Gtk.Spinner()
        self.progress.set_halign(Gtk.Align.START)
        body.append(self.progress)
        buttons = Gtk.Box(spacing=10, halign=Gtk.Align.END)
        buttons.set_valign(Gtk.Align.END)
        buttons.set_vexpand(True)
        self.cancel = Gtk.Button(label="Close")
        self.cancel.connect("clicked", lambda *_: self.quit())
        buttons.append(self.cancel)
        self.primary = Gtk.Button()
        self.primary.add_css_class("suggested-action")
        self.primary.connect("clicked", self.activate_primary)
        buttons.append(self.primary)
        body.append(buttons)
        self.show_state("ready", "Install Isolde",
                        f"Install Isolde {self.version} on this computer. Ubuntu will ask for administrator authorization.",
                        "Install")
        self.window.present()

    def show_state(self, state, heading, detail, action):
        """Show the next action and move focus to it after a transition."""
        self.state = state
        self.heading.set_text(heading)
        self.detail.set_text(detail)
        busy = state == "installing"
        self.progress.set_visible(busy)
        self.progress.set_spinning(busy)
        self.primary.set_label(action)
        self.primary.set_visible(not busy)
        self.cancel.set_sensitive(not busy)
        if not busy:
            self.primary.grab_focus()

    def activate_primary(self, _button):
        """Start installation on consent, or open the installed application as the desktop user."""
        if self.state == "installed":
            try:
                Gio.Subprocess.new(["/opt/isolde/bin/isolde", "--windowed"], Gio.SubprocessFlags.NONE)
            except GLib.Error:
                self.detail.set_text("Open Isolde (Desktop) from the applications menu, or try again here.")
                return
            self.quit()
        elif self.state != "installing":
            self.show_state("installing", "Installing Isolde",
                            "Approve Ubuntu’s authorization prompt to continue.", "")
            threading.Thread(target=self.install, daemon=True).start()

    def install(self):
        """Run the root-owned signed-update helper and forward only its named progress stages."""
        command = [
            "/usr/bin/pkexec", "--disable-internal-agent", "/usr/bin/python3", "-I",
            str(self.files / "update-appliance.py"), "install", "--type", "desktop",
            "--version", self.version, "--arch", self.arch,
            "--public-key", str(self.files / "isolde-signing-key.pub"),
            "--release-url", f"https://github.com/ktetch7707/Isolde/releases/download/v{self.version}",
        ]
        stages = {
            "ISOLDE_STAGE download": "Downloading Isolde…",
            "ISOLDE_STAGE verify": "Checking the package signature and integrity…",
            "ISOLDE_STAGE install": "Installing Isolde and its dependencies…",
        }
        try:
            with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  text=True, errors="replace") as process:
                for line in process.stdout:
                    if line.strip() in stages:
                        GLib.idle_add(self.detail.set_text, stages[line.strip()])
                result = process.wait()
        except OSError:
            result = 127
        if result == 0:
            status = ("installed", "Isolde is ready", "Open Isolde to begin setup.", "Open Isolde")
        elif result == 126:
            status = ("retry", "Installation canceled", "Select Try again when you’re ready.", "Try again")
        elif result == 127:
            status = ("retry", "Ubuntu couldn’t authorize installation",
                      "Sign in to your Ubuntu desktop and try again.", "Try again")
        else:
            status = ("retry", "Isolde couldn’t be installed",
                      "Check your internet connection and try again. If Ubuntu is updating, wait for it to finish.", "Try again")
        GLib.idle_add(self.show_state, *status)


if __name__ == "__main__":
    raise SystemExit(Installer().run())
