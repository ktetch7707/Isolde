#!/ usr / bin / env python3
"""Non-destructive Ubuntu bootstrap and per-user release installation.

No disk formatting, autologin changes, sudoers rules or security-policy changes.
System dependencies are an explicit, separately privileged operation.
"""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

DEPENDENCIES = [
    "build-essential", "cmake", "ninja-build", "qt6-base-dev", "qt6-multimedia-dev", "qt6-serialport-dev",
    "qt6-declarative-dev", "qt6-webengine-dev", "qt6-webchannel-dev",
    "libqt6sql6-sqlite",
    "qml6-module-qtquick", "qml6-module-qtquick-window", "qml6-module-qtquick-controls",
    "qml6-module-qtquick-layouts", "qml6-module-qtquick-templates", "qml6-module-qtqml-workerscript",
    "qml6-module-qtwebengine", "qml6-module-qtwebchannel", "qml6-module-qtquick-dialogs", "qml6-module-qtmultimedia",
    "bubblewrap", "dbus-daemon", "libglib2.0-bin", "python3", "pkexec",
    "network-manager", "pulseaudio-utils", "wireplumber", "pipewire-pulse", "wmctrl",
    "kodi", "ffmpeg", "openssl", "gstreamer1.0-tools", "gstreamer1.0-plugins-base", "gstreamer1.0-plugins-good",
    "gstreamer1.0-plugins-bad", "gstreamer1.0-libav", "gstreamer1.0-gl",
]


def run(*args, check=True, **kwargs):
    return subprocess.run(args, check=check, **kwargs)


def ubuntu_supported():
    values = dict(line.split("=", 1) for line in Path("/etc/os-release").read_text().splitlines() if "=" in line)
    return values.get("ID", "").strip('"') == "ubuntu" and values.get("VERSION_ID", "").strip('"') == "26.04"


def atomic_text(path, text, mode=0o600):
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, name = tempfile.mkstemp(dir=path.parent, prefix=".isolde-")
    try:
        with os.fdopen(fd, "w") as output:
            output.write(text)
        os.chmod(name, mode)
        os.replace(name, path)
    finally:
        if os.path.exists(name):
            os.unlink(name)


def set_link(path, target):
#Unique temp name; never unlink an existing user's current/previous directory.
    with tempfile.TemporaryDirectory(dir=path.parent, prefix=".link-") as scratch:
        temporary = Path(scratch) / "link"
        temporary.symlink_to(target)
        os.replace(temporary, path)


def checked_release(prefix, name):
    link = prefix / name
    if not link.is_symlink():
        if link.exists():
            raise RuntimeError(f"Refusing to replace non-symlink: {link}")
        return None
    resolved = link.resolve(strict=True)
    if resolved.parent != (prefix / "releases").resolve() or not (resolved / "bin/isolde").is_file():
        raise RuntimeError(f"Invalid release link: {link}")
    return resolved


def payload_digest(payload):
    digest = hashlib.sha256()
    for path in sorted(payload.rglob("*")):
        if path.is_file():
            digest.update(str(path.relative_to(payload)).encode() + b"\0")
            digest.update(path.read_bytes())
    return digest.hexdigest()


def verify_payload_signature(payload, signature_path, public_key):
    signature_path = Path(signature_path).absolute()
    if signature_path.is_symlink() or not signature_path.is_file() or signature_path.stat().st_size != 64:
        raise RuntimeError("Payload lacks a trusted signature")
    public_key = Path(public_key).absolute()
    if public_key.is_symlink() or not public_key.is_file():
        raise RuntimeError("Trusted signing key is missing")
    descriptor, name = tempfile.mkstemp(prefix=".isolde-digest-", dir=payload.parent)
    os.close(descriptor)
    digest_file = Path(name)
    try:
        digest_file.write_text(payload_digest(payload))
        result = run("openssl", "pkeyutl", "-verify", "-pubin", "-inkey", str(public_key),
            "-rawin", "-in", str(digest_file), "-sigfile", str(signature_path),
            capture_output=True, text=True, timeout=30, check=False)
        if result.returncode:
            raise RuntimeError("Payload signature does not match trusted signing key")
    finally:
        digest_file.unlink(missing_ok=True)


