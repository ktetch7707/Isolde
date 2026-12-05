"""Present or minimize the unique Kodi X11/XWayland window."""

import ctypes
import subprocess
import sys
import time


class ActivationEvent(ctypes.Structure):
    """Represent the window manager's EWMH activation request."""
    _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong), ("send_event", ctypes.c_int),
                ("display", ctypes.c_void_p), ("window", ctypes.c_ulong), ("message_type", ctypes.c_ulong),
                ("format", ctypes.c_int), ("data", ctypes.c_long * 5)]


class XEvent(ctypes.Union):
    """Allocate the full native event buffer expected by XSendEvent."""
    _fields_ = [("activation", ActivationEvent), ("padding", ctypes.c_long * 24)]


def inventory():
    """Resolve Kodi's current XID because fullscreen can recreate its window."""
    result = subprocess.run(["wmctrl", "-lx"], capture_output=True, text=True, timeout=2, check=True)
    return [
        int(fields[0], 16)
        for line in result.stdout.splitlines()
        if len(fields := line.split()) >= 3 and fields[2].lower() == "kodi.kodi"
    ]


def wait_for_kodi(deadline):
    """Allow a bounded wait for Kodi to map its native window."""
    ids = inventory()
    while not ids and time.monotonic() < deadline:
        time.sleep(0.1)
        ids = inventory()
    return ids


def minimize(window_id):
    """Iconify the selected window so Kodi can keep its existing session."""
    x11 = ctypes.CDLL("libX11.so.6")
    x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
    x11.XOpenDisplay.restype = ctypes.c_void_p
    x11.XDefaultScreen.argtypes = [ctypes.c_void_p]
    x11.XIconifyWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int]
    x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
    display = x11.XOpenDisplay(None)
    if not display:
        return 4
    try:
        if not x11.XIconifyWindow(display, window_id, x11.XDefaultScreen(display)):
            return 5
        x11.XSync(display, False)
    finally:
        x11.XCloseDisplay(display)
    return 0


def activate(deadline):
    """Wait for the window manager to acknowledge focus, including a replacement XID."""
    while time.monotonic() < deadline:
        ids = inventory()
        if len(ids) != 1:
            if ids:
                return False
            time.sleep(0.1)
            continue
        window_id = ids[0]
        subprocess.run(["wmctrl", "-i", "-a", hex(window_id)], timeout=2, check=True)
        time.sleep(0.15)
        result = subprocess.run(["xprop", "-root", "_NET_ACTIVE_WINDOW"], capture_output=True,
                                text=True, timeout=2, check=True)
        value = result.stdout.rsplit(" ", 1)[-1].strip()
        if value.startswith("0x") and int(value, 16) == window_id:
            return True
        request_activation(window_id, int(value, 16) if value.startswith("0x") else 0)
    return False


def request_activation(window_id, current_window):
    """Ask the compositor as the shell that owns the explicit playback transition."""
    x11 = ctypes.CDLL("libX11.so.6")
    x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
    x11.XOpenDisplay.restype = ctypes.c_void_p
    x11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
    x11.XDefaultRootWindow.restype = ctypes.c_ulong
    x11.XInternAtom.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
    x11.XInternAtom.restype = ctypes.c_ulong
    x11.XSendEvent.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_long, ctypes.POINTER(XEvent)]
    x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
    display = x11.XOpenDisplay(None)
    if not display:
        return
    try:
        root = x11.XDefaultRootWindow(display)
        event = XEvent()
        event.activation = ActivationEvent(type=33, display=display, window=window_id,
                                           message_type=x11.XInternAtom(display, b"_NET_ACTIVE_WINDOW", 0),
                                           format=32, data=(ctypes.c_long * 5)(2, 0, current_window, 0, 0))
        x11.XSendEvent(display, root, 0, (1 << 19) | (1 << 20), ctypes.byref(event))
        x11.XSync(display, 0)
    finally:
        x11.XCloseDisplay(display)


def main():
    """Operate only when exactly one Kodi window owns the requested action."""
    if len(sys.argv) != 2 or sys.argv[1] not in ("show", "hide"):
        return 2
    show = sys.argv[1] == "show"
    deadline = time.monotonic() + 3
    ids = wait_for_kodi(deadline) if show else inventory()
    if len(ids) != 1:
        return 3
    if not show:
        return minimize(ids[0])

    window = hex(ids[0])
    subprocess.run(["wmctrl", "-i", "-a", window], timeout=2, check=True)
    subprocess.run(["wmctrl", "-i", "-r", window, "-b", "add,fullscreen"], timeout=2, check=True)
    time.sleep(0.2)
    return 0 if activate(deadline) else 3


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.SubprocessError):
        sys.exit(1)
