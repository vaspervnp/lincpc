// Title.cs - the title screen (title.asm): the village and the keys, the story, the defenders, the
// invaders and the high scores, a page every nine seconds or at RIGHT; D the difficulty, L the
// language, M the music, SPACE / fire to play, ESC to leave the game. The high scores (hiscore.asm)
// are kept in ~/.vrouves; a game good enough for them asks for three letters. And the ending
// (main.asm: ending_show): the wedding feast at the school, until SPACE / fire.
using System;
using System.IO;
using LinCPC.Graphics;

class Title
{
    public static readonly int[] DifLives = { 3, 2, 0, 4 };     // lives.asm: normal, hard, no retries, easy
    const int Pages = 6, HsPage = 5, PageFrames = 450, HsN = 8;

    readonly Res res;
    readonly byte[] hs, line = new byte[80];
    // Held only while the title is shown: in a stage the heap needs the room. The largest, the texts,
    // are in res.Tiles (the stage's tiles are not there yet), and so is a piece at a time of the
    // picture of the village as it is drawn, and the big text as it is made.
    byte[] strEn, strGr, strData, raw, nameChars;
    const int ArtAt = 2400, ArtPiece = 512, BigAt = 2944;     // (the texts are 2.3K; res.Tiles 3.6K)
    readonly string hsPath;
    int page, hsNew = -1;

    public Title(Res res)
    {
        this.res = res;
        using var d = new Dat(res.Path("title.dat"));
        hs = new byte[4 + HsN * 5];
        string home = Environment.GetEnvironmentVariable("HOME");
        hsPath = Path.Combine(string.IsNullOrEmpty(home) ? "/tmp" : home, ".vrouves");
        if (!HsLoad())
        {
            hs[0] = (byte)'V'; hs[1] = (byte)'R'; hs[2] = (byte)'V'; hs[3] = (byte)'1';
            Array.Copy(d.Take(TitleSection.HiScores), 0, hs, 4, HsN * 5);
        }
    }

    void Load()
    {
        using var d = new Dat(res.Path("title.dat"));
        strEn = d.Take(TitleSection.StringsEn);
        strGr = d.Take(TitleSection.StringsGr);
        strData = res.Tiles;
        d.Take(TitleSection.StringData, strData, 0);
        raw = d.Take(TitleSection.Raw);
        nameChars = d.Take(TitleSection.NameChars);
    }

    void Drop()
    {
        strEn = strGr = strData = raw = nameChars = null;
    }

    bool HsLoad()
    {
        try
        {
            byte[] b = File.ReadAllBytes(hsPath);
            if (b.Length != hs.Length || b[0] != 'V' || b[1] != 'R' || b[2] != 'V' || b[3] != '1')
                return false;
            Array.Copy(b, hs, hs.Length);
            return true;
        }
        catch (IOException)
        {
            return false;
        }
    }

    void HsWrite()
    {
        try
        {
            File.WriteAllBytes(hsPath, hs);
        }
        catch (IOException)
        {
        }
    }

    // ---- the title until SPACE / fire (true) or ESC (false) ----
    public bool Show()
    {
        Load();
        bool play = Showing();
        Drop();
        return play;
    }

    bool Showing()
    {
        res.SetPens();
        DrawAll();
        int start = res.Frames;
        while (true)
        {
            if (Screen.Wait())
                DrawAll();
            res.Music();
            res.Poll();
            if (res.Hit(Key.Esc))
                return false;
            if (res.Hit(Key.L))
            {
                res.Lang ^= 1;
                DrawAll();
            }
            if (res.Hit(Key.D))
            {
                res.Difficulty = (res.Difficulty + 1) & 3;
                Difficulty();
            }
            if (res.Hit(Key.M))
                res.MusicOn = !res.MusicOn;
            if (res.FireHit())
                return true;
            if (res.Hit(Key.Right) | res.Hit(Key.JoyRight) || res.Frames - start >= PageFrames)
            {
                start = res.Frames;
                page = (page + 1) % Pages;
                Page();
            }
        }
    }

    void DrawAll()
    {
        Static();
        Page();
    }

    void Fill(int x, int y, int w, int h, int pen) { Screen.Fill(Screen.At(x, y), Screen.Pen(pen), w, h); }

    // the text of the title's own (T_*) in the language
    int TText(int id)
    {
        byte[] tab = res.Lang == 0 ? strEn : strGr;
        return tab[id * 2] | (tab[id * 2 + 1] << 8);
    }

    void TCentered(int y, int id)
    {
        int at = TText(id);
        res.WriteBytes((40 - Res.LineLength(strData, at)) / 2, y, strData, at);
    }

    // a text of TITLE_RAW: English, Greek, one after the other
    int Raw(int k)
    {
        int at = 0;
        for (int n = 2 * k + res.Lang; n > 0; n--)
            at += Res.LineLength(raw, at) + 1;
        return at;
    }

