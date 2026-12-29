"""Private 1600x960 Xvfb integration test. Start with tests/popup_x11.sh."""
import ctypes as C
import os, re, signal, statistics, subprocess as sp, sys, time
from pathlib import Path

assert os.environ.get("AWM_PRIVATE_TEST") == "1"
home = Path.home()
cfg = home / ".config/antoniowm/config"
cfg.parent.mkdir(parents=True)
apps = home / ".local/share/applications"
apps.mkdir(parents=True)
(apps / "awm-check.desktop").write_text(
    "[Desktop Entry]\nType=Application\nName=ZzzPruebaÁrbol\nComment=Comprobación de Unicode\n"
    "Exec=/usr/bin/touch " + str(home / "launched") + "\nIcon=firefox-esr\n")
layouts = dict(spotlight=644, launchpad=920, hybrid=766)
themes = ["glass-dark","glass-light","midnight-blue","nord","minimal","classic"]
log = open(home / "wm.log", "w")
if not os.getenv("AWM_CAPTURES"):
    os.environ["ANTONIOWM_SYSTEM_APPLICATIONS_DIR"] = str(home / "empty")
    (home / "empty").mkdir()
    for i in range(60):
        (home/"empty"/f"fixture{i}.desktop").write_text(f"[Desktop Entry]\nType=Application\nName=Fixture {i:02}\nComment=An app for testing\nExec=/bin/true\nIcon=firefox-esr\n")
wm = sp.Popen(sys.argv[1:] or ["./antoniowm"], stdout=log, stderr=log)
slow = "valgrind" in sys.argv
pause = .45 if slow else .18 if os.getenv("AWM_CAPTURES") else .08
shots = os.getenv("AWM_CAPTURES")
cycles = int(os.getenv("AWM_CYCLES","36"))

def run(*a):
    return sp.check_output(a,text=True).strip()

def xd(*args):
    return run("xdotool",*map(str,args))

def key(*args):
    xd("key","--delay",4,*args)

def tree():
    # A fading popup can disappear between XQueryTree and XGetGeometry.
    # Retry only this external observer, never diagnostics from the WM.
    for attempt in range(3):
        q=sp.run(["xwininfo","-root","-tree"],capture_output=True,text=True)
        if q.returncode==0:
            return q.stdout
        if "Bad Drawable" not in q.stderr and "Bad Window" not in q.stderr:
            break
    raise RuntimeError(q.stderr)

def wait_for(check):
    end = time.monotonic()+ (20 if slow else 4)
    while time.monotonic()<end:
        assert wm.poll() is None
        if check():
            return
        time.sleep(.01)
    raise RuntimeError(tree())

def visible():
    return '"AntonioWM Launcher"' in tree()

def open_ui(layout):
    if shots or slow: print(layout,flush=True)
    start=time.monotonic()
    key("super+space")
    wait_for(visible)
    elapsed=1000*(time.monotonic()-start)
    assert re.search(r'"AntonioWM Launcher".*? '+str(layouts[layout])+'x',tree()),tree()
    return elapsed

def close_ui():
    key("Escape")
    wait_for(lambda:not visible())

def reload(layout,theme="glass-dark",extra=""):
    if os.getenv("AWM_PICOM"):extra+="popup.animate=true\n"
    cfg.write_text(f"popup.layout={layout}\npopup.theme={theme}\n"+extra)
    def generation(): return run("xprop","-root","_ANTONIOWM_POPUP_GENERATION")
    previous=generation()
    wm.send_signal(signal.SIGHUP)
    wait_for(lambda:generation()!=previous)

def capture(name):
    if shots:
        time.sleep(.35)
        sp.check_call(["import","-window","root",str(Path(shots)/(name+".png"))])

# Query live resources for the WM connection by its panel XID.
class Resource(C.Structure):
    _fields_=[("type",C.c_ulong),("count",C.c_uint)]
x=C.CDLL("libX11.so.6")
res=C.CDLL("libXRes.so.1")
x.XOpenDisplay.restype=C.c_void_p
x.XGetAtomName.restype=C.c_void_p
display=C.c_void_p(x.XOpenDisplay(None))
assert display

