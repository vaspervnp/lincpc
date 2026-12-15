#!/usr/bin/env python3
"""Test the screen for a program of its own (gfx: src/k2/gfx.asm, the routines at GFX_BLIT in
src/low/ulib.asm, sdk/include/gfx.h; gamemodes.md).

    python3 tests/gfx.py                (or: make test-gfx)

A C++ program takes the screen in Mode 1, draws a band, text and a sprite through its mask,
reads back what it drew, and waits for keys frame by frame. The test reads the screen's memory
and the gate array's mode (ga_mode) from the emulator while it runs:

  - the mode and what was drawn, byte by byte (the text in the font's bits, the sprite's mask);
  - a switch to another console: Mode 2 and that console's text; back: the program's mode, a
    blank screen, and gfx_wait answers 1, so the program draws again;
  - SPACE: gfx_close, the console as it was, and the program's own output after it;
  - a program that ends without gfx_close, one ended by CTRL+C: the console comes back;
  - in the background, gfx_open is refused (ENOTTY);
  - Mode 0;
  - the same in C# through LinCPC.Graphics (sdk/cs/lib), every method of it (576K only).
It runs in the 576K emulator, where the screen is in base RAM page 1 (the drawing routines map
it), and once more in the plain 6128 (128K), where it is at #C000.
"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "gfxtest")
bad = 0

PROG = r"""#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <gfx.h>

char sprite[8] = {0x0F, 0xF0, 0xF0, 0x0F, 0x00, 0xAA, 0xFF, 0x00};     // 2 x 2: mask, picture
char back[4];
char keys[10], press[10];
int mode;

void draw()
{
    gfx_fill(gfx_at(0, 0), gfx_pen(mode, 2), 80, 8);           // a band in pen 2
    gfx_text(mode, gfx_at(8, 16), "GFX", 3, 0);
    gfx_fill(gfx_at(10, 50), 0x55, 2, 2);
    gfx_blitm(gfx_at(10, 50), sprite, 2, 2);
}

int main(int argc, char **argv)
{
    char pens[17] = {GFX_BLACK, GFX_BRIGHT_YELLOW, GFX_BRIGHT_CYAN, GFX_BRIGHT_RED, 0, 0, 0, 0,
                     0, 0, 0, 0, 0, 0, 0, 0, GFX_BLUE};
    int lost = 0, r;
    mode = argc > 1 && argv[1][0] == '0' ? 0 : 1;
    printf("before\n");
    if (gfx_open(mode) < 0) {
        printf("gfx_open: %d\n", errno);
        return 2;
    }
    gfx_inks(pens);
    draw();
    gfx_save(gfx_at(10, 50), back, 2, 2);
    r = gfx_press(press);                       // none: gfx_open forgot the console's typing (the
    for (int i = 0; i < 10; i++)                // RETURN that started this)
        r |= press[i];
    printf("press=%d\n", r);
    for (;;) {
        r = gfx_wait();
        if (r) {
            lost++;
            draw();
        }
        gfx_keys(keys);
        if (gfx_key(keys, KEY_SPACE))
            break;
        if (gfx_key(keys, KEY_Q))
            exit(3);                    // without gfx_close
    }
    gfx_close();
    printf("after lost=%d state=%d saved=%x %x %x %x\n", lost, gfx_state(), back[0] & 255, back[1] & 255,
           back[2] & 255, back[3] & 255);
    return 0;
}
"""

# the same in C#, through LinCPC.Graphics (sdk/cs/lib): every method of it
PROGCS = r"""using LinCPC.Graphics;

