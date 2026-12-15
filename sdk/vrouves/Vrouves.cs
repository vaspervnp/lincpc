// Vrouves.cs - Let's Go for Vrouves (Πάμε για βρούβες): a tower defence of the villagers of Zoniana,
// Crete, against Frankenstein & Moreau Co. A port to C# for LinCPC (plan item 47) of the user's own
// game for the Amstrad CPC, VrouvesCPC, written in Z80 assembly: its twenty stages, nine defenders
// and three kinds of invaders, its rules to the number, its pictures, texts (English and Greek),
// sounds and music, made into data files by tools/vrouves.py.
//
//     vrouves [directory of the data]          (/usr/share/vrouves if nothing is said)
//
// The keys are the CPC game's (docs/USAGE.md): the cursor keys, Q A O P or the joystick move the
// cursor, 1-9 choose a defender, SPACE / RETURN / ENTER / COPY / fire build, S or DEL sell, N calls
// the next wave, H pauses, ESC asks and a second ESC quits, L switches English / Greek, M the music.
// It takes the whole screen in Mode 0 (LinCPC.Graphics): the village is a Scene, the font the
// game's own. A RAM expansion is needed, as for C# programs in general.
//
// Files: Vrouves.cs (this: the program, its data, text, sound), Game.cs (the rules), Draw.cs (a
// stage on the screen, the keys), Title.cs (the title pages, the high scores), Gen.cs (made by
// tools/vrouves.py: the numbers of what the data files hold).
using System;
using System.IO;
using LinCPC.Graphics;
using LinCPC.Audio;

string dir = args.Length > 0 ? args[0] : "/usr/share/vrouves";
Res res;
try
{
    res = new Res(dir);
}
catch (IOException e)
{
    Console.WriteLine("vrouves: " + e.Message);
    return 1;
}
try
{
    Screen.Open(0);
}
catch (InvalidOperationException e)
{
    Console.WriteLine("vrouves: " + e.Message);
    return 1;
}
res.Open();
var title = new Title(res);
int best = 0;
#if HSTEST
title.Scored(9999);                                 // (lcs -D HSTEST, for tests/vrouves.py: as if a game had
#endif                                              // just scored 9999, as VrouvesCPC's rasm -DHSTEST=1)
while (title.Show())
{
    res.Seed ^= (ushort)(res.Frames & 255);
    int score = 0, stage = 0;
    res.Lives = Title.DifLives[res.Difficulty];
    while (true)
    {
        var game = new Game(res, stage, score);
        bool on = game.Run();
        if (!on)                                    // ESC: the score counts all the same
        {
            score = game.Score;
            break;
        }
        if (game.GameOver == 2)                     // lost: with a life left, the same stage again
        {
            if (res.Lives > 0)
            {
                res.Lives--;
                continue;                           // (with the score as it was when it began)
            }
            break;
        }
        score = game.Score;                         // won: the next stage, after the last the wedding
        if (++stage == Stage.Count)
        {
            title.Ending();
            break;
        }
    }
    best = Math.Max(best, score);
    title.Scored(score);
}
Sound.Close();
Screen.Close();
Console.WriteLine($"vrouves: {best} points at best");
return 0;

// A data file of tools/vrouves.py: "VRV1", the number of sections, (offset, length) words, sections.
// Only the table is held: a section is read from the file when it is taken (the whole file and the
// copies of its sections would be more than the heap has room for).
class Dat : IDisposable
{
    readonly FileStream f;
    readonly byte[] tab;

    public Dat(string path)
    {
        f = File.OpenRead(path);
        var h = new byte[5];
        if (f.Read(h, 0, 5) != 5 || h[0] != 'V' || h[1] != 'R' || h[2] != 'V' || h[3] != '1')
        {
            f.Close();
            throw new IOException(path + ": not a data file of the game");
        }
        tab = new byte[h[4] * 4];
        f.ReadExactly(tab, 0, tab.Length);
    }

    public void Dispose() { f.Close(); }

    public int Off(int s) => tab[s * 4] | (tab[s * 4 + 1] << 8);
    public int Len(int s) => tab[s * 4 + 2] | (tab[s * 4 + 3] << 8);

    // section s as an array of its own (with room for `extra` bytes more at its end)
    public byte[] Take(int s, int extra = 0)
    {
        var a = new byte[Len(s) + extra];
        Take(s, a, 0);
        return a;
    }

    // to read section s a piece at a time
    public void Seek(int s) { f.Seek(Off(s), SeekOrigin.Begin); }
    public int Read(byte[] into, int at, int n) => f.Read(into, at, n);

    // n bytes from `offset` in section s
    public void ReadAt(int s, int offset, byte[] into, int at, int n)
    {
        f.Seek(Off(s) + offset, SeekOrigin.Begin);
        f.ReadExactly(into, at, n);
    }

    // or into an array there is
    public void Take(int s, byte[] into, int at)
    {
        f.Seek(Off(s), SeekOrigin.Begin);
        f.ReadExactly(into, at, Len(s));
    }
}