def install_payload(payload, prefix, signature=None, public_key=None):
    for relative in ("bin/isolde", "bin/isolde-native-host", "bin/isolde-recovery", "bin/config/native-session-bus.conf"):
        if not (payload / relative).is_file():
            raise RuntimeError(f"Incomplete build: missing {relative}")
    files = sorted(payload.rglob("*"))
    if any(path.is_symlink() for path in files):
        raise RuntimeError("Release payload must not contain symlinks")
    if signature is not None:
        verify_payload_signature(payload, signature, public_key or Path(__file__).with_name("isolde-signing-key.pub"))
    prefix.mkdir(parents=True, exist_ok=True)
    current = checked_release(prefix, "current")
    checked_release(prefix, "previous")
    releases = prefix / "releases"
    releases.mkdir(exist_ok=True)
    digest = payload_digest(payload)
    release = releases / digest[:24]
    if not release.exists():
        with tempfile.TemporaryDirectory(dir=releases, prefix=".staging-") as scratch:
            staged = Path(scratch) / "payload"
            shutil.copytree(payload, staged)
            staged.rename(release)
    install_desktop_identity(prefix)
    if current != release:
        if current:
            set_link(prefix / "previous", current)
        set_link(prefix / "current", release)
    return release


def install_desktop_identity(prefix):
    executable = str(prefix / "current/bin/isolde").replace("\\", "\\\\").replace('"', '\\"').replace("`", "\\`").replace("$", "\\$").replace("%", "%%")
    entry = f'[Desktop Entry]\nType=Application\nName=Isolde\nExec="{executable}"\nTerminal=false\n'
    atomic_text(prefix.parent / "applications/org.isolde.Isolde.desktop", entry)
    atomic_text(prefix.parent / "applications/isolde.desktop", entry+"NoDisplay=true\n")


def rollback(prefix):
    previous = checked_release(prefix, "previous")
    current = checked_release(prefix, "current")
    if previous is None or current is None:
        raise RuntimeError("No previous release is available. Profiles have not been changed.")
    set_link(prefix / "current", previous)
    set_link(prefix / "previous", current)


# Keep startup pointed at the stable install root so updates only switch the current release link.
def install_startup(prefix, config):
    release = checked_release(prefix, "current")
    if release is None or not (release / "bin/isolde-recovery").is_file():
        raise RuntimeError("Install a release with the recovery executable before enabling startup")
#systemd specifier expansion must not reinterpret user path characters.
    executable = str(prefix / "current/bin/isolde").replace("%", "%%").replace("\\", "\\\\").replace('"', '\\"')
    display_waiter = str(prefix / "support/wait-for-display.py").replace("%", "%%").replace("\\", "\\\\").replace('"', '\\"')
    unit = f'''[Unit]
Description=Isolde living-room interface
PartOf=graphical-session.target
StartLimitIntervalSec=60
StartLimitBurst=3
OnFailure=isolde-recovery.service

[Service]
Type=simple
ExecStart=/usr/bin/python3 "{display_waiter}" --executable "{executable}"
Restart=always
RestartSec=5
TimeoutStopSec=10
KillMode=control-group

[Install]
WantedBy=graphical-session.target
'''
    atomic_text(config / "systemd/user/isolde.service", unit)
    support = prefix / "support"
    for filename in ("install-appliance.py", "recovery-controller.py", "wait-for-display.py"):
        atomic_text(support / filename, Path(__file__).with_name(filename).read_text())
    # Quote paths without letting systemd expand percent specifiers.
    def unit_quote(path):
        return '"' + str(path).replace("%", "%%").replace("\\", "\\\\").replace('"', '\\"') + '"'
#Pin recovery to the installed release, not 'current' : rollback must not
#remove the recovery executable when the previous release predates it.
    recovery_unit = f'''[Unit]
Description=Isolde on-screen recovery
PartOf=graphical-session.target

[Service]
Type=simple
ExecStart=/usr/bin/python3 {unit_quote(support / 'recovery-controller.py')} --prefix {unit_quote(prefix)} --ui {unit_quote(release / 'bin/isolde-recovery')}
Restart=no
TimeoutStopSec=5
KillMode=control-group
'''
    atomic_text(config / "systemd/user/isolde-recovery.service", recovery_unit)
#Import the real graphical session, never hard - code a display or uid.
    launcher = prefix / "start-session.sh"
    atomic_text(launcher, '''#!/bin/sh
set -eu
systemctl --user stop isolde-recovery.service
systemctl --user import-environment DISPLAY WAYLAND_DISPLAY XAUTHORITY XDG_SESSION_TYPE XDG_CURRENT_DESKTOP
systemctl --user reset-failed isolde.service
exec systemctl --user start isolde.service
''', 0o700)
    desktop_path = str(launcher).replace("\\", "\\\\").replace('"', '\\"').replace("`", "\\`").replace("$", "\\$").replace("%", "%%")
    desktop_entry = f'''[Desktop Entry]
Type=Application
Name=Isolde
Exec="{desktop_path}"
Terminal=false
X-GNOME-Autostart-enabled=true
'''
    atomic_text(config / "autostart/isolde.desktop", desktop_entry)
#A stable desktop identity is required by the compositor's global-shortcut
#permission portal.This is an Isolde launcher, not an OS shortcut change.
    install_desktop_identity(prefix)