def sample():
    xid=int(re.search(r'(0x[0-9a-f]+) "AntonioWM Panel"',tree())[1],16)
    n=C.c_int()
    data=C.POINTER(Resource)()
    assert res.XResQueryClientResources(display,xid,C.byref(n),C.byref(data))
    counts={}
    for i in range(n.value):
        atom=C.c_void_p(x.XGetAtomName(display,C.c_ulong(data[i].type)))
        counts[C.string_at(atom).decode()]=data[i].count
        x.XFree(atom)
    x.XFree(data)
    mem=C.c_ulong()
    assert res.XResQueryClientPixmapBytes(display,xid,C.byref(mem))
    counts["pixmap_bytes"]=mem.value
    base=Path(f"/proc/{wm.pid}")
    rss=int((base/"statm").read_text().split()[1])*os.sysconf("SC_PAGE_SIZE")//1024
    fds=len(list((base/"fd").iterdir()))
    cpu=sum(map(int,(base/"stat").read_text().split()[13:15]))/os.sysconf("SC_CLK_TCK")
    children=(base/f"task/{wm.pid}/children").read_text().split()
    pss=0
    for pid in [wm.pid,*children]:
        try:
            pss+=int(re.search(r'^Pss:\s+(\d+)',Path(f"/proc/{pid}/smaps_rollup").read_text(),re.M)[1])
        except FileNotFoundError:
            pass
    print("RSS_KiB",rss,"PSS_tree_KiB",pss,"FD",fds,"CPU_s",cpu,counts,flush=True)
    return counts,fds