byte[] sprite = { 0x0F, 0xF0, 0xF0, 0x0F, 0x00, 0xAA, 0xFF, 0x00 };
byte[] back = new byte[6];
Console.WriteLine("before");
try { Screen.Open(3); } catch (ArgumentOutOfRangeException) { Console.WriteLine("mode 3 refused"); }
try { Screen.Open(1); } catch (InvalidOperationException e) { Console.WriteLine(e.Message); return 2; }
Screen.SetInk(2, Colour.BrightCyan);
Screen.SetBorder(Colour.Blue);
void Draw()
{
    Screen.Fill(Screen.At(0, 0), Screen.Pen(2), 80, 8);
    Screen.Text(Screen.At(8, 16), "GFX", 3, 0);
    Screen.Fill(Screen.At(10, 50), 0x55, 2, 2);
    Screen.BlitMasked(Screen.At(10, 50), sprite, 0, 2, 2);
    Screen.Blit(Screen.At(20, 60), sprite, 4, 2, 1);
    Screen.Copy(Screen.At(30, 60), Screen.At(20, 60), 2, 1);
    Screen.Plot(0, 100, 1);
}
Draw();
Screen.Save(Screen.At(10, 50), back, 2, 2, 2);
int lost = 0;
for (;;)
{
    if (Screen.Wait())
    {
        lost++;
        Draw();
    }
    Keyboard.Read();
    if (Keyboard.IsDown(Key.Space))
        break;
    if (Keyboard.IsDown(Key.Q))
        Environment.Exit(3);
}
Screen.Scroll(0);
bool shown = Screen.Shown;
Screen.Close();
Console.WriteLine($"after lost={lost} shown={shown} mode={Screen.Mode} saved={back[2]:x} {back[3]:x} {back[4]:x} {back[5]:x}");
"""

# LinCPC.Graphics for a game of many sprites (sdk/vrouves): Scene, Font, Check, the keys into an array
PROGSC = r"""using LinCPC.Graphics;