def enable_startup():
#Enable for future graphical logins without interrupting a running app.
#Keep the desktop launcher as an environment - import fallback as well.
    run("systemctl", "--user", "daemon-reload")
    run("systemctl", "--user", "enable", "isolde.service")
    run("systemctl", "--user", "is-enabled", "--quiet", "isolde.service")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["plan", "check", "dependencies", "install", "rollback"])
    parser.add_argument("--source", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--prefix", type=Path, default=Path.home() / ".local/share/isolde-appliance")
    parser.add_argument("--startup", action="store_true", help="Start at graphical login and recover from crashes")
    parser.add_argument("--build-dir", type=Path, help="Reuse a CMake build directory (default: build-appliance)")
    parser.add_argument("--without-default-apps", action="store_true", help="Explicitly omit native default-app downloads and first-install activation")
    parser.add_argument("--android", action="store_true", help="Provision the Android runtime and verified SmartTube package during dependencies setup")
    parser.add_argument("--android-software-rendering", action="store_true", help="Use the Android software renderer for a VM; requires --android")
    parser.add_argument("--signature", type=Path, help="Trusted payload signature file (64-byte raw signature)")
    parser.add_argument("--public-key", type=Path, help="Trusted signing public key (defaults to packaged isolde-signing-key.pub)")
    args = parser.parse_args()
    if args.android_software_rendering and not args.android:
        parser.error("--android-software-rendering requires --android")
    if args.action == "plan":
        print("Target: Ubuntu 26.04; existing desktop and user preserved.")
        print("Dependencies: " + " ".join(DEPENDENCIES))
        print(f"Build, test, stage release, atomically activate under {args.prefix}.")
        print("Optional --startup: user service + graphical autostart. No automatic login, disk erase or reboot.")
        if args.android: print("Android: signed Waydroid repository, Vanilla images and verified SmartTube APK; profile installation and launch are separate gates.")
        return
    if sys.platform != "linux" or not ubuntu_supported():
        raise RuntimeError("This installer currently supports Ubuntu 26.04 only.")
    if args.action == "check":
        run("apt-get", "-s", "install", *DEPENDENCIES)
        return
    if args.action == "dependencies":
        if os.geteuid() != 0:
            raise RuntimeError("Run only the dependencies action with sudo.")
        run("apt-get", "update")
        run("apt-get", "install", "-y", *DEPENDENCIES)
        if not args.without_default_apps:
            run(sys.executable, str(args.source.resolve()/"tools/provision-default-apps.py"), "system", "--source", str(args.source.resolve()))
        if args.android:
            run(sys.executable, str(args.source.resolve()/"tools/provision-android.py"), "--source", str(args.source.resolve()),
                *(["--software-rendering"] if args.android_software_rendering else []))
        return
    if os.geteuid() == 0:
        raise RuntimeError("Build/install as the regular Isolde user, not root.")
    prefix = args.prefix.expanduser().absolute()
    import fcntl
    prefix.mkdir(parents=True, exist_ok=True)
    lock = (prefix / ".install.lock").open("a")
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        raise RuntimeError("Another installation is already using this destination.")
    if args.action == "rollback":
        rollback(prefix)
        print("Previous application release selected. Restart Isolde to use it; profile data is unchanged.")
        return
    source = args.source.resolve(strict=True)
    build = args.build_dir.resolve() if args.build_dir else source / "build-appliance"
    configure = ["cmake", "-S", str(source), "-B", str(build), "-G", "Ninja", "-DBUILD_TESTING=ON"]
    if not args.build_dir:
        configure.append("-DCMAKE_BUILD_TYPE=Release")
    run(*configure)
    run("cmake", "--build", str(build), "--parallel", "2")
    test_env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software")
    run("ctest", "--test-dir", str(build), "--output-on-failure", env=test_env)
    with tempfile.TemporaryDirectory(prefix="isolde-install-") as directory:
        payload = Path(directory)
        run("cmake", "--install", str(build), "--prefix", str(payload))
        release = install_payload(payload, prefix, signature=args.signature, public_key=args.public_key)
    if args.startup:
        config = Path(os.environ.get("XDG_CONFIG_HOME", str(Path.home() / ".config")))
        install_startup(prefix, config)
        enable_startup()
    if not args.without_default_apps:
        config = Path(os.environ.get("XDG_CONFIG_HOME", str(Path.home()/".config"))) / "Isolde"
        if not (config / "default-apps-completed.json").exists():
            run(sys.executable, str(source/"tools/provision-default-apps.py"), "activate", "--source", str(source))
    run(sys.executable, str(source/"tools/provision-android.py"), "--source", str(source), "--activate-if-configured")
    print(f"Installed and tested: {release}. Existing running app was not interrupted.")
    print(f"Launch: {prefix / 'current/bin/isolde'}")


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, OSError, subprocess.CalledProcessError) as error:
        sys.exit(f"Isolde installation stopped: {error}")
