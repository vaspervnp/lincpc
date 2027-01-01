#!/usr/bin/env python3
"""ssh, ask, Assistant, davsync and pcscreen in LinCPC (plan items 255 to 258), in 1984 with its M4 Board; the bridge on this PC, and behind
it what the tests of each have on this PC: a stand-in for ssh that starts a shell, one for the models, a calendar server, a painted
screen. LinCPC's own MCP server (sdk/mcp) types, moves the mouse and takes the pictures.

    python3 tests/bridgeprogs.py /path/to/1984      (the 1985 fork's Windows build; EMU1984=...)

The pictures of its steps: build/bridgeprogs/desk-*.png.
"""
import datetime, glob, os, shutil, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import assistant, dav, mcp, pcscreen, ssh
from deskcomm import Desk, by_hand
from PIL import Image
from rig1984 import ROOT, Rig, address, check, done, emulator
from webrig import Bridge, empty

CODE = "TEST-CODE-2345"
COMMANDS = r"""cp /mnt/mcp.cnf /etc/mcp.conf
cpk -y -s /mnt/repo/0.9.0 install mcp desk ssh ask deskask davsync pcscreen
cpk -y -s /mnt/repo/0.9.0 install deskcal deskcont man
cp /mnt/mcp.cnf /etc/mcp.conf
bridge %s:%d
ask -l
bridge -k test-code-2345
echo = list
ask -l
echo = one
ask hello there
echo = markdown
ask -m 2 markdown please
echo = pipe
cat /etc/bridge | ask what is this
echo = file
ask -f /etc/passwd -b about this
echo = broken
ask broken line
ask -m 9 hello
echo = dav
echo '%s 12:00 - - Of the Amstrad' >/root/.calendar
davsync
cat /root/.calendar
davsync
echo '%s 13:00 - 15 Another' >>/root/.calendar
davsync calendar
cat /root/.contacts
davsync -x
echo = end
service mcp start
"""


def main():
    emu = emulator("bridgeprogs")
    folder = os.path.join(ROOT, "build", "bridgeprogs")
    os.makedirs(folder, exist_ok=True)
    for f in glob.glob(os.path.join(folder, "desk-*.png")):
        os.unlink(f)
    # ---- what stands behind the bridge
    stand = os.path.join(folder, "stand")
    empty(stand)
    open(os.path.join(stand, "ssh"), "w").write(ssh.STANDIN)
    os.chmod(os.path.join(stand, "ssh"), 0o755)
    open(os.path.join(stand, "stream"), "w").write("")
    models, cal = assistant.Models(), dav.Dav()
    day = lambda n: datetime.date.today() + datetime.timedelta(n)
    ymd = lambda n: day(n).strftime("%Y%m%d")
    cal.event("dentist", "DTSTART;TZID=Europe/Athens:%sT183000" % ymd(3), "SUMMARY:Dentist", alarm="-PT15M")
    cal.event("trip", "DTSTART;VALUE=DATE:%s" % ymd(5), "SUMMARY:\u0395\u03ba\u03b4\u03c1\u03bf\u03bc\u03ae")
    cal.card("maria", "FN:Maria Papa", "EMAIL:maria@example.org", "BDAY:1980-05-17")
    screen = os.path.join(folder, "screen.raw")
    picture = pcscreen.desktop()
    pcscreen.put(screen, picture)
    if os.path.exists(screen + ".did"):
        os.unlink(screen + ".did")
    env = dict(models.env(), PATH=stand + ":" + os.environ["PATH"], STAND=stand, SHELL="/bin/sh", PS1="$ ", ENV="", HOME=stand, LINCPC_SCREEN="%dx%d %s" % (pcscreen.W, pcscreen.H, screen), LINCPC_DAV_PASSWORD=dav.PASSWORD, TZ="Europe/Athens")
    words = ["--lan", "--code", CODE, "--ssh", "any", "--assistant", "ollama", "--calendar", cal.url, "--contacts", cal.url, "--dav-user", dav.USER, "--screen"]
    with Bridge(os.path.join(folder, "bridge"), *words, env=env) as b, \
            Rig(emu, "bridgeprogs", "mount /mnt\nmount /usr\nchmod 755 /usr/bin/cpk\nsh /mnt/T.SH >/tmp/out 2>&1\ncp /tmp/out /mnt/OUT.TXT\n") as rig:
        shutil.copytree(os.path.join(ROOT, "dist", "repo", "0.9.0"), rig.path("repo/0.9.0"))
        rig.put("usr/bin/cpk", open(os.path.join(ROOT, "build", "cpk", "CPK"), "rb").read())
        rig.put("mcp.cnf", "# the test's\ntoken %s\nport 8000\n" % mcp.TOKEN)
        rig.put("T.SH", COMMANDS % (address(), b.port, day(1), day(2)))
        rig.boot(more="symbiface_mouse=true\n", frames=200000)
        tun = mcp.Tunnel(rig.work, 8000)
        try:
            c = mcp.Client(tun.port, timeout=90)
            if not check("the packages are installed, the commands done", rig.wait("OUT", 900), os.listdir(rig.sd)):
                return done("bridgeprogs")
            commands(rig.read("OUT").replace("\r", ""), cal, day)
            for _ in range(60):
                try:
                    if "login:" in mcp.text(c.tool("read_screen")):
                        break
                except Exception:
                    pass
                time.sleep(3)
            for s, wait in (("root\n", 2), ("lincpc\n", 4)):
                c.tool("type_text", text=s)
                time.sleep(wait)
            d = Desk(c, folder)
            if os.environ.get("BY_HAND"):
                by_hand(d, rig=rig, mcp=mcp, b=b, cal=cal, models=models, screen=screen, picture=picture)
            else:
                console(c, stand)
                c.tool("type_text", text="startx\n")
                time.sleep(15)
                d.still()
                window(d, models)
                calendar(d, cal)
                looks(d, screen, picture, b)
        finally:
            tun.close()
        log = b.said()
        print("  " + "\n  ".join(l for l in log.split("\n") if "until they were drawn" in l))
        check("nothing went wrong in the bridge", "fail:" not in log and "Exception" not in log, log[-1500:])
    return done("bridgeprogs")


