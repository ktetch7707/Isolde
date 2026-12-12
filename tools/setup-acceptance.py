#!/usr/bin/env python3
"""Walk first-run setup in a disposable profile without changing the VM network."""

import fcntl
import json
import os
from pathlib import Path
import re
import runpy
import socket
import subprocess
import sys
import tempfile
import time

from guide_remote_keys import open_display, send


def run(*args):
    """Bound desktop helper commands so a wedged graphical session fails the case."""
    return subprocess.run(args, check=True, capture_output=True, text=True, timeout=12).stdout


def owned_window(process):
    """Identify the disposable application's X11 window before sending keys."""
    deadline = time.monotonic() + 25
    last_error = ""
    while time.monotonic() < deadline and process.poll() is None:
        # Between profiles, the window manager may briefly have no client list.
        clients = subprocess.run(("wmctrl", "-lp"), capture_output=True, text=True, timeout=4)
        last_error = clients.stderr.strip()
        for line in clients.stdout.splitlines():
            fields = line.split(None, 4)
            if not clients.returncode and len(fields) >= 3 and fields[2] == str(process.pid) and re.fullmatch(r"0x[0-9a-fA-F]+", fields[0]):
                return fields[0]
        time.sleep(.2)
    raise RuntimeError(f"The installed Isolde process did not open a window: {last_error or 'no matching client'}")


def walk(executable, evidence, env, name, keys, capture, *, blocked=False, repeat=False):
    """Capture the visible route and verify whether it committed a setup receipt."""
    profile = evidence / name
    config = profile / "config/Isolde"
    config.mkdir(parents=True)
    receipt = config / "device-setup.json"
    preset_state = config / "home-layout.json"
    before_preview = None
    if blocked:
        receipt.mkdir()
    if repeat:
        receipt.write_text('{"version":1,"step":6,"complete":true}')
    original = receipt.read_bytes() if repeat else None
    (config / "Kodi.conf").write_text("[profiles]\ndefault\\kodi\\autoStart=false\n")
    (config / "Isolde.conf").write_text("[sources]\nautomaticSourcesEnabled=false\n")
    joins = profile / "joins"
    runtime = dict(env, XDG_CONFIG_HOME=str(config.parent), XDG_DATA_HOME=str(profile / "data"),
                   XDG_CACHE_HOME=str(profile / "cache"), ISOLDE_TEST_NETWORK=name, ISOLDE_TEST_JOINS=str(joins))
    command = [str(executable), "--windowed"] + (["--setup"] if repeat else [])
    with (evidence / f"{name}.log").open("w") as log:
        process = subprocess.Popen(command, env=runtime, stdout=log, stderr=log)
        try:
            window = owned_window(process)
            run("wmctrl", "-ia", window)
            time.sleep(2)
            for phase, phase_keys in keys:
                for key in phase_keys:
                    send(runtime, window, key)
                    # Let navigation settle before sending another remote press to a newly shown screen.
                    time.sleep(.30 if key in {"Return", "Escape"} else .12)
                time.sleep(2 if phase == "result" else 1)
                if process.poll() is not None:
                    raise RuntimeError(f"Isolde exited during {name}/{phase}")
                if name == "wired" and phase in {"skins", "preset-first", "preset-preview", "preset-confirm"}:
                    saved = preset_state.read_bytes() if preset_state.is_file() else None
                    if phase == "skins":
                        before_preview = saved
                    elif saved != before_preview:
                        raise RuntimeError("Previewing a preset changed the saved Home layout")
                capture(window, evidence / f"{name}-{phase}.png")
            if repeat and receipt.read_bytes() != original:
                raise RuntimeError("Repeat setup changed the completed receipt")
            if blocked and not receipt.is_dir():
                raise RuntimeError("Session recovery changed the failed destination")
            if not (repeat or blocked) and json.loads(receipt.read_text()).get("complete") is not True:
                raise RuntimeError("The first-run route did not complete")
            if name in {"wired", "wifi"}:
                layout = json.loads((config / "home-layout.json").read_text())
                if name == "wired" and layout.get("activeSkinId") != "builtin-lounge":
                    raise RuntimeError("The selected preset is not active")
                if name == "wifi" and (layout.get("theme", {}).get("surfaceColor") != "#d7d1c7" or
                                       not layout.get("activeSkinId", "").startswith("user-")):
                    raise RuntimeError("The selected theme was not saved as a new active skin")
            expected = "join\n" if name.startswith("join-") else ""
            if (joins.read_text() if joins.is_file() else "") != expected:
                raise RuntimeError(f"Unexpected Wi-Fi request count in {name}")
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)