    void RawCentered(int y, int k)
    {
        int at = Raw(k);
        res.WriteBytes((40 - Res.LineLength(raw, at)) / 2 & ~1, y, raw, at);
    }

    // Text twice as wide and high (gfx.asm: text_big): written into memory as usual, then each pixel
    // made two and each line two.

    void Big(int x, int y, int ink, byte[] t, int at, int n)
    {
        byte[] b = res.Tiles;
        int stride = n * 2, row = BigAt + stride * 8;
        res.SetInk(ink, 0);
        res.RenderBytes(b, BigAt, stride, t, at, n);
        for (int r = 0; r < 8; r++)
        {
            for (int i = 0; i < stride; i++)
            {
                int v = b[BigAt + r * stride + i];
                b[row + 2 * i] = (byte)((v & 0xAA) | ((v & 0xAA) >> 1));
                b[row + 2 * i + 1] = (byte)((v & 0x55) | ((v & 0x55) << 1));
            }
            Screen.Blit(Screen.At(x, y + 2 * r), b, row, stride * 2, 1);
            Screen.Blit(Screen.At(x, y + 2 * r + 1), b, row, stride * 2, 1);
        }
    }

    void Static()                                   // title_static
    {
        Fill(0, 0, 80, 40, 0);
        Fill(0, 168, 80, 32, 0);
        Fill(0, 37, 80, 2, 2);
        Fill(0, 168, 80, 2, 2);
        byte[] t = res.Text(Str.STitle, out int at);
        int n = Res.LineLength(t, at);
        Big((80 - n * 4) / 2, 10, 8, t, at, n);
        res.SetInk(8, 0);
        TCentered(172, TStr.Start);
        res.SetInk(5, 0);
        res.Centered(181, Str.SLanghint);
        res.SetInk(4, 0);
        TCentered(190, TStr.Credit);
        Difficulty();
    }

    void Difficulty()                               // title_dif
    {
        Fill(0, 27, 80, 8, 0);
        res.SetInk(7, 0);
        RawCentered(27, TRaw.Dif0 + res.Difficulty);
    }

    static readonly int[] defSpr = { Spr.Cretan, Spr.Yiayia, Spr.Bride, Spr.Psssst, Spr.Cauldron },
                          defSpr2 = { Spr.Baker, Spr.Lyra, Spr.Shepherd, Spr.Priest },
                          eneSpr = { Spr.DroneA, Spr.GuardA, Spr.TankVa };

    void Page()                                     // title_page
    {
        Fill(0, 40, 80, 128, 0);
        switch (page)
        {
            case 0:
                Art();
                res.SetInk(5, 0);
                res.WriteBytes(12, 108, strData, TText(TStr.Ctrl));
                res.WriteBytes(30, 108, strData, TText(TStr.Ctrl2));
                break;
            case 1:
                res.SetInk(5, 0);
                res.WriteBytes(0, 46, strData, TText(TStr.Story));
                break;
            case 2:
                Cast(8, TStr.Defhdr, defSpr, TStr.Cast1, 54, 19);
                break;
            case 3:
                Cast(8, TStr.Defhdr, defSpr2, TStr.Cast6, 54, 19);
                break;
            case 4:
                Cast(9, TStr.Enehdr, eneSpr, TStr.Ene1, 58, 22);
                break;
            default:
                Scores();
                break;
        }
    }

    void Cast(int ink, int hdr, int[] sprites, int text, int y, int step)
    {
        res.SetInk(ink, 0);
        TCentered(43, hdr);
        for (int k = 0; k < sprites.Length; k++, y += step)
        {
            Fill(3, y - 1, 6, 14, 1);               // a patch of grass behind it
            Sprite(4, y, sprites[k]);
            res.SetInk(5, 0);
            res.WriteBytes(5, y, strData, TText(text + k));
        }
    }

    void Sprite(int x, int y, int n)
    {
        byte[] im = res.Images;
        int at = im[n * 4] | (im[n * 4 + 1] << 8);
        Screen.BlitMasked(Screen.At(x, y), im, at, im[n * 4 + 2], im[n * 4 + 3]);
    }

    void Art()                                      // title_art_draw: run-length coded lines
    {
        using var d = new Dat(res.Path("title.dat"));
        d.Seek(TitleSection.Art);
        byte[] t = res.Tiles;
        int p = ArtAt, end = ArtAt;                 // what was read and not used yet: t[p .. end)
        for (int y = 40; ; y++)
        {
            int x = 0;
            while (true)
            {
                if (end - p < 130)                  // a whole token at hand: its byte and up to 127 more
                {
                    Array.Copy(t, p, t, ArtAt, end - p);
                    end -= p - ArtAt;
                    p = ArtAt;
                    int n = d.Read(t, end, ArtPiece - (end - ArtAt));
                    if (n > 0)
                        end += n;
                    if (end == p)
                        return;
                }
                int c = t[p++];
                if (c == 0)
                    return;
                if (c == 128)
                    break;
                if (c < 128)
                {
                    Array.Copy(t, p, line, x, c);
                    p += c;
                }
                else
                {
                    c -= 128;
                    byte v = t[p++];
                    for (int k = x; k < x + c; k++)
                        line[k] = v;
                }
                x += c;
            }
            Screen.Blit(Screen.At(0, y), line, 0, 80, 1);
        }
    }