try:
    wait_for(lambda:'"AntonioWM Panel"' in tree())
    wait_for(lambda:"CARDINAL" in run("xprop","-root","_ANTONIOWM_POPUP_GENERATION"))
    time.sleep(pause)
    if os.getenv("AWM_PICOM"):
        comp=sp.Popen(["picom","--config","/dev/null","--backend","xrender","-c","--shadow-radius","22","--shadow-opacity","0.45","--blur-method","gaussian","--blur-size","12","--blur-background","--blur-background-fixed"],stderr=log)
        time.sleep(.3)
        assert comp.poll() is None
    if os.getenv("AWM_BG"):
        sp.check_call(["feh","--no-fehbg","--bg-scale",os.environ["AWM_BG"]])
    for layout in layouts:
        if layout!="spotlight":
            reload(layout)
        open_ui(layout)
        if layout=="hybrid":
            xd("type","--delay","3","web")
        capture(layout)
        key("Down","Up","Tab","shift+Tab","F3","F3")
        close_ui()
    xd("mousemove",45,947,"click",1)
    wait_for(lambda:'"AntonioWM System"' in tree())
    capture("system")
    key("Return")
    wait_for(lambda:'"AntonioWM System": ()  460x296' in tree())
    key("Escape")
    wait_for(lambda:'"AntonioWM System"' not in tree())
    xd("mousemove",116,947,"click",1)
    wait_for(visible)
    xd("mousemove",20,50,"click",1)
    wait_for(lambda:not visible())
    if shots:
        sys.exit(0)
    # Exercise menu-triggered reload, including a change of layout.
    cfg.write_text("popup.layout=launchpad\n")
    prev=run("xprop","-root","_ANTONIOWM_POPUP_GENERATION")
    xd("mousemove",45,947,"click",1)
    wait_for(lambda:'"AntonioWM System"' in tree())
    key("Down","Down","Return")
    wait_for(lambda:run("xprop","-root","_ANTONIOWM_POPUP_GENERATION")!=prev)
    open_ui("launchpad")
    xd("mousemove",640,480,"click",5,"click",4)
    close_ui()
    if not slow:
        run("xrandr","--setmonitor","LEFT","800/210x960/250+0+0","screen")
        run("xrandr","--setmonitor","RIGHT","800/210x960/250+800+0","none")
        if "Monitors: 2" in run("xrandr","--listmonitors"):
            for pointer,expected in [(100,0),(1400,800)]:
                xd("mousemove",pointer,200)
                key("super+space")
                wait_for(visible)
                rect=re.search(r'"AntonioWM Launcher".*? (\d+)x\d+\+(\d+)',tree())
                assert abs(int(rect[2])+int(rect[1])//2-expected-400)<=1, tree()
                close_ui()
            print("PASS two RandR monitors",flush=True)
        run("xrandr","--delmonitor","RIGHT")
        run("xrandr","--delmonitor","LEFT")
        children=[]
        try:
            for name in ("PanelTestOne","PanelTestTwo"):
                children.append(sp.Popen(["./tests/awm-test-client",name],stdout=sp.DEVNULL))
                wait_for(lambda:name in tree())
                time.sleep(.1)
            focus=xd("getwindowfocus")
            open_ui("launchpad")
            close_ui()
            assert xd("getwindowfocus")==focus
            key("super+f")
            wait_for(lambda:"_NET_WM_STATE_FULLSCREEN" in run("xprop","-id",focus,"_NET_WM_STATE"))
            open_ui("launchpad")
            close_ui()
            key("super+f")
            open_ui("launchpad")
            key("alt+Tab")
            wait_for(lambda:not visible())
            key("super+2")
            wait_for(lambda:run("xprop","-root","_NET_CURRENT_DESKTOP").endswith("= 1"))
            open_ui("launchpad")
            xd("set_desktop",0)
            wait_for(lambda:not visible())
            open_ui("launchpad")
            sp.check_call(["xrandr","--fb","1280x800","--output","screen","--off"])
            wait_for(lambda:not visible())
            sp.check_call(["xrandr","--fb","1600x960","--output","screen","--mode","1600x960"])
            if not os.getenv("AWM_ABRUPT"):
                wait_for(lambda:run("xprop","-root","_NET_DESKTOP_GEOMETRY").endswith("1600, 960"))
                for title,child in zip(("PanelTestOne","PanelTestTwo"),children):
                    window=xd("search","--name","^"+title+"$")
                    xd("windowactivate","--sync",window)
                    key("alt+F4")
                    child.wait(timeout=4)
                    wait_for(lambda:title not in tree())
            print("PASS focus/fullscreen/Alt+Tab/desktop/resize",flush=True)
        finally:
            for child in children:
                child.terminate()
                child.wait()

    reload("launchpad",extra="popup.width=1600\npopup.height=1200\npopup.columns=12\npopup.font_size=24\npopup.scale=200\npopup.icon_size=96\n")
    key("super+space")
    wait_for(visible)
    time.sleep(pause)
    close_ui()
    reload("spotlight",extra="popup.width=-1\npopup.icon_size=99999\npopup.background=#zzzzzz\n")
    open_ui("spotlight")
    # Hold the Latin-1 mapping until the WM has consumed the key events.
    # xdotool otherwise restores its temporary keycode while Valgrind renders.
    run("xmodmap","-e","keycode 248 = aacute Aacute")
    time.sleep(pause)
    xd("type","--delay","8","zzzprueba")
    key("aacute")
    xd("type","--delay","8","rbol")
    time.sleep(pause)
    key("Return")
    wait_for(lambda:(home/"launched").exists())
    open_ui("spotlight")
    time.sleep(pause)
    key("F2")
    state=Path(str(cfg)+".favorites")
    wait_for(state.exists)
    assert "fixture0.desktop" in state.read_text()
    key("F2")
    wait_for(lambda:state.read_text().endswith("\n"))
    close_ui()
    reload("spotlight",extra="popup.shortcut=Super+F8\n")
    key("super+space")
    assert not visible()
    key("super+F8")
    wait_for(visible)
    reload("hybrid")
    wait_for(lambda:not visible())
    reload("spotlight",extra="system_menu.classic=true\npopup.enabled=false\n")
    xd("mousemove",45,947,"click",1)
    wait_for(lambda:sp.call(["xdotool","search","--onlyvisible","--name","^AntonioWM Menu$"],stdout=sp.DEVNULL)==0)
    key("Escape")
    xd("mousemove",10,10)
    times={layout:[] for layout in layouts}
    palette=[0x192139,0xf3f6fc,0x081930,0x2e3440,0x202020,0x252a2f]
    x.XGetImage.restype=C.c_void_p
    def background():
        win=int(re.search(r'(0x[0-9a-f]+) "AntonioWM Launcher"',tree())[1],16)
        image=C.c_void_p(x.XGetImage(display,win,35,12,1,1,C.c_ulong(-1),2))
        value=x.XGetPixel(image,0,0)
        x.XDestroyImage(image)
        return value
    for i in range(cycles+18):
        layout=list(layouts)[i%3]
        reload(layout,themes[(i//3)%6])
        elapsed=open_ui(layout)
        if i>=18:
            times[layout].append(elapsed)
        time.sleep(pause)
        if i<18 and not os.getenv("AWM_PICOM"):
            wait_for(lambda:background()==palette[(i//3)%6])
        key("Down","Tab","shift+Tab")
        close_ui()
        if i in (17,17+cycles//2,17+cycles):
            time.sleep(.1)
            resources=sample()
            if i==17:
                baseline=resources
            else:
                assert resources==baseline,(resources,baseline)
    for layout,seq in times.items():
        if seq:
            print(layout,"map_ms_median",round(statistics.median(seq),2),"n",len(seq))
    print("PASS",cycles+18,"layout/theme reloads")
finally:
    if wm.poll() is None:
        wm.terminate()
    rc=wm.wait(timeout=45)
    if "comp" in globals():
        comp.terminate()
        comp.wait()
    log.close()
    print((home/"wm.log").read_text()[-2800:])
    assert rc==0,rc
    if not os.getenv("AWM_ABRUPT"):
        assert "X11 diagnostic:" not in (home/"wm.log").read_text()
    x.XCloseDisplay(display)