// What the whole game shares: the data, the font and text, sound, the language, lives, the dice.
class Res
{
    public readonly string Dir;
    readonly byte[] pens, glyphs, strEn, strGr, strData, score, sfxTab, sfxNotes, melody, bass;
    public readonly byte[] Images, EnemyFrames;
    public byte[] Tiles, TileMap;                   // the stage's: one buffer for all of them, and the scene
    public Scene Scene;
    public int Lang, Difficulty, Lives;
    public bool MusicOn = true;
    Font font;
    byte[] stageEn, stageGr;                        // the stage's three texts, both languages
    int[] stageAt = new int[6];
    public const int StageText = 1000;
    public int StageId => StageText;
    public int WinId => StageText + 1;
    public int LoseId => StageText + 2;

    public Res(string dir)
    {
        Dir = dir;
        using var d = new Dat(Path("vrouves.dat"));
        pens = d.Take(Section.Pens);
        glyphs = d.Take(Section.Glyphs);
        Images = d.Take(Section.Images);
        EnemyFrames = d.Take(Section.EnemyFrames);
        strEn = d.Take(Section.StringsEn);
        strGr = d.Take(Section.StringsGr);
        strData = d.Take(Section.StringData);
        score = d.Take(Section.ScoreText);
        sfxTab = d.Take(Section.SfxTable);
        sfxNotes = d.Take(Section.SfxNotes);
        melody = d.Take(Section.Melody);
        bass = d.Take(Section.Bass);
    }

    public string Path(string name) => System.IO.Path.Combine(Dir, name);

    public void Open()
    {
        font = new Font(glyphs, 8, 4);
        Tiles = new byte[Game.TileBytes];
        TileMap = new byte[20 * 14];
        Scene = Game.MakeScene(this, Tiles, TileMap);
        SetPens();
    }

    public void SetPens()
    {
        for (int i = 0; i < 16; i++)
            Screen.SetInk(i, (Colour)pens[i]);
        Screen.SetBorder(Colour.Black);
    }

    // ---- the dice (main.asm: rand, a 16-bit xorshift; the seed takes the frame count at the title) ----
    public ushort Seed = 0xA5F3;                    // (16 bits, as the CPC's: plan item 69)

    public byte Rand()
    {
        int h = Seed >> 8, l = Seed & 255, a;
        int c = 0;                                  // (the CPC's carry, as it comes in: taken as clear)
        a = (h >> 1) | (c << 7); c = h & 1;         // ld a,h  rra
        a = (l >> 1) | (c << 7); c = l & 1;         // ld a,l  rra
        h = a ^ h;                                  // xor h   ld h,a
        a = (l >> 1); c = l & 1;                    // ld a,l  rra (carry clear after xor)
        a = (h >> 1) | (c << 7);                    // ld a,h  rra
        l = a ^ l;                                  // xor l   ld l,a
        h = l ^ h;                                  // xor h   ld h,a
        Seed = (ushort)((h << 8) | l);
        return (byte)h;
    }

    // ---- time: 50ths of a second since the start ----
    readonly int start = Environment.TickCount;
    public int Frames => (Environment.TickCount - start) / 20;

    // ---- the keys, for the title: read once a frame (Draw.cs has the same for a stage) ----
    readonly byte[] keys = new byte[20];            // what is down, then what was pressed since the last look

    public void Poll() { Keyboard.Read(keys); }

    public bool Hit(Key k)                          // pressed since the last look
    {
        int i = (int)k;
        return (keys[10 + (i >> 3)] & (1 << (i & 7))) != 0;
    }

    public bool FireHit() => Hit(Key.Space) || Hit(Key.Return) || Hit(Key.Enter) || Hit(Key.Copy) || Hit(Key.Fire1)
                             || Hit(Key.Fire2);

    // ---- text: a string is glyph numbers, 0xFE between lines, 0xFF at the end ----
    public void StageTexts(Dat d)
    {
        stageEn = new byte[d.Len(StageSection.StageEn) + d.Len(StageSection.WinEn) + d.Len(StageSection.LoseEn)];
        stageGr = new byte[d.Len(StageSection.StageGr) + d.Len(StageSection.WinGr) + d.Len(StageSection.LoseGr)];
        int ae = 0, ag = 0;
        for (int k = 0; k < 3; k++)
        {
            int se = StageSection.StageEn + 2 * k, sg = se + 1;
            stageAt[k] = ae;
            stageAt[3 + k] = ag;
            d.Take(se, stageEn, ae);
            d.Take(sg, stageGr, ag);
            ae += d.Len(se);
            ag += d.Len(sg);
        }
    }

    // the bytes a text is in, and where it starts there
    public byte[] Text(int id, out int at)
    {
        if (id >= StageText)
        {
            at = stageAt[(Lang == 0 ? 0 : 3) + id - StageText];
            return Lang == 0 ? stageEn : stageGr;
        }
        byte[] tab = Lang == 0 ? strEn : strGr;
        at = tab[id * 2] | (tab[id * 2 + 1] << 8);
        return strData;
    }

    public void SetInk(int ink, int paper) { font.SetPens(ink, paper); }

    public int Length(int id)                       // of its first line
    {
        byte[] t = Text(id, out int at);
        return LineLength(t, at);
    }

