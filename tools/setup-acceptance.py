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
    while time.monotonic() < deadline and process.poll() is None:
        for line in run("wmctrl", "-lp").splitlines():
            fields = line.split(None, 4)
            if len(fields) >= 3 and fields[2] == str(process.pid) and re.fullmatch(r"0x[0-9a-fA-F]+", fields[0]):
                return fields[0]
        time.sleep(.2)
    raise RuntimeError("The installed Isolde process did not open a window")


def walk(executable, evidence, env, name, keys, capture, *, blocked=False, repeat=False):
    """Capture the visible route and verify whether it committed a setup receipt."""
    profile = evidence / name
    config = profile / "config/Isolde"
    config.mkdir(parents=True)
    receipt = config / "device-setup.json"
    if blocked:
        receipt.mkdir()
    if repeat:
        receipt.write_text('{"version":1,"step":6,"complete":true}')
    original = receipt.read_bytes() if repeat else None
    (config / "Kodi.conf").write_text("[profiles]\ndefault\\kodi\\autoStart=false\n")
    (config / "Isolde.conf").write_text("[sources]\nautomaticSourcesEnabled=false\n")
    runtime = dict(env, XDG_CONFIG_HOME=str(config.parent), XDG_DATA_HOME=str(profile / "data"),
                   XDG_CACHE_HOME=str(profile / "cache"), ISOLDE_TEST_NETWORK=name)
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
                time.sleep(1)
                if process.poll() is not None:
                    raise RuntimeError(f"Isolde exited during {name}/{phase}")
                capture(window, evidence / f"{name}-{phase}.png")
            if repeat and receipt.read_bytes() != original:
                raise RuntimeError("Repeat setup changed the completed receipt")
            if blocked and not receipt.is_dir():
                raise RuntimeError("Session recovery changed the failed destination")
            if not (repeat or blocked) and json.loads(receipt.read_text()).get("complete") is not True:
                raise RuntimeError("The first-run route did not complete")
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
        case "$ISOLDE_TEST_NETWORK" in offline) echo 'disconnected:none';; *) echo 'connected:full';; esac ;;
    '-t -f WIFI radio')
        case "$ISOLDE_TEST_NETWORK" in wifi) echo enabled;; *) echo disabled;; esac ;;
    '-t -f DEVICE,TYPE,STATE,CONNECTION device')
        case "$ISOLDE_TEST_NETWORK" in
            wifi) echo 'wlan0:wifi:connected:Fixture Wi-Fi' ;;
            offline) echo 'wlan0:wifi:disconnected:--' ;;
            *) echo 'eth0:ethernet:connected:Wired' ;;
        esac ;;
    *'wifi list'*) echo '*:Fixture Wi-Fi:80:WPA2' ;;
    *'wifi connect'*) printf '%s\n' 'Unexpected network change' >&2; exit 4 ;;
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
        routes = ("wired", "wifi", "offline", "blocked", "repeat")
        walk(executable, evidence, env, "wired", [("welcome", []), ("home", ["Return"])], capture)
        for name in ("wifi", "offline"):
            walk(executable, evidence, env, name, [("network", ["Down", "Return"]), ("home", ["Return"])], capture)
        walk(executable, evidence, env, "blocked", [("retry", ["Return"]), ("home", ["Down", "Return"])], capture, blocked=True)
        walk(executable, evidence, env, "repeat", [("guide", []), ("home", ["Escape"])], capture, repeat=True)
        (evidence / "result.json").write_text(json.dumps({"passed": True, "routes": routes}))


if __name__ == "__main__":
    main()
