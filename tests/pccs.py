#!/usr/bin/env python3
"""LinCPC's C# on the PC (plan item 49): the same program draws the same bytes there as on the CPC.

    python3 tests/pccs.py               (or: make test-pccs)

A C# program that draws with every routine of LinCPC.Graphics but Text (the PC has another font:
the CPC's is in its ROM) - fills across character rows, blits, a masked blit, Save, Copy, Plot,
a Scene whose sprites move, overlap, leave the map's edge, with a row covered and cells touched,
a Font written and rendered, the scroll offset - is built twice: by lcs for LinCPC and run in the
emulator, and by tools/pccs.py for .NET 10 and run there without a window (LINCPC_HEADLESS). The
screen's 16K and the scroll offset must be the same, byte for byte. Then Let's Go for Vrouves is
built for the PC and run headless through its title into stage 1 (SPACE), its screen dumped: the
village is drawn, the playfield's first row full. And the PC's sound: a tune is queued, Busy counts
it down as the frames go, and the samples (written to a WAV file instead of the system's sound) are a
C4 of the right pitch, a noise, then silence. The system's own outputs (AudioOut.cs: PulseAudio,
winmm, AudioQueue) are not reached from a test.

It wants .NET 10 (dotnet, or ~/.dotnet/dotnet) with Avalonia in reach (NuGet, or its cache), and an
emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576.
"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "pccstest")
bad = 0

DRAW = r"""using LinCPC.Graphics;

Screen.Open(0);
Screen.SetInk(5, Colour.Orange);
Screen.Fill(Screen.At(0, 0), Screen.Pen(1), 80, 10);
Screen.Fill(Screen.At(70, 5), Screen.Pen(5), 10, 30);
byte[] pat = new byte[60];
for (int i = 0; i < 60; i++) pat[i] = (byte)(i * 37);
Screen.Blit(Screen.At(3, 13), pat, 0, 6, 10);
byte[] m = new byte[48];
for (int i = 0; i < 24; i++) { m[2 * i] = (byte)(0xF0 ^ (i * 5)); m[2 * i + 1] = (byte)((i * 11) & ~m[2 * i]); }
Screen.BlitMasked(Screen.At(5, 14), m, 0, 4, 6);
byte[] sv = new byte[96];
Screen.Save(Screen.At(0, 8), sv, 0, 8, 12);
Screen.Blit(Screen.At(40, 100), sv, 0, 8, 12);
Screen.Copy(Screen.At(60, 150), Screen.At(0, 5), 12, 20);
for (int x = 0; x < 160; x += 3) Screen.Plot(x, 190 - x / 2, x & 15);
byte[] rl = { 3, 0x12, 0x34, 0x56, 140, 0xC3, 128, 2, 0xF0, 0x0F, 150, 0x3C, 128, 0 }, rows = new byte[2 * 24];
int rn = Rle.UnpackLine(rl, 0, rows, 0);           // two run-length coded lines, drawn
Rle.UnpackLine(rl, rn, rows, 24);
Screen.Blit(Screen.At(50, 60), rows, 0, 24, 2);

byte[] tiles = new byte[3 * 32];
for (int i = 0; i < 32; i++) { tiles[i] = Screen.Pen(2); tiles[32 + i] = Screen.Pen(3); tiles[64 + i] = (byte)(i * 7); }
byte[] map = new byte[10 * 6];
for (int i = 0; i < map.Length; i++) map[i] = (byte)((i * 7 + i / 10) % 3);
byte[] images = new byte[8 + 3 * 5 + 2 * 9];
images[0] = 8; images[1] = 0; images[2] = 3; images[3] = 5;
images[4] = 23; images[5] = 0; images[6] = 2; images[7] = 9;
for (int i = 0; i < 15; i++) images[8 + i] = (byte)((i & 1) != 0 ? Screen.Pen(4) & Screen.PixelBits(1) : Screen.Pen(6));
for (int i = 0; i < 18; i++) images[23 + i] = (byte)(Screen.Pen(i % 16) & Screen.PixelBits(i & 1));
var scene = new Scene(20, 40, 10, 6, 4, 8, tiles, map, images, 4);
scene.Put(0, 3, 5, 0);
scene.Put(1, 6, 7, 1);
scene.Put(2, 38, 44, 0);
scene.Put(3, 0, 0, 1);
scene.Flush();
for (int step = 0; step < 12; step++)
{
    scene.Put(0, 3 + step * 3, 5 + step * 2, step & 1);
    scene.Put(1, 30 - step * 2, 40 - step * 3, 1);
    if (step == 4) scene.Hide(3);
    if (step == 6) { map[23] = 2; scene.Touch(3, 2); scene.Cover(4, 1); }
    if (step == 9) { map[45] = 0; scene.Touch(5, 4); scene.Cover(0, 0); }
    scene.Flush();
}
byte[] glyphs = { 0, 0xE0, 0xA0, 0xE0, 0xA0, 0xE0, 0, 0,  0x18, 0x24, 0x42, 0x81, 0x42, 0x24, 0x18, 0 };
var font = new Font(glyphs, 8, 4);
font.SetPens(3, 1);
font.Write(2, 120, new byte[] { 0, 1, 1, 0 }, 0, 4);
font.SetPens(7, 0);
font.Write(50, 121, new byte[] { 1, 0 }, 0, 2);
byte[] pic = new byte[8 * 8];
font.Render(pic, 1, 8, new byte[] { 1, 0, 1 }, 0, 3);
Screen.Blit(Screen.At(30, 170), pic, 0, 8, 8);
Screen.Scroll(160);
byte[] keys = new byte[10];
for (;;)
{
    Screen.Wait();
    Keyboard.Read(keys);
    if ((keys[(int)Key.Space >> 3] & (1 << ((int)Key.Space & 7))) != 0)
        break;
}
Screen.Close();
Console.WriteLine("draw: done");
"""

SOUND = r"""using LinCPC.Audio;
using LinCPC.Graphics;