    public static int LineLength(byte[] t, int at)
    {
        int n = 0;
        while (t[at + n] < 0xFE)
            n++;
        return n;
    }

    public void Write(int col, int y, int id)
    {
        byte[] t = Text(id, out int at);
        WriteBytes(col, y, t, at);
    }

    public void WriteBytes(int col, int y, byte[] t, int at)       // line after line
    {
        while (true)
        {
            int n = LineLength(t, at);
            font.Write(col * 2, y, t, at, n);
            if (t[at + n] == 0xFF)
                return;
            at += n + 1;
            y += 8;
        }
    }

    public void Centered(int y, int id)
    {
        byte[] t = Text(id, out int at);
        font.Write((40 - LineLength(t, at)) / 2 * 2, y, t, at, LineLength(t, at));
    }

    public void Render(byte[] into, int x, int stride, int id)    // the first line into memory
    {
        byte[] t = Text(id, out int at);
        int n = Math.Min(LineLength(t, at), (stride - x) / 2);
        font.Render(into, x, stride, t, at, n);
    }

    readonly byte[] num = new byte[8];

    public void Number(int col, int y, int value, int digits, bool zeros)
    {
        int n = (byte)digits;                       // (bytes and shorts: worked out in 16 bits)
        if (n > 8)
            n = 8;
        if (value >= 0 && value <= 32767)
        {
            int v = (short)value;
            for (int k = n - 1; k >= 0; k--)
            {
                num[k] = (byte)(Glyph.Zero + v % 10);
                v /= 10;
            }
        }
        else
            for (int k = n - 1; k >= 0; k--)
            {
                num[k] = (byte)(Glyph.Zero + value % 10);
                value /= 10;
            }
        for (int k = 0; k < n - 1 && !zeros && num[k] == Glyph.Zero; k++)
            num[k] = Glyph.Space;
        font.Write(col * 2, y, num, 0, n);
    }

    public void Char(int col, int y, int g)
    {
        num[0] = (byte)g;
        font.Write(col * 2, y, num, 0, 1);
    }

    public void RenderBytes(byte[] into, int offset, int stride, byte[] t, int at, int n)
    {
        font.Render(into, offset, stride, t, at, n);
    }

    public void ScoreLine(int col, int y, int points)   // "SCORE 01903 LIVES 3"
    {
        int at = 0;
        if (Lang != 0)                              // (the Greek pair follows the English one)
            for (int k = 0; k < 2; k++)
                at += LineLength(score, at) + 1;
        int n = LineLength(score, at);
        font.Write(col * 2, y, score, at, n);
        Number(col + n, y, points, 5, true);
        int at2 = at + n + 1, n2 = LineLength(score, at2);
        font.Write((col + n + 5) * 2, y, score, at2, n2);
        Number(col + n + 5 + n2, y, Lives, 1, true);
    }

    public void ScoreDigits(int col, int y, int points) // only the score's digits (a kill: plan item 85)
    {
        int at = 0;
        if (Lang != 0)
            for (int k = 0; k < 2; k++)
                at += LineLength(score, at) + 1;
        Number(col + LineLength(score, at), y, points, 5, true);
    }

    public void Percent(int col, int y, int factor)     // the neighbour bonus: +50%, +20%, -20%, -50%
    {
        num[0] = (byte)(factor >= 17 ? Glyph.Plus : Glyph.Minus);
        num[1] = (byte)(Glyph.Zero + (factor == 24 || factor == 8 ? 5 : 2));
        num[2] = Glyph.Zero;
        num[3] = Glyph.Percent;
        font.Write(col * 2, y, num, 0, 4);
    }

    // ---- sound: effects on channel C, by priority; the music on A and B (hw.asm) ----
    int sfxPrio;

    public void Sfx(byte id)
    {
        int at = 1 + id * 4, first = sfxTab[at] | (sfxTab[at + 1] << 8), n = sfxTab[at + 2], prio = sfxTab[at + 3];
        if (Sound.Busy(2) > 0 && sfxPrio > prio)
            return;                                 // something more important is sounding
        sfxPrio = prio;
        Sound.Stop(4);
        Sound.Play(2, sfxNotes, first, n);
    }

    int melAt, bassAt;
    bool silent;

    public void Music()                             // the queues fed as they empty
    {
        if (!MusicOn)
        {
            if (!silent)
            {
                Sound.Stop(3);
                silent = true;
            }
            return;
        }
        silent = false;
        melAt = Feed(0, melody, melAt);
        bassAt = Feed(1, bass, bassAt);
    }

    static int Feed(int ch, byte[] notes, int at)
    {
        int room = Sound.QueueLength - Sound.Busy(ch);
        if (room <= 0)
            return at;                              // (most turns: the queue is still full)
        int total = (short)notes.Length / Sound.NoteSize;  // (16 bits: a 32-bit division is up to 3.5 ms)
        while (room > 0)
        {
            int n = total - at < room ? total - at : room;
            int took = Sound.Play(ch, notes, at, n);
            if (took <= 0)
                break;
            at += took;
            room -= took;
            if (at >= total)
                at = 0;
        }
        return at;
    }
}