def commands(out, cal, day):
    print("  " + out[-4200:].strip().replace("\n", "\n  "))
    part = {}
    for p in out.split("\n= ")[1:]:
        name, _, text = p.partition("\n")
        part[name] = text
    check("without the code: it is said", "code is wanted" in out.split("\n= ")[0], out.split("\n= ")[0][-500:])
    check("ask -l: the models", "small:3b" in part["list"] and "large:70b" in part["list"] and "embed" not in part["list"], part["list"])
    check("ask: an answer", "You said: hello" in part["one"], part["one"])
    check("one with headings, lists and a program, as a terminal has them", "Some bold and stressed words, 2 * 3 = 6, a word of code, snake_case_name." in part["markdown"] and "```" not in part["markdown"] and "#" not in part["markdown"], part["markdown"])
    check("what comes by a pipe goes along", "You said:" in part["pipe"] and "You said:" in part["file"], (part["pipe"], part["file"]))
    check("one that breaks off, a model that there is not: said", "You said" in part["broken"] and len(part["broken"].strip().split("\n")) >= 2, part["broken"])
    d = part["dav"]
    check("davsync: what is there comes, what is here goes", "%s 18:30 - 15 Dentist" % day(3) in d and "%s 12:00 - - Of the Amstrad" % day(1) in d and "Of the Amstrad" in cal.text("Of the Amstrad"), d)
    check("   in Greek too", "%s --:-- - - \u0395\u03ba\u03b4\u03c1\u03bf\u03bc\u03ae" % day(5) in d, d)
    check("   once more: nothing new; then the line that was written", "calendar: nothing new" in d and "calendar: 0 came, 1 went, 0 deleted" in d and cal.text("Another"), d)
    check("   and the contacts", "Maria Papa\tmaria@example.org\t\t1980-05-17" in d, d)
    check("   a word that it does not know", "usage: davsync" in d, d)


def console(c, stand):
    see = lambda: mcp.text(c.tool("read_screen"))

    def until(what, secs=40):
        end = time.time() + secs
        while time.time() < end:
            if what in see():
                return True
            time.sleep(1)
        return False
    key = lambda s, wait=1: (c.tool("type_text", text=s), time.sleep(wait))
    key("clear\n", 2)
    key("ssh me@shell\n", 6)
    key("echo one; printf '\\033[7mtwo\\033[m\\n'; stty size\n", 4)
    check("ssh: a shell on the other side, which knows our screen", until("24 80") and "two" in see(), see())
    key("i=1; while [ $i -le 40 ]; do echo line $i; i=$((i+1)); done\n", 3)
    check("   what scrolls", until("line 40") and "line 20" in see() and "line 9\n" not in see(), see())
    open(os.path.join(stand, "text"), "w").write("".join("this is line %d of a file\n" % k for k in range(1, 100)))
    if shutil.which("vim"):
        key("cd $STAND; clear\n", 2)
        key("vim -u NONE -N text\n", 6)
        key("10Gdd:s/11/eleven/\n", 4)
        check("   vim", until("line eleven of") and "line 9 of" in see() and "line 10 of" not in see(), see())
        key(":wq\n", 4)
        check("   and what it writes", "line eleven of" in open(os.path.join(stand, "text")).read())
    key("exit\n", 4)
    key("echo back $((1+1))\n" if False else "uname\n", 3)
    check("   and back to LinCPC", until("LinCPC"), see())
    key("clear\n", 2)
    key("ssh me@shell\n", 6)
    key("sleep 1000\n", 2)
    key("\r~.", 3)
    check("RETURN ~ . ends it from here", until("Ended from here"), see())
    key("clear\n", 2)
    key("ssh ask\n", 6)
    check("what ssh asks is asked here", until("continue connecting"), see())
    key("yes\n", 4)
    check("   the password, which is not seen", until("password"), see())
    key("secret\n", 5)
    check("   both answers reach it", until("[0 'yes") and until("secret"), see())
    key("\n", 2)
    key("clear\n", 2)