    int HsScore(int k) => hs[4 + k * 5 + 3] | (hs[4 + k * 5 + 4] << 8);

    void Scores()                                   // hs_show
    {
        res.SetInk(8, 0);
        RawCentered(43, TRaw.Hshdr);
        for (int k = 0; k < HsN; k++)
        {
            int y = 58 + 13 * k;
            res.SetInk(k == hsNew ? 8 : 5, 0);
            res.Number(11, y, k + 1, 1, true);
            Array.Copy(hs, 4 + k * 5, line, 0, 3);
            line[3] = 0xFF;
            res.WriteBytes(15, y, line, 0);
            res.Number(22, y, HsScore(k), 5, true);
        }
    }

    // ---- after a game: a place in the table? (hs_check, hs_name, hs_insert, hs_write) ----
    public void Scored(int score)
    {
        hsNew = -1;
        if (score <= HsScore(HsN - 1))
            return;
        Load();
        res.SetPens();
        Static();
        int[] idx = new int[3];
        Name(score, idx);
        int place = 0;
        while (place < HsN && score <= HsScore(place))
            place++;
        for (int k = HsN - 1; k > place; k--)
            Array.Copy(hs, 4 + (k - 1) * 5, hs, 4 + k * 5, 5);
        for (int k = 0; k < 3; k++)
            hs[4 + place * 5 + k] = nameChars[idx[k]];
        hs[4 + place * 5 + 3] = (byte)score;
        hs[4 + place * 5 + 4] = (byte)(score >> 8);
        hsNew = place;
        Drop();
        HsWrite();
        page = HsPage;
    }

    void Name(int score, int[] idx)
    {
        Fill(0, 40, 80, 128, 0);
        res.SetInk(8, 0);
        RawCentered(52, TRaw.Newhs);
        for (int k = 4; k >= 0; k--, score /= 10)
            line[k] = (byte)(Glyph.Zero + score % 10);
        Big(30, 66, 8, line, 0, 5);
        res.SetInk(5, 0);
        RawCentered(96, TRaw.Name);
        res.SetInk(7, 0);
        RawCentered(150, TRaw.Keys);
        int pos = 0;
        while (pos < 3)
        {
            for (int k = 0; k < 3; k++)
            {
                line[0] = nameChars[idx[k]];
                Big((17 + 2 * k) * 2, 114, k == pos ? 8 : 5, line, 0, 1);
            }
            while (true)
            {
                if (Screen.Wait())
                {
                    Static();
                    Fill(0, 40, 80, 128, 0);
                }
                res.Music();
                res.Poll();
                bool hit = res.FireHit();
                if (res.Hit(Key.Up) | res.Hit(Key.JoyUp))
                {
                    idx[pos] = (idx[pos] + nameChars.Length - 1) % nameChars.Length;
                    res.Sfx(Sfx.Move);
                    break;
                }
                if (res.Hit(Key.Down) | res.Hit(Key.JoyDown))
                {
                    idx[pos] = (idx[pos] + 1) % nameChars.Length;
                    res.Sfx(Sfx.Move);
                    break;
                }
                if ((res.Hit(Key.Left) | res.Hit(Key.JoyLeft)) && pos > 0)
                {
                    pos--;
                    break;
                }
                if (res.Hit(Key.Right) | res.Hit(Key.JoyRight) | hit)
                {
                    res.Sfx(Sfx.Build);
                    pos++;
                    break;
                }
            }
        }
    }

    // ---- all twenty stages won: the wedding feast (ENDING.DAT), until SPACE / fire. Read a line at
    // a time: the whole picture would be most of the heap ----
    public void Ending()
    {
        while (true)
        {
            try
            {
                using (var f = File.OpenRead(res.Path("ending.dat")))
                {
                    if (f.Read(line, 0, 29) != 29 || line[4] != 2)
                        return;
                    for (int i = 0; i < 16; i++)
                        Screen.SetInk(i, (Colour)line[13 + i]);
                    for (int y = 0; y < 200; y++)
                    {
                        if (f.Read(line, 0, 80) != 80)
                            break;
                        Screen.Blit(Screen.At(0, y), line, 0, 80, 1);
                    }
                }
            }
            catch (IOException)
            {
                return;
            }
            while (true)
            {
                if (Screen.Wait())
                    break;                          // the screen was away: drawn again
                res.Music();
                res.Poll();
                if (res.FireHit())
                    return;
            }
        }
    }
}
