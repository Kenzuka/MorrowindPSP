#!/usr/bin/env python3
"""Send keyboard input to a running PPSSPP window on X11/XWayland.

Uses libX11 and libXtst through ctypes, so it needs no extra packages. The
window is matched by its title (the PSP EBOOT title is "Morrowind PSP").

Keys follow PPSSPP's default keyboard mapping (controls.ini stores Android
keycodes): Up/Down/Left/Right are the D-pad arrows, Start is space, Select is
Return, Cross is z, Circle is x, Square is a, Triangle is s, L is q, and R is w.

Examples:

    python3 tools/ppsspp_input.py windows
    python3 tools/ppsspp_input.py press "Morrowind PSP" space
    python3 tools/ppsspp_input.py hold "Morrowind PSP" Up 3.0

Use only from a graphical session. This tool does not start PPSSPP.
"""

import ctypes
import subprocess
import sys
import time

DISPLAY = b":0"
X11 = ctypes.CDLL("libX11.so.6")
XTST = ctypes.CDLL("libXtst.so.6")
X11.XOpenDisplay.restype = ctypes.c_void_p
X11.XOpenDisplay.argtypes = [ctypes.c_char_p]
X11.XStringToKeysym.restype = ctypes.c_ulong
X11.XStringToKeysym.argtypes = [ctypes.c_char_p]
X11.XKeysymToKeycode.restype = ctypes.c_ubyte
X11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
X11.XFlush.argtypes = [ctypes.c_void_p]
X11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
X11.XRaiseWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
X11.XSetInputFocus.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_ulong]
XTST.XTestFakeKeyEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]


def open_display():
    display = X11.XOpenDisplay(DISPLAY)
    if not display:
        raise SystemExit("cannot open X display %s" % DISPLAY.decode())
    return display


def window_ids():
    out = subprocess.run(["xprop", "-root", "_NET_CLIENT_LIST"],
                         capture_output=True, text=True).stdout
    return [int(item, 16) for item in out.replace(",", " ").split()
            if item.startswith("0x")]


def window_title(window):
    return subprocess.run(["xprop", "-id", hex(window), "WM_NAME"],
                          capture_output=True, text=True).stdout.strip()


def find_window(display, title):
    del display
    for window in window_ids():
        if title in window_title(window):
            return window
    raise SystemExit("no window titled %r" % title)


def focus(display, window):
    X11.XRaiseWindow(display, window)
    X11.XSetInputFocus(display, window, 1, 0)
    X11.XFlush(display)
    X11.XSync(display, 0)


def set_key(display, name, down):
    code = X11.XKeysymToKeycode(display, X11.XStringToKeysym(name.encode()))
    if code == 0:
        raise SystemExit("unknown key %r" % name)
    XTST.XTestFakeKeyEvent(display, code, 1 if down else 0, 0)
    X11.XFlush(display)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    command = argv[1]
    display = open_display()
    if command == "windows":
        for window in window_ids():
            print(hex(window), window_title(window))
        return 0
    if command == "press" and len(argv) >= 4:
        window = find_window(display, argv[2])
        focus(display, window)
        time.sleep(0.3)
        for name in argv[3:]:
            set_key(display, name, True)
            time.sleep(0.12)
            set_key(display, name, False)
            time.sleep(0.4)
        return 0
    if command == "hold" and len(argv) == 5:
        window = find_window(display, argv[2])
        focus(display, window)
        time.sleep(0.3)
        set_key(display, argv[3], True)
        time.sleep(float(argv[4]))
        set_key(display, argv[3], False)
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