def press(d, x, y):
    return lambda: d.c.tool("click", x=x, y=y)


def start(d, group, k, lines=60):       # of the start menu: the line of a group, and of a program in it
    d.other(press(d, 30, 390))
    d.other(press(d, 60, 283 + 20 * group), 8)
    d.other(press(d, 280, 287 + 20 * (group + k)), lines)


def window(d, models):
    start(d, 0, 0)
    d.shot("assistant")
    check("Assistant: which model it is", any(a[0] == "/v1/models" for a in models.asked))
    n = len(models.asked)
    d.type("markdown please\n")
    time.sleep(5)
    d.still()
    d.shot("answer")
    d.type("another question\n")
    time.sleep(5)
    d.still()
    d.shot("another")
    said = [[m["content"] for m in a[2]["messages"] if m["role"] == "user"] for a in models.asked[n:] if a[2]]
    check("   two questions, and the second with the first", said and said[-1][-2:] == ["markdown please", "another question"], said)
    models.gone.clear()
    d.type("endless\n")
    time.sleep(8)
    d.type("\x1b")
    check("   ESC stops one that has no end", models.gone.wait(20))
    d.still()
    d.shot("stopped")
    d.other(press(d, 528, 25), 20)


def calendar(d, cal):
    cal.event("fresh", "DTSTART;VALUE=DATE:%s" % datetime.date.today().strftime("%Y%m%d"), "SUMMARY:Came today")
    start(d, 2, 0)
    d.type("18:00 From the window\n")
    time.sleep(4)
    d.still()
    for _ in range(2):
        d.other(press(d, 210, 31), 8)
        d.other(press(d, 230, 55), 4)   # Synchronize
        time.sleep(8)
        d.still()
    d.shot("calendar")
    check("Calendar, Synchronize: what was typed is at the server", "SUMMARY:From the window" in cal.text("From the window"), list(cal.things))
    d.other(press(d, 448, 13), 20)
    start(d, 2, 1)
    d.type("\t")
    d.other(press(d, 34 * 8 + 90, 2 * (14 + 19 + 5 + 105 + 4)), 4)       # New
    d.type("Anna Out\nanna@example.org\n\x1b")
    time.sleep(3)
    d.other(press(d, 100, 58), 8)
    d.other(press(d, 110, 120), 4)
    time.sleep(8)
    d.still()
    d.shot("contacts")
    check("Contacts, Synchronize: somebody new is at the server", "anna@example.org" in cal.text("Anna Out"), list(cal.things))


def looks(d, screen, picture, b):
    c = d.c
    did = lambda: open(screen + ".did").read().split("\n")[:-1] if os.path.exists(screen + ".did") else []

    def copy(k):
        for x in ("copy", k):
            c.tool("press_key", key=x)
            time.sleep(.5)
        time.sleep(2)

    def grey(im, box=None):
        return list(im.convert("L").resize((40, 25), Image.BOX, box).tobytes())

    def differs(name, want):            # the picture from the Amstrad and what it should be, in fields
        d.shot(name)
        p = Image.open(sorted(glob.glob(os.path.join(d.folder, "desk-*-%s.png" % name)))[-1]).convert("RGB")
        a, w = grey(p), grey(want)
        return sum(abs(x - y) for x, y in zip(a, w)) / len(a)
    whole = lambda: pcscreen.fitted(picture).resize((640, 400))
    start(d, 1, 0, 100)
    time.sleep(8)
    e = differs("pcscreen", whole())
    check("pcscreen: the PC's whole screen", e < 27, e)
    check("   the click that started it is not one there", not [x for x in did() if "down" in x], did())
    pcscreen.ImageDraw.Draw(picture).rectangle((1200, 200, 1800, 800), fill="white")
    pcscreen.put(screen, picture)
    time.sleep(4)
    e = differs("changed", whole())
    check("   what changes there changes here", e < 27, e)
    c.tool("type_text", text="Hi \u03b1\u03b2\n")
    time.sleep(3)
    check("   what is typed arrives, Greek too", did()[-6:] == ["letter H", "letter i", "letter  ", "letter \u03b1", "letter \u03b2", "key Return"], did()[-8:])
    c.tool("click", x=100, y=100)
    time.sleep(2)
    check("   a click", [x for x in did() if x in ("down 1", "up 1")][-2:] == ["down 1", "up 1"], did()[-6:])
    for _ in range(4):
        copy("up")
    d.shot("nearer")
    copy("0")
    time.sleep(3)
    d.shot("colours")
    copy("copy")
    d.shot("help")
    c.tool("type_text", text=" ")
    time.sleep(3)
    copy("f5")
    check("   keys behind COPY", did()[-1:] == ["key F5"], did()[-3:])
    copy("q")
    time.sleep(4)
    check("   and back to the desktop", "does not look any more" in b.said())
    d.shot("desktop")


if __name__ == "__main__":
    sys.exit(main())
