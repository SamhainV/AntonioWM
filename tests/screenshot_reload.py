"""Run from repository root with a host DISPLAY. Input goes only to private Xephyr."""
import ctypes as c
import os
from pathlib import Path
import signal
import struct
import subprocess as sp
import sys
import tempfile
import time


def wait(check):
    for _ in range(120):
        if check():
            return
        time.sleep(.04)
    raise RuntimeError(check)


def check_session(home, env):
    x = c.CDLL("libX11.so.6")
    xt = c.CDLL("libXtst.so.6")
    x.XOpenDisplay.restype = c.c_void_p
    display = c.c_void_p(x.XOpenDisplay(env["DISPLAY"].encode()))
    assert display.value

    def key(*symbols):
        for down in (1, 0):
            for name in symbols if down else reversed(symbols):
                code = x.XKeysymToKeycode(display, x.XStringToKeysym(name.encode()))
                assert code
                xt.XTestFakeKeyEvent(display, code, down, 0)
        x.XSync(display, 0)
        time.sleep(.15)

    def move(a, b):
        xt.XTestFakeMotionEvent(display, -1, a, b, 0)
        x.XSync(display, 0)
        time.sleep(.12)

    def output(*args):
        return sp.check_output(args, env=env, timeout=3)

    def generation(n):
        return output("xprop", "-root", "_ANTONIOWM_POPUP_GENERATION").strip().endswith(
            f" = {n}".encode())

    cfg = home / "config"
    base = "autostart.count=1\nautostart.1.command=echo start >> $HOME/starts\n"
    base += ("system.reboot.command=\nsystem.poweroff.command=\n"
             "system_menu.show_lock=false\nsystem_menu.show_suspend=false\n"
             "system_menu.show_hibernate=false\n")
    base += ("desktop.count=1\ntaskbar.launcher_count=1\nlauncher.1.label=Test\n"
             "launcher.1.command=touch $HOME/clicked\n")
    cfg.write_text(base)
    env["ANTONIOWM_CONFIG"] = str(cfg)
    wm = sp.Popen(sys.argv[1:] or ["./antoniowm"], env=env)
    try:
        wait(lambda: generation(1))
        with sp.Popen(["tests/awm-tray-client", "icon", str(home/"id"), str(home/"log"),
                       "Tray", "22"], env=env) as tray:
            try:
                wait(lambda: (home/"log").exists() and
                     "embedded-container" in (home/"log").read_text())
            finally:
                tray.terminate()
        for pos in (190, 40):
            move(pos, 786)
            for down in (1, 0):
                xt.XTestFakeButtonEvent(display, 1, down, 0)
            x.XSync(display, 0)
            time.sleep(.2)
        assert (home/"clicked").exists()
        assert b"AntonioWM System" in output("xwininfo", "-root", "-tree")
        for i, layout in enumerate(("spotlight", "launchpad", "hybrid"), 2):
            cfg.write_text(base + f"popup.layout={layout}\nterminal=touch $HOME/terminal\n"
                           "screenshot.command=maim -s | xclip -selection clipboard -t image/png -i\n")
            if i == 2:
                key("Down")
                key("Down")
                key("Return")
            else:
                wm.send_signal(signal.SIGHUP)
            wait(lambda: generation(i))
            key("Super_L", "space")
            assert b"AntonioWM Launcher" in output("xwininfo", "-root", "-tree")
            key("Escape")
        move(100, 100)
        key("Caps_Lock")
        key("Num_Lock")
        key("Control_L", "Shift_L", "Print")
        time.sleep(.45)
        xt.XTestFakeButtonEvent(display, 1, 1, 0)
        move(100, 100)
        move(200, 150)
        move(300, 220)
        xt.XTestFakeButtonEvent(display, 1, 0, 0)
        x.XSync(display, 0)
        time.sleep(.5)
        png = output("xclip", "-selection", "clipboard", "-t", "image/png", "-o")
        assert png.startswith(b"\x89PNG\r\n\x1a\n")
        size = struct.unpack(">II", png[16:24])
        print("CLIPBOARD image/png", size, flush=True)
        sp.run(["convert", "png:-", "null:"], input=png, check=True, env=env)
        assert size in ((201, 121), (200, 120)), size
        key("Num_Lock")
        key("Caps_Lock")
        key("Super_L", "space")
        key("Super_L", "Return")
        wait(lambda: (home / "terminal").exists())
        assert (home / "starts").read_text() == "start\n"
        cfg.write_text(base + "screenshot.command=touch $HOME/selected\n")
        wm.send_signal(signal.SIGHUP)
        wait(lambda: generation(5))
        key("Super_L", "space")
        key("Control_L", "Shift_L", "Print")
        wait(lambda: (home / "selected").exists())
        print("PASS tray, panel, menu, screenshot reload, terminal, three launchers, single autostart")
    finally:
        wm.terminate()
        wm.wait(timeout=5)
        x.XCloseDisplay(display)


with tempfile.TemporaryDirectory() as tmp:
    home = Path(tmp)
    auth = home / "auth"
    auth.touch(mode=0o600)
    display_name = ":197"
    assert not Path("/tmp/.X11-unix/X197").exists()
    sp.run(["xauth", "-f", str(auth), "add", display_name, ".", os.urandom(16).hex()], check=True)
    server = sp.Popen(["Xephyr", display_name, "-auth", str(auth), "-noreset",
                       "-no-host-grab", "-nolisten", "tcp", "-screen", "1280x800"])
    try:
        env = dict(os.environ, HOME=tmp, DISPLAY=display_name, XAUTHORITY=str(auth),
                   XDG_CONFIG_HOME=tmp, XDG_DATA_HOME=tmp, XDG_RUNTIME_DIR=tmp,
                   DBUS_SESSION_BUS_ADDRESS="disabled:", ANTONIOWM_SYSTEM_APPLICATIONS_DIR=tmp,
                   ANTONIOWM_USER_APPLICATIONS_DIR=tmp)
        env.pop("ANTONIOWM_TERMINAL", None)
        wait(lambda: server.poll() is None and not sp.call(
            ["xdpyinfo"], env=env, stdout=sp.DEVNULL, stderr=sp.DEVNULL))
        os.environ["XAUTHORITY"] = str(auth)
        check_session(home, env)
    finally:
        server.terminate()
        server.wait()
