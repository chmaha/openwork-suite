import ctypes, os, subprocess, sys, tempfile, time

plugin = os.path.abspath(sys.argv[1])
display = ":77"
env = dict(os.environ, DISPLAY=display)
env.pop("WAYLAND_DISPLAY", None)

names = ["WM_CHANGE_STATE", "WM_DELETE_WINDOW", "WM_PROTOCOLS", "WM_STATE", "WM_TAKE_FOCUS", "XdndActionAsk", "XdndActionCopy", "XdndActionDescription", "XdndActionLink", "XdndActionList", "XdndActionMove", "XdndActionPrivate", "XdndAware", "XdndDrop", "XdndEnter", "XdndFinished", "XdndLeave", "XdndPosition", "XdndSelection", "XdndStatus", "XdndTypeList", "_KDE_NET_WM_WINDOW_TYPE_OVERRIDE", "_MOTIF_WM_HINTS", "_NET_ACTIVE_WINDOW", "_NET_FRAME_EXTENTS", "_NET_WM_ACTION_CLOSE", "_NET_WM_ACTION_FULLSCREEN", "_NET_WM_ACTION_MINIMIZE", "_NET_WM_ACTION_RESIZE", "_NET_WM_ALLOWED_ACTIONS", "_NET_WM_CM_S0", "_NET_WM_ICON", "_NET_WM_MOVERESIZE", "_NET_WM_PID", "_NET_WM_PING", "_NET_WM_STATE", "_NET_WM_STATE_ABOVE", "_NET_WM_STATE_FULLSCREEN", "_NET_WM_STATE_HIDDEN", "_NET_WM_STATE_MAXIMIZED_HORZ", "_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_SKIP_TASKBAR", "_NET_WM_USER_TIME", "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_COMBO", "_NET_WM_WINDOW_TYPE_NORMAL", "_NET_WORKAREA", "_WIN_HINTS", "_XEMBED", "_XEMBED_INFO", "_XSETTINGS_S0", "_XSETTINGS_SETTINGS"]


class Image(ctypes.Structure):
    _fields_ = [("x", ctypes.c_short), ("y", ctypes.c_short), ("width", ctypes.c_ushort), ("height", ctypes.c_ushort),
                ("xhot", ctypes.c_ushort), ("yhot", ctypes.c_ushort), ("serial", ctypes.c_ulong),
                ("pixels", ctypes.POINTER(ctypes.c_ulong)), ("atom", ctypes.c_ulong), ("name", ctypes.c_char_p)]


def move(*what):
    return subprocess.run(["xdotool", *map(str, what)], env=env, check=True, capture_output=True, text=True).stdout


def spot():
    return tuple(int(v.split(":")[1]) for v in move("getmouselocation").split()[:2])


def run(mode):
    good = True
    folder = tempfile.mkdtemp()
    path = os.path.join(folder, "knob")
    app = subprocess.Popen([plugin, "window", mode, path], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        end = time.time() + 10
        while not os.path.exists(path) and time.time() < end:
            time.sleep(0.1)
        time.sleep(1)

        def knob():
            for _ in range(50):
                words = open(path).read().split()
                if len(words) == 3:
                    return int(words[0]), int(words[1]), float(words[2])
                time.sleep(0.01)

        def seen():
            image = fixes.XFixesGetCursorImage(link).contents
            return any((image.pixels[i] >> 24) & 255 for i in range(image.width * image.height))

        left, top = (150, 60) if mode == "inside" else (0, 0)
        for round, (dx, dy) in enumerate([(0, -4), (0, 6), (3, -9), (0, 25)]):
            if mode == "inside" and round == 2:
                windows = [w for w in move("search", "--onlyvisible", "--name", ".*").split()]
                for w in windows:
                    shape = move("getwindowgeometry", "--shell", w)
                    if "WIDTH=1200" in shape and "HEIGHT=800" in shape:
                        move("windowmove", w, 90, 20)
                        left, top = 90, 20
                time.sleep(0.5)
            x, y, before = knob()
            x, y = x + left + 7, y + top + 3
            move("mousemove", x, y)
            time.sleep(0.2)
            shown = seen()
            move("mousedown", 1)
            time.sleep(0.05)
            for _ in range(40 if round == 3 else 12):
                move("mousemove_relative", "--", dx, dy)
                time.sleep(0.01)
            time.sleep(0.1)
            hidden, turned = not seen(), knob()[2]
            move("mouseup", 1)
            time.sleep(0.2)
            back, again = spot(), seen()
            time.sleep(0.1)
            same = knob()[2] == turned
            ok = shown and hidden and again and back == (x, y) and abs(turned - before) > 0.02 and same
            good = good and ok
            print("ok  " if ok else "FAIL", mode, f"drag {round + 1}: from {(x, y)} to {back}, hidden {hidden}, back in sight {again}, knob {before:.3f} to {turned:.3f}, steady {same}")
    finally:
        app.terminate()
        app.wait()
    return good


server = subprocess.Popen(["Xvfb", display, "-screen", "0", "1500x950x24"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    time.sleep(1)
    x11 = ctypes.CDLL("libX11.so.6")
    fixes = ctypes.CDLL("libXfixes.so.3")
    x11.XOpenDisplay.restype = ctypes.c_void_p
    fixes.XFixesGetCursorImage.restype = ctypes.POINTER(Image)
    fixes.XFixesGetCursorImage.argtypes = [ctypes.c_void_p]
    fixes.XFixesQueryExtension.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
    link = x11.XOpenDisplay(display.encode())
    x11.XInternAtom.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
    for name in names:
        x11.XInternAtom(link, name.encode(), 0)
    x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XSync(link, 0)
    a, b = ctypes.c_int(), ctypes.c_int()
    fixes.XFixesQueryExtension(link, ctypes.byref(a), ctypes.byref(b))
    results = [run("alone"), run("inside")]
finally:
    server.terminate()
    server.wait()
sys.exit(0 if all(results) else 1)