Screen.Open(1);
var tune = new byte[3 * Sound.NoteSize];
Sound.SetNote(tune, 0, Sound.Pitch(4, 0), 0, 12, 0, 10, 0);
Sound.SetNote(tune, 1, Sound.Pitch(4, 4), 0, 12, 2, 10, -3);
Sound.SetNote(tune, 2, 0, 9, 15, 1, 10, 0);
int queued = Sound.Play(1, tune);
int busy0 = Sound.Busy(1);
var t = System.Diagnostics.Stopwatch.StartNew();
while (Sound.Busy(1) > 1 && t.ElapsedMilliseconds < 3000) System.Threading.Thread.Sleep(10);
int ms = (int)t.ElapsedMilliseconds;
while (Sound.Busy(1) > 0 && t.ElapsedMilliseconds < 3000) System.Threading.Thread.Sleep(10);
int all = (int)t.ElapsedMilliseconds;
System.Threading.Thread.Sleep(400);                // (the silence after it, into the WAV too)
Console.WriteLine("sound: queued=" + queued + " busy=" + busy0 + " two-notes-ms=" + ms + " all-ms=" + all);
"""


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def pc_build(src, out, data=()):
    args = [sys.executable, os.path.join(ROOT, "tools", "pccs.py")] + src + ["-o", out]
    for d in data:
        args += ["--data", d]
    r = subprocess.run(args, capture_output=True, text=True)
    return r.returncode == 0, r.stdout + r.stderr


def pc_run(out, name, frames, dump, keys="", timeout=120):
    env = dict(os.environ, LINCPC_HEADLESS="1", LINCPC_FRAMES=str(frames), LINCPC_DUMP=dump,
               LINCPC_KEYS=keys, LINCPC_ROOT=os.path.join(out, "cpcroot"))
    exe = shutil.which("dotnet") or os.path.expanduser("~/.dotnet/dotnet")
    return subprocess.run([exe, os.path.join(out, "bin", name + ".dll")], env=env, capture_output=True,
                          text=True, timeout=timeout)


def at(x, y):
    return ((y & 7) << 11) + (y >> 3) * 80 + x


def main():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    work = tempfile.mkdtemp(prefix="pccs")
    src = os.path.join(work, "draw.cs")
    open(src, "w").write(DRAW)

    # ---- on the PC ----
    out = os.path.join(BUILD, "draw")
    ok, log = pc_build([src], out)
    if not check("pccs builds the program for .NET 10", ok, log):
        return 1
    dump = os.path.join(BUILD, "draw.dump")
    if os.path.exists(dump):
        os.remove(dump)
    r = pc_run(out, "draw", 30, dump)
    check("it runs without a window, the screen dumped", r.returncode == 0 and os.path.exists(dump),
          r.stdout + r.stderr)
    pcd = open(dump, "rb").read() if os.path.exists(dump) else bytes(0x4014)

    # ---- on the CPC ----
    subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcs.py"), "draw.cs", "-o", "DRAW"],
                   cwd=work, check=True, stdout=subprocess.DEVNULL)
    dsk = os.path.join(BUILD, "draw.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "LINPK")
    subprocess.run(["iDSK", dsk, "-i", os.path.join(work, "DRAW"), "-t", "2"], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    s = cctest.login(dsk)
    cctest.until(s, "cp /media/fd0/draw /tmp/draw; chmod 755 /tmp/draw", "cp")
    s.line("clear; /tmp/draw; echo dr=$?", settle=0)
    for _ in range(300):
        s.frames(20)
        if s.word(s.sym["GFX_OFF"]) == 160 and s.byte(s.sym["GFX_SHOWN"]) == 1:
            break
    s.frames(50)
    cpc = s.screen_ram()
    off = s.word(s.sym["GFX_OFF"])
    diff = [i for i in range(0x4000) if cpc[i] != pcd[i]]
    check("the CPC and the PC drew the same 16K (%d bytes differ)" % len(diff), not diff,
          lambda: "first: " + ", ".join("%04x cpc %02x pc %02x" % (i, cpc[i], pcd[i]) for i in diff[:12]))
    check("and the same scroll offset (%d, %d)" % (off, pcd[0x4001] | pcd[0x4002] << 8),
          off == (pcd[0x4001] | pcd[0x4002] << 8) == 160)
    check("something was drawn at all (the scene's place is not blank)",
          sum(1 for y in range(40, 88) for x in range(20, 60) if cpc[at(x, y)]) > 500)
    s.cpc.key_down(ord(" "))
    s.frames(10)
    s.cpc.key_up(ord(" "))
    check("SPACE ends it on the CPC", s.wait_for("dr=0", frames=1500), s.text)

    # ---- Let's Go for Vrouves on the PC ----
    vsrc = [os.path.join(ROOT, "sdk", "vrouves", f) for f in ("Vrouves.cs", "Game.cs", "Draw.cs", "Title.cs", "Gen.cs")]
    vout = os.path.join(BUILD, "vrouves")
    ok, log = pc_build(vsrc, vout, [os.path.join(ROOT, "sdk", "vrouves", "data") + "=/usr/share/vrouves"])
    check("Let's Go for Vrouves builds for .NET 10, its data under the CPC's root", ok, log)
    vd = os.path.join(BUILD, "vrouves.dump")
    if os.path.exists(vd):
        os.remove(vd)
    r = pc_run(vout, "vrouves", 600, vd, keys="200:47+ 205:47-")
    ok = r.returncode == 0 and os.path.exists(vd)
    v = open(vd, "rb").read() if ok else bytes(0x4014)
    check("SPACE on the title: stage 1, the village from edge to edge (Mode %d)" % v[0x4000],
          ok and v[0x4000] == 0 and all(v[at(x, 17)] for x in range(80)), r.stdout + r.stderr)
    home = os.path.join(vout, "cpcroot", "home")
    check("its $HOME is under the CPC's root", os.path.isdir(home))

    # ---- sound ----
    ssrc = os.path.join(work, "sound.cs")
    open(ssrc, "w").write(SOUND)
    sout = os.path.join(BUILD, "sound")
    ok, log = pc_build([ssrc], sout)
    wav = os.path.join(BUILD, "sound.wav")
    os.environ["LINCPC_AUDIO"] = "wav:" + wav
    r = pc_run(sout, "sound", 100000, os.path.join(BUILD, "sound.dump"), timeout=60) if ok else None
    del os.environ["LINCPC_AUDIO"]
    line = [l for l in (r.stdout.splitlines() if r else []) if l.startswith("sound:")]
    f = dict(p.split("=") for p in line[0].split()[1:]) if line else {}
    check("sound: three notes queued, Busy counts them down in their 30 frames (%s)" % (line[0] if line else "?"),
          f.get("queued") == "3" and f.get("busy") == "3" and 300 <= int(f.get("two-notes-ms", 0)) <= 700
          and 500 <= int(f.get("all-ms", 0)) <= 1000, (r.stdout + r.stderr) if r else log)

    # what was played, from the WAV file: C4 for 10 frames, E4 falling and fading, a noise, then silence
    import struct, wave
    ok = os.path.exists(wav)
    if ok:
        w = wave.open(wav)
        rate = w.getframerate()
        pcm = struct.unpack("<%dh" % w.getnframes(), w.readframes(w.getnframes()))
        start = next((i for i, v in enumerate(pcm) if v), len(pcm))
        frame = rate // 50
        tone = pcm[start + frame:start + 9 * frame]             # (C4: frames 1-8 of it)
        rises = [i for i in range(1, len(tone)) if tone[i] and not tone[i - 1]]
        hz = (len(rises) - 1) * rate / (rises[-1] - rises[0]) if len(rises) > 2 else 0
        noise = pcm[start + 21 * frame:start + 29 * frame]
        flips = sum(1 for i in range(1, len(noise)) if (noise[i] != 0) != (noise[i - 1] != 0))
        after = pcm[start + 32 * frame:start + 40 * frame]
        check("the sound as a WAV (LINCPC_AUDIO=wav:): C4 at %.1f Hz (261.5), a noise (%d edges), silence after"
              % (hz, flips), 256 < hz < 267 and flips > 100 and after and not any(after))
    else:
        check("the sound as a WAV (LINCPC_AUDIO=wav:)", False)

    shutil.rmtree(work, ignore_errors=True)
    print("%d failed" % bad if bad else "pccs: all ok")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