def network_fixture(evidence):
    """Mock only NetworkManager command output so wired, Wi-Fi, and offline are reproducible."""
    shim = evidence / "nmcli"
    shim.write_text('''#!/bin/sh
case "$*" in
    '-t -f STATE,CONNECTIVITY general')
        case "$ISOLDE_TEST_NETWORK" in offline|join-*) echo 'disconnected:none';; *) echo 'connected:full';; esac ;;
    '-t -f WIFI radio')
        case "$ISOLDE_TEST_NETWORK" in wifi|join-*) echo enabled;; *) echo disabled;; esac ;;
    '-t -f DEVICE,TYPE,STATE,CONNECTION device')
        case "$ISOLDE_TEST_NETWORK" in
            wifi) echo 'wlan0:wifi:connected:Fixture Wi-Fi' ;;
            offline) echo 'wlan0:wifi:disconnected:--' ;;
            join-success) if [ -f "$ISOLDE_TEST_JOINS.connected" ]; then echo 'wlan0:wifi:connected:Fixture Wi-Fi'; else echo 'wlan0:wifi:disconnected:--'; fi ;;
            join-*) echo 'wlan0:wifi:disconnected:--' ;;
            *) echo 'eth0:ethernet:connected:Wired' ;;
        esac ;;
    *'wifi list'*)
        if [ "$ISOLDE_TEST_NETWORK" = wifi ] || [ -f "$ISOLDE_TEST_JOINS.connected" ]; then
            echo '*:Fixture Wi-Fi:80:WPA2'
        else
            echo ':Fixture Wi-Fi:80:WPA2'
        fi ;;
    *'wifi connect'*)
        echo join >> "$ISOLDE_TEST_JOINS"
        case "$ISOLDE_TEST_NETWORK" in
            join-success) sleep 2; touch "$ISOLDE_TEST_JOINS.connected"; exit 0 ;;
            join-rejected) sleep 2; exit 4 ;;
            join-timeout) sleep 2; exit 3 ;;
            join-cancel) exec sleep 20 ;;
            *) exit 4 ;;
        esac ;;
esac
''', encoding="utf-8")
    shim.chmod(0o700)


def main():
    """Run the three connectivity routes, failed save recovery, and repeat launch."""
    if len(sys.argv) != 2 or socket.gethostname() != "isolde-test":
        raise RuntimeError("First-run acceptance is confined to Isolde-Test")
    executable = Path(sys.argv[1]).resolve(strict=True)
    with open("/tmp/isolde-home-components-acceptance.lock", "a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        evidence = Path(tempfile.mkdtemp(prefix="isolde-components-acceptance-setup-"))
        print(f"EVIDENCE {evidence}", flush=True)
        env = dict(os.environ, QT_QPA_PLATFORM="xcb")
        for line in run("systemctl", "--user", "show-environment").splitlines():
            key, _, value = line.partition("=")
            if key in {"DISPLAY", "XAUTHORITY", "XDG_RUNTIME_DIR", "DBUS_SESSION_BUS_ADDRESS"}:
                env[key] = value
        os.environ.update({key: env[key] for key in ("DISPLAY", "XAUTHORITY") if key in env})
        x11, display = open_display(env["DISPLAY"])
        take = runpy.run_path(str(Path(__file__).with_name("home-components-acceptance.py")))["capture_x11_window"]

        def capture(window, path):
            """Read only the owned application's X11 drawable."""
            take(x11, display, int(window, 16), path)

        network_fixture(evidence)
        env["PATH"] = str(evidence) + os.pathsep + env["PATH"]
        routes = ("wired", "wifi", "offline", "blocked", "repeat", "join-success", "join-rejected", "join-timeout", "join-cancel")
        accept_default = ["Return"] * 3
        walk(executable, evidence, env, "wired", [
            ("welcome", []), ("network", ["Return"]), ("skins", ["Return"]),
            ("preset-first", ["Return"]), ("preset-preview", ["Down"]),
            ("preset-confirm", ["Return"]), ("home", ["Return"])], capture)
        walk(executable, evidence, env, "wifi", [
            ("network", ["Return"]), ("layout", ["Return", "Down", "Return"]),
            ("showcase", ["Down", "Return"]), ("launcher", ["Escape", "Down", "Return"]),
            ("dashboard", ["Escape", "Down", "Return"]), ("carousel", ["Escape", "Down", "Return"]),
            ("colors", ["Escape"] + ["Up"] * 4 + ["Return"]),
            ("quick-preview", ["Down", "Return"]), ("quick-back", ["Escape"]),
            ("build", ["Return"]), ("home", ["Return"])], capture)
        walk(executable, evidence, env, "offline", [
            ("network", ["Return"]), ("home", ["Return"] + accept_default),
            ("media", ["Return"])], capture)
        walk(executable, evidence, env, "blocked", [
            ("retry", ["Return"] * 5), ("home", ["Down", "Return"])], capture, blocked=True)
        walk(executable, evidence, env, "repeat", [("guide", []), ("home", ["Escape"])], capture, repeat=True)
        # Use only remote keys to choose a secured network, enter a fixture digit, and select Done.
        begin = [("password", ["Return", "Right", "Return", "Return"]),
                 ("pending", ["Return"] + ["Down"] * 5 + ["Right"] * 6 + ["Return"])]
        for name in routes[5:]:
            if name == "join-success":
                end = [("result", []), ("skin-preview", ["Return"] * 4)]
            elif name == "join-cancel":
                end = [("returned", ["Escape"]), ("skin-preview", ["Escape", "Left"] + ["Return"] * 3)]
            else:
                end = [("result", []), ("retry", ["Return"]),
                       ("skin-preview", ["Escape", "Escape", "Left"] + ["Return"] * 3)]
            walk(executable, evidence, env, name, begin + end + [("home", ["Return"])], capture)
        (evidence / "result.json").write_text(json.dumps({"passed": True, "routes": routes}))


if __name__ == "__main__":
    main()