Screen.Open(0);
byte[] tiles = new byte[2 * 48];                    // tile 0 pen 1, tile 1 pen 2, a chequer of them
for (int i = 0; i < 48; i++) { tiles[i] = Screen.Pen(1); tiles[48 + i] = Screen.Pen(2); }
byte[] map = new byte[20 * 14];
for (int i = 0; i < map.Length; i++) map[i] = (byte)((i + i / 20) & 1);
byte[] images = new byte[4 + 8];                    // an image of 2 bytes by 4 lines: the left pixels pen 3
images[0] = 4; images[1] = 0; images[2] = 2; images[3] = 4;
for (int i = 0; i < 8; i++) images[4 + i] = (byte)(Screen.Pen(3) & Screen.PixelBits(0));
var scene = new Scene(0, 16, 20, 14, 4, 12, tiles, map, images, 3);
scene.Put(0, 10, 20, 0);
scene.Sprites[8] = 40;                              // sprite 1 straight into the table
scene.Sprites[9] = 100;
scene.Sprites[10] = 0;
scene.Put(2, 60, 60, 0);
scene.Hide(2);
scene.Flush();
byte[] glyphs = { 0, 0xE0, 0xA0, 0xE0, 0, 0, 0, 0,  0, 0x40, 0x40, 0x40, 0, 0, 0, 0 };
var font = new Font(glyphs, 8, 4);
font.SetPens(3, 0);
font.Write(0, 0, new byte[] { 0, 1, 0 }, 0, 3);
byte[] pic = new byte[6 * 8];
font.Render(pic, 0, 6, new byte[] { 1, 0, 1 }, 0, 3);
byte[] rle = { 3, 1, 2, 3, 130, 9, 128, 133, 4, 128, 0 }, two = new byte[10];  // two lines, then the end
int r1 = Rle.UnpackLine(rle, 0, two, 0), r2 = Rle.UnpackLine(rle, r1, two, 5), r3 = Rle.UnpackLine(rle, r2, two, 0);
string over = "fits";
try { Rle.UnpackLine(rle, 0, two, 8); } catch (ArgumentException) { over = "too long"; }
byte[] keys = new byte[10], press = new byte[20];
int lost = 0, xs = 0;
for (;;)
{
    if (Screen.Check())                             // (no Wait() beside it: away at the wrong moment, the
    {                                               // Wait() would sleep until the user came back and
        lost++;                                     // take the news itself, and Check() not hear of it)
        scene.TouchAll();
    }
    Keyboard.Read(press);                           // (first: a read takes the presses with it)
    Keyboard.Read(keys);
    if ((keys[(int)Key.Space >> 3] & (1 << ((int)Key.Space & 7))) != 0)
        break;
    if ((press[10 + ((int)Key.X >> 3)] & (1 << ((int)Key.X & 7))) != 0)
    {
        xs++;
        scene.Put(0, 30, 50, 0);
        map[0] = 1;
        scene.Touch(0, 0);
        scene.Cover(13, 1);
        map[260] = 0;
        scene.Touch(0, 13);
    }
    scene.Flush();
}
Screen.Close();
int sum = 0;
foreach (byte b in pic) sum += b;
Console.WriteLine($"scene lost={lost} xs={xs} pic={sum} rle={r1},{r2},{r3} {string.Join(",", two)} {over}");
"""


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def run(label):
    import cpctest
    import cc as cctest
    work = tempfile.mkdtemp(prefix="gfxtest")
    try:
        open(os.path.join(work, "gfxt.cpp"), "w").write(PROG)
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), "gfxt.cpp", "-o", "GFXT",
                        "--pages", "6", "--no-map"], cwd=work, check=True, stdout=subprocess.DEVNULL)
        dsk = os.path.join(BUILD, "gfx.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK")
        open(os.path.join(work, "gfxcs.cs"), "w").write(PROGCS)
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcs.py"), "gfxcs.cs", "-o", "GFXCS"],
                       cwd=work, check=True, stdout=subprocess.DEVNULL)
        open(os.path.join(work, "gfxsc.cs"), "w").write(PROGSC)
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcs.py"), "gfxsc.cs", "-o", "GFXSC"],
                       cwd=work, check=True, stdout=subprocess.DEVNULL)
        files = [os.path.join(work, "GFXT"), os.path.join(work, "GFXCS")]
        if label != "128K":
            files.append(os.path.join(work, "GFXSC"))
        if label != "128K":             # the example game, both of them (make games)
            files += [os.path.join(ROOT, "build", "games", f) for f in ("COMET", "COMETCS")]
        for f in files:
            subprocess.run(["iDSK", dsk, "-i", f, "-t", "2"], check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        s = cctest.login(dsk)
        until = cctest.until
        sym = s.sym
        font = s.cpc.read_ram(sym["FONT_BASE"] if "FONT_BASE" in sym else 0x3C00, 1024)
        until(s, "cp /media/fd0/gfxt /usr/bin/gfxt", "cp")
        until(s, "chmod 755 /usr/bin/gfxt", "ch")
        if label != "128K":             # (C# wants a RAM expansion: not on a plain 6128)
            until(s, "cp /media/fd0/gfxcs /usr/bin/gfxcs; chmod 755 /usr/bin/gfxcs", "cs")
            until(s, "cp /media/fd0/gfxsc /usr/bin/gfxsc; chmod 755 /usr/bin/gfxsc", "sc")

        def ga():                       # what the kernel set, and what the gate array really shows
            v = s.byte(sym["GA_MODE"])
            return v if (v & 3) == s.cpc.mode else -1

        def hold(ch):                   # a key down in the matrix, as a player holds it
            s.cpc.key_down(ch)
            s.frames(10)
            s.cpc.key_up(ch)
            s.frames(5)

        def scr():
            return s.screen_ram()

        def at(x, y):
            return ((y & 7) << 11) + (y >> 3) * 80 + x

        def m1(pen, n):                 # Mode 1: the bits of pixel n in a pen
            return ((128 >> n) if pen & 1 else 0) | ((8 >> n) if pen & 2 else 0)

        def text_ok(ram):
            for i, ch in enumerate("GFX"):
                for row in range(8):
                    bits = font[ord(ch) * 8 + row]
                    for col in range(2):
                        want = 0
                        for k in range(4):
                            want |= m1(3 if bits & (128 >> (col * 4 + k)) else 0, k)
                        if ram[at(8 + i * 2 + col, 16 + row)] != want:
                            return False
            return True

        def picture_ok(ram):
            band = all(ram[at(x, y)] == 0x0F for x in (0, 40, 79) for y in (0, 3, 7))
            sp = [ram[at(10, 50)], ram[at(11, 50)], ram[at(10, 51)], ram[at(11, 51)]]
            want = [(0x55 & 0x0F) | 0xF0, (0x55 & 0xF0) | 0x0F, 0xAA, 0x55]
            return band and sp == want and text_ok(ram)

        s.line("clear; gfxt; echo mark_a=$?", settle=0)
        for _ in range(100):
            s.frames(20)
            if ga() == 0x8D and s.byte(sym["GFX_SHOWN"]) == 1:
                break
        s.frames(30)
        check("%s: gfx_open(1): the gate array in Mode 1, the program holds the screen" % label,
              ga() == 0x8D and s.byte(sym["GFX_OWNER"]) != 0, lambda: "ga=%02x" % ga())
        check("%s: the band, the text in the font's bits, the sprite through its mask" % label,
              picture_ok(scr()), lambda: scr()[:16].hex())
        s.fkey(2)
        s.frames(150)
        check("%s: CTRL+F2: Mode 2 and the other console" % label, ga() == 0x8E and "login:" in s.text()
              and s.byte(sym["GFX_SHOWN"]) == 0, s.text)
        s.fkey(1)
        s.frames(150)
        check("%s: CTRL+F1: the program's mode, and it drew its picture again" % label,
              ga() == 0x8D and picture_ok(scr()), lambda: "ga=%02x" % ga())
        s.fkey(3)                       # tty3: a new console, if there is memory for it
        s.frames(150)
        if s.byte(sym["GFX_SHOWN"]):
            check("%s: CTRL+F3 without memory for another console: the picture stays" % label,
                  ga() == 0x8D and picture_ok(scr()), lambda: "ga=%02x" % ga())
        else:
            check("%s: CTRL+F3: Mode 2 and tty3" % label, ga() == 0x8E and "[tty3]" in s.text(), s.text)
            s.fkey(1)
            s.frames(150)
        hold(" ")
        ok = s.wait_for("mark_a=0", frames=1500)
        s.frames(20)
        t = s.text()
        check("%s: SPACE: gfx_close; the console is back with what was on it, and the program's output" % label,
              ok and ga() == 0x8E and "before" in t and "press=0" in t and ("after lost=1 state=2 saved=f5 5f aa 55" in t or "after lost=2 state=2 saved=f5 5f aa 55" in t), s.text)

        s.line("clear; gfxt; echo mark_b=$?", settle=0)
        for _ in range(100):
            s.frames(20)
            if ga() == 0x8D:
                break
        s.frames(250)                   # (its picture first: the text takes a while in C++)
        hold("q")
        ok = s.wait_for("mark_b=3", frames=1500)
        check("%s: a program that ends without gfx_close gives the screen back" % label,
              ok and ga() == 0x8E and s.byte(sym["GFX_OWNER"]) == 0, s.text)

        s.line("clear; gfxt; echo mark_c=$?", settle=0)
        for _ in range(100):
            s.frames(20)
            if ga() == 0x8D:
                break
        s.ctrl("c")
        ok = s.wait_for("mark_c=", frames=1500)
        check("%s: CTRL+C: the program ends, the console is back" % label, ok and ga() == 0x8E, s.text)
        ok = cctest.until(s, "echo still here", "mark_d")
        check("%s: and the shell takes commands" % label, ok and "still here" in s.text(), s.text)

        s.line("clear; gfxt &", settle=0)    # (a line of its own: the job in the background)
        s.wait_for("gfx_open", frames=1500)
        s.frames(50)
        check("%s: in the background gfx_open is refused (ENOTTY)" % label,
              "gfx_open: 25" in s.text() and ga() == 0x8E, s.text)

        s.line("clear; gfxt 0; echo mark_f=$?", settle=0)
        for _ in range(100):
            s.frames(20)
            if ga() == 0x8C:
                break
        s.frames(250)
        ram = scr()
        m0 = 0x0C       # Mode 0, pen 2 in both pixels: ink bit 1 is bits 3 and 2
        check("%s: Mode 0: the gate array, and the band in pen 2" % label,
              ga() == 0x8C and all(ram[at(x, 2)] == m0 for x in (0, 79)), lambda: "%02x %02x" % (ga(), ram[0]))
        hold(" ")
        check("%s: and back" % label, s.wait_for("mark_f=0", frames=1500) and ga() == 0x8E, s.text)

        if label == "128K":
            return
        # C#: LinCPC.Graphics
        s.line("clear; gfxcs; echo mark_g=$?", settle=0)
        for _ in range(200):
            s.frames(20)
            if ga() == 0x8D and s.byte(sym["GFX_SHOWN"]) == 1:
                break
        s.frames(600)                   # (C# draws the text slowly)
        ram = scr()
        check("%s: C#: Screen.Open, Fill, Pen, Text, BlitMasked" % label, ga() == 0x8D and picture_ok(ram),
              lambda: "ga=%02x %s" % (ga(), ram[:16].hex()))
        check("%s: C#: Blit from a place in an array, Copy, Plot" % label,
              [ram[at(20, 60)], ram[at(21, 60)], ram[at(30, 60)], ram[at(31, 60)], ram[at(0, 100)]]
              == [0x00, 0xAA, 0x00, 0xAA, 0x80],
              lambda: "%02x %02x %02x %02x %02x" % (ram[at(20, 60)], ram[at(21, 60)], ram[at(30, 60)],
                                                     ram[at(31, 60)], ram[at(0, 100)]))
        s.fkey(2)
        s.frames(150)
        s.fkey(1)
        s.frames(800)
        check("%s: C#: away and back, Wait() says to draw again" % label, ga() == 0x8D and picture_ok(scr()),
              lambda: "ga=%02x" % ga())
        hold(" ")
        ok = s.wait_for("mark_g=0", frames=3000)
        s.frames(20)
        check("%s: C#: Keyboard, Close, Save into a place in an array, a mode that is none" % label,
              ok and ga() == 0x8E and "mode 3 refused" in s.text()
              and "after lost=1 shown=True mode=-1 saved=f5 5f aa 55" in s.text(), s.text)
        s.line("clear; gfxcs &", settle=0)
        ok = s.wait_for("console on the screen", frames=3000)
        check("%s: C#: in the background, Open throws" % label, ok and ga() == 0x8E, s.text)

        # C#: Scene, Font, Check, the keys into an array (gfxsc)
        s.line("clear; gfxsc; echo mark_s=$?", settle=0)
        for _ in range(200):
            s.frames(20)
            if s.byte(sym["GFX_SHOWN"]) == 1 and ga() == 0x8C:
                break
        s.frames(600)
        ram = scr()
        got = [ram[at(0, 16)], ram[at(4, 16)], ram[at(10, 36)], ram[at(40, 116)], ram[at(60, 76)],
               ram[at(0, 1)], ram[at(1, 1)]]
        check("%s: C#: Scene: the tiles, a sprite by Put, one by Sprites, a hidden one; Font.Write" % label,
              got == [0xC0, 0x0C, 0x8C, 0xC8, 0xC0, 0xCC, 0x88], lambda: " ".join("%02x" % b for b in got))
        s.cpc.key_down("x")
        s.frames(3)
        s.cpc.key_up("x")               # (a short press: Keyboard.Read with 20 bytes still has it)
        s.frames(300)
        ram = scr()
        got = [ram[at(10, 36)], ram[at(30, 66)], ram[at(0, 16)], ram[at(0, 172)]]
        check("%s: C#: Put moves it, the old place drawn again; Touch; a covered row left alone" % label,
              got == [0x0C, 0x8C, 0x0C, 0x0C], lambda: " ".join("%02x" % b for b in got))
        s.fkey(2)
        s.frames(150)
        s.fkey(1)
        s.frames(800)
        ram = scr()
        check("%s: C#: away and back, Check() says to draw again" % label,
              ga() == 0x8C and [ram[at(0, 16)], ram[at(30, 66)]] == [0x0C, 0x8C],
              lambda: "ga=%02x %02x %02x" % (ga(), ram[at(0, 16)], ram[at(30, 66)]))
        hold(" ")
        ok = s.wait_for("mark_s=0", frames=3000)
        s.frames(20)
        check("%s: C#: Keyboard.Read into 10 bytes; Font.Render; Rle.UnpackLine" % label,
              ok and "scene lost=1 xs=1 pic=1360 rle=7,10,-1 1,2,3,9,9,4,4,4,4,4 too long" in s.text(), s.text)

        # the example game (sdk/examples/comet.cpp, comet.cs): its score line, the ship moves, ESC
        def ship_x():                   # the ship's tip, white: pen 4 in the right, then the left pixel
            ram = scr()
            for x in range(76):
                if ram[at(x + 3, 188)] == 0x10 and ram[at(x + 4, 188)] == 0x20:
                    return x
            for x in range(73):         # (a star that passed close by blanks pixels of the tip until the ship is
                if ram[at(x, 195)] == 0x04 and ram[at(x + 7, 195)] == 0x08:     # drawn again: its base, then)
                    return x
            return -1

        for game, wait in (("comet", 300), ("cometcs", 900)):
            until(s, "cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (game, game, game), "g" + game)
            s.line("clear; %s; echo mark_h=$?" % game, settle=0)
            for _ in range(2000):
                s.frames(2)
                if ga() == 0x8C:
                    break
            heard = set()               # the jingle at the start: C5 E5 G5 on channel A
            for _ in range(wait // 2):
                r = s.cpc.psg_regs()
                if r[8]:
                    heard.add(r[0] | (r[1] & 15) << 8)
                s.frames(2)
            check("%s: %s: the jingle at the start (snd.h, LinCPC.Audio): C5 E5 G5" % (label, game),
                  {119, 95, 80} <= heard, lambda: sorted(heard))
            ram = scr()
            first = ship_x()
            for _ in range(50):         # (an asteroid beside the ship may hide its tip and base for a moment;
                if first >= 0:          # the ship stays where it is without a key)
                    break
                s.frames(2)
                first = ship_x()
            s.cpc.key_down("x")
            s.frames(wait // 3)
            s.cpc.key_up("x")
            s.frames(30)
            moved = ship_x()
            digit0 = [ram[at(x, 3)] for x in range(4)]      # "0" in pen 1 (yellow) on black: bits 7 and 6
            check("%s: %s: Mode 0, the score line, the ship moves right with X" % (label, game),
                  ga() == 0x8C and first == 36 and moved > first and any(digit0)
                  and all(b & 0x3F == 0 for b in digit0), lambda: "ga=%02x ship %d -> %d %s" % (ga(), first, moved, digit0))
            s.cpc.key_down(3)          # ESC
            s.frames(20)
            s.cpc.key_up(3)
            ok = s.wait_for("mark_h=0", frames=3000)
            check("%s: %s: ESC ends it, the console is back, without the keys of the game" % (label, game),
                  ok and ga() == 0x8E and "points at best" in s.text() and "xx" not in s.text()
                  and s.byte(sym["SND_OWNER"]) == 0, s.text)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    os.makedirs(BUILD, exist_ok=True)
    which = sys.argv[1] if len(sys.argv) > 1 else "576K"
    run(which)
    print("gfx: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
