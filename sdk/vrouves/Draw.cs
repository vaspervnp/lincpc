// Draw.cs - a stage on the screen, and its keys: the village as a LinCPC.Graphics.Scene (the tiles
// of the stage, the defenders, invaders, shots, effects, the flag and the cursor as its sprites),
// the bars above and below it, the banner over rows 6 and 7 (game.asm: render, hud_*, banner_*).
using System;
using LinCPC.Graphics;

partial class Game
{
    const int PfY = 16, HudY1 = 184, HudY2 = 192, BannerY = PfY + 6 * 12;
    const int SlTower = 0, SlEnemy = 32, SlProj = 48, SlFx = 68, SlFlag = 76, SlCursor = 77, Slots = 78;
    public const int HudWave = 1, HudInfo = 2, HudStatus = 4, HudFunds = 8, HudHp = 16, HudTop = 32;
    public const int HudScore = 64;                 // only the score's digits (a kill: not the whole top bar)

    Scene scene;
    readonly byte[] tiles;                          // (res.Tiles: the stage's tiles)
    byte hud;                                       // what of the bars is to be drawn again
    bool banOn, msgOn;
    int ban1, ban2, msg1, msg2;
    short frames;                                   // 50ths of a second, for the blinking

    // The scene, its tiles and map: made once, at the start, for every stage (in one piece, the 5.6K of
    // the tiles would not always be found in the heap later)
    public static Scene MakeScene(Res res, byte[] tiles, byte[] map)
    {
        return new Scene(0, PfY, Cols, Rows, 4, 12, tiles, map, res.Images, Slots);
    }

    public const int TileBytes = Stage.MaxTiles * 48;

    void SceneOpen()
    {
        scene = res.Scene;
        for (int j = 0; j < Slots; j++)
            scene.Hide(j);
        scene.TouchAll();
    }

    // ---- the stage, from start to end (game_run, end_game): false: ESC, back to the title ----
#if RICH
    int nTicks, nLoops, tStart;                     // (measuring, plan item 85: game turns and loops)
#endif

    public bool Run()
    {
#if RICH
        {                                           // (24 defenders on the first free cells; the same wave each time)
            int n = 0;
            byte oc = curC, orr = curR, os = selType;
            Funds = 30000;
            res.Seed = 0xA5F3;
            for (byte r = 0; r < Rows && n < 24; r++)
                for (byte c = 0; c < Cols && n < 24; c++)
                {
                    curR = r;
                    curC = c;
                    selType = (byte)(1 + n % 3);
                    if (CanBuild())
                    {
                        TryBuild();
                        n++;
                    }
                }
            curC = oc;
            curR = orr;
            selType = os;
        }
#endif
        DrawAll();
        res.Sfx(Sfx.Wave);
        MsgShow(res.StageId, Str.BCall);
        if (ann1 != 255)                            // a new defender, for five seconds
        {
            BannerShow(ann1, ann2);
            banTimer = 125;
        }
        // Ticks owed: one every 40 ms, three at most for a drawing. In milliseconds of an int: the
        // Stopwatch's long would be worked out in 64 bits, slowly. Screen.Check, not Wait: a turn of
        // the loop takes longer than a frame anyway, and waiting for the next one would only lose time.
        int then = Environment.TickCount, msTick = 0, msFrame = 0, due = 0;
        while (GameOver == 0)
        {
            if (Screen.Check())
                DrawAll();
            res.Music();
            Poll();
            Input();
            if (Quit)
            {
#if RICH
                System.IO.File.WriteAllText("/tmp/rich.txt", nTicks + " " + nLoops + " "
                                            + (Environment.TickCount - tStart) / 20 + "\n");
#endif
                return false;
            }
#if RICH
            if (waveState != 0 && nLoops == 0)
            {
                tStart = Environment.TickCount;
                nTicks = 0;
            }
            if (waveState != 0)
                nLoops++;
#endif
            int now = Environment.TickCount, d = now - then;
            then = now;
            if (d < 0 || d > 400)                   // (the user was on another console)
                d = 40;
            for (msFrame += d; msFrame >= 20; msFrame -= 20)
                frames++;
            for (msTick += d; msTick >= 40; msTick -= 40)
                due++;
            if (paused)
                due = 0;
            else
            {
                if (due > 3)                        // (three at most: when drawing is slow, the game
                    due = 3;                        // still keeps time, if more coarsely)
                for (; due > 0 && GameOver == 0; due--)
                    Tick();
            }
            Hud();
            Render();
        }
        for (int i = 0; i < MaxEn; i++)             // the end: nothing on top of the banner
            eType[i] = 0;
        for (int p = 0; p < MaxPr; p++)
            pType[p] = 0;
        for (int f = 0; f < MaxFx; f++)
            fType[f] = 0;
        BannerShow(GameOver == 1 ? res.WinId : res.LoseId, Str.BSpace);
        res.Sfx(Sfx.Wave);
        for (int wait = 12; ; wait = Math.Max(0, wait - 1))     // about a second before fire counts
        {
            if (Screen.Wait())
                DrawAll();
            res.Music();
            Poll();
            Hud();
            Render();
            if (FireHit() && wait == 0)
                return true;
        }
    }

    // ---- keys (handle_input): read once a frame, into an array of the game's own (a call into the
    // library for each key would cost a millisecond each) ----
    byte rep;                                       // the cursor's repeat
    readonly byte[] keys = new byte[20];            // what is down, then what was pressed since the last look

    bool anyKey, anyLast;                           // a key down or pressed now or at the last look

    void Poll()
    {
        bool now = Keyboard.Read(keys);             // (it says whether any is: no loop over the bytes here)
        anyKey = now || anyLast;
        anyLast = now;
    }

    bool Down(Key k)
    {
        int i = (int)k;
        return (keys[i >> 3] & (1 << (i & 7))) != 0;
    }

    bool Hit(Key k)                                 // pressed since the last look
    {
        int i = (int)k;
        return (keys[10 + (i >> 3)] & (1 << (i & 7))) != 0;
    }

    bool On(Key k) => Down(k) || Hit(k);           // down, or a press too short to be seen down

    bool FireHit() => Hit(Key.Space) || Hit(Key.Return) || Hit(Key.Enter) || Hit(Key.Copy) || Hit(Key.Fire1)
                      || Hit(Key.Fire2);

    static readonly Key[] sel = { Key.D1, Key.D2, Key.D3, Key.D4, Key.D5, Key.D6, Key.D7, Key.D8, Key.D9 };

    void Input()
    {
        if (!anyKey)                                // most of the time: nothing to look at
        {
            rep = 0;
            return;
        }
        if (Hit(Key.L))
        {
            res.Lang ^= 1;
            DrawAll();
        }
        if (Hit(Key.M))
            res.MusicOn = !res.MusicOn;
        if (Hit(Key.H))
            TogglePause();
        if (Hit(Key.Esc))
        {
            if (quitAsk)
            {
                Quit = true;
                return;
            }
            if (!paused)
                TogglePause();
            quitAsk = true;
            BannerShow(Str.BQuit, Str.BPause2);
        }
        if (paused)
            return;
        Cursor();
        for (byte t = 1; t <= 9; t++)
            if (Hit(sel[t - 1]) && Has(t))
            {
                selType = t;
                HudSet(HudInfo);
            }
        if (FireHit())
            TryBuild();
        if (Hit(Key.S) | Hit(Key.Del))
            TrySell();
        if (Hit(Key.N))
            CallWaveNow();
    }

    void TogglePause()
    {
        paused = !paused;
        if (paused)
            BannerShow(Str.BPause, Str.BPause2);
        else
        {
            quitAsk = false;
            BannerClear();
        }
        HudSet(HudStatus);
    }

    void Cursor()
    {
        byte dir = 0;
        if (On(Key.Up) || On(Key.JoyUp) || On(Key.Q)) dir |= 1;
        if (On(Key.Down) || On(Key.JoyDown) || On(Key.A)) dir |= 2;
        if (On(Key.Left) || On(Key.JoyLeft) || On(Key.O)) dir |= 4;
        if (On(Key.Right) || On(Key.JoyRight) || On(Key.P)) dir |= 8;
        if (dir == 0)
        {
            rep = 0;
            return;
        }
        if (rep == 0)
            rep = 4;                                // the first move at once, the next after four drawings,
        else if (--rep != 0)                        // then one at every drawing
            return;
        else
            rep = 1;
        if ((dir & 1) != 0 && curR > 0) curR--;
        if ((dir & 2) != 0 && curR < Rows - 1) curR++;
        if ((dir & 4) != 0 && curC > 0) curC--;
        if ((dir & 8) != 0 && curC < Cols - 1) curC++;
        HudSet(HudInfo);
        res.Sfx(Sfx.Move);
    }

    // ---- the scene ----
    void RedrawCell(byte c, byte r)                 // a tile or a defender changed there
    {
        scene.Touch(c, r);
        for (byte j = 0; j < MaxTw; j++)
        {
            if (tType[j] == 0)
            {
                scene.Hide(SlTower + j);
                continue;
            }
            int img = tType[j] == Cauldron && tDis[j] != 0 ? Spr.CauldronX : TowerImage[tType[j] - 1];
            scene.Put(SlTower + j, tCol[j] * 4, tRow[j] * 12, img);
        }
    }

    short rEn = MaxEn, rPr = MaxPr, rFx = MaxFx;    // the marks Render went up to the last time

    void Render()                                   // the sprites straight into the scene's table
    {
        byte[] sp = scene.Sprites;
        int ne = (byte)(enTop > rEn ? enTop : rEn), np = (byte)(prTop > rPr ? prTop : rPr),
            nf = (byte)(fxTop > rFx ? fxTop : rFx);    // (bytes: the places below are worked out in 16 bits)
        rEn = enTop;                                // (up to the marks as they were too: what emptied there is
        rPr = prTop;                                // hidden once)
        rFx = fxTop;
        for (byte i = 0; i < ne; i++)
        {
            int at = (SlEnemy + i) * 8;
            if (eType[i] == 0)
            {
                sp[at + 2] = 255;
                continue;
            }
            int dx = (sbyte)RoadOf(i)[4 + eSeg[i] * 3];
            int dir = dx == 0 ? 0 : dx < 0 ? 1 : 2;
            sp[at] = eX[i];
            sp[at + 1] = eY[i];
            sp[at + 2] = res.EnemyFrames[((eType[i] - 1) * 3 + dir) * 2 + ((eAnim[i] >> 2) & 1)];
        }
        for (byte p = 0; p < np; p++)
        {
            int at = (SlProj + p) * 8;
            if (pType[p] == 0)
                sp[at + 2] = 255;
            else
            {
                sp[at] = (byte)(pX[p] >> 1);
                sp[at + 1] = pY[p];
                sp[at + 2] = (byte)((pFlag[p] & 1) != 0 ? Spr.PistolCrit : ProjImage[pType[p] - 1]);
            }
        }
        for (byte f = 0; f < nf; f++)
        {
            int at = (SlFx + f) * 8;
            if (fType[f] == 0)
                sp[at + 2] = 255;
            else
            {
                sp[at] = fX[f];
                sp[at + 1] = fY[f];
                sp[at + 2] = (byte)FxTab[(fType[f] - 1) * 3 + ((fT[f] & 4) != 0 ? 1 : 0)];
            }
        }
        sp[SlFlag * 8] = flagX;
        sp[SlFlag * 8 + 1] = flagY;
        sp[SlFlag * 8 + 2] = (byte)((frames & 16) != 0 ? Spr.FlagB : Spr.FlagA);
        if (GameOver != 0)
            sp[SlCursor * 8 + 2] = 255;
        else
        {
            int v = cellmap[curR * Cols + curC];
            bool ok = (v & 0x80) != 0 || CanBuild() && Funds >= TT(selType, 0);
            sp[SlCursor * 8] = (byte)(curC * 4);
            sp[SlCursor * 8 + 1] = (byte)(curR * 12);
            sp[SlCursor * 8 + 2] = (byte)(!ok ? Spr.CursorBad : (frames & 8) != 0 ? Spr.CursorOkB : Spr.CursorOk);
        }
        scene.Flush();
    }

    void DrawAll()                                  // at the start, and when the screen was lost
    {
        res.SetPens();
        scene.TouchAll();
        if (banOn)
            BannerDraw();
        hud = HudTop | HudWave | HudFunds | HudHp | HudInfo | HudStatus;
        Screen.Fill(Screen.At(0, HudY1), 0, 80, 16);
        res.SetInk(5, 0);
        res.Write(12, HudY1, Str.SFunds);
        res.Write(24, HudY1, Str.SHp);
    }

    // ---- the banner over rows 6 and 7: drawn on the screen itself, the scene kept off those rows
    // (Scene.Cover). The CPC game made it tiles of the background, so that invaders could pass over
    // it; it shows only while none move (a pause, the question to quit, the start and end of a
    // stage), and tiles made a byte at a time took seconds in C# here ----
    void BannerShow(int id1, int id2)
    {
        ban1 = id1;
        ban2 = id2;
        banOn = true;
        banTimer = 0;
        scene.Cover(6, 2);
        BannerDraw();
    }

    void BannerDraw()
    {
        Screen.Fill(Screen.At(0, BannerY), Screen.Pen(6), 80, 24);     // pen 6, a frame of pen 8
        byte edge = Screen.Pen(8);
        Screen.Fill(Screen.At(0, BannerY), edge, 80, 1);
        Screen.Fill(Screen.At(0, BannerY + 23), edge, 80, 1);
        Screen.Fill(Screen.At(0, BannerY), edge, 1, 24);
        Screen.Fill(Screen.At(79, BannerY), edge, 1, 24);
        res.SetInk(8, 6);
        res.Centered(BannerY + 3, ban1);
        if (ban2 != 255)
        {
            res.SetInk(5, 6);
            res.Centered(BannerY + 13, ban2);
        }
    }

    void BannerClear()
    {
        if (!banOn)
            return;
        banOn = false;
        banTimer = 0;
        scene.Cover(0, 0);
        for (int k = 0; k < 2 * Cols; k++)          // the scene there again
            scene.Touch(k % Cols, 6 + k / Cols);
    }

    void BannerTick()                               // the announcement goes after a while
    {
        if (banTimer != 0 && --banTimer == 0)
            BannerClear();
        if (msgTimer != 0 && --msgTimer == 0)
            MsgClear();
    }

    // ---- the top bar's messages ----
    void MsgShow(int id1, int id2)
    {
        msg1 = id1;
        msg2 = id2;
        msgOn = true;
        msgTimer = 0;
        HudSet(HudTop);
    }

    void MsgClear()
    {
        if (!msgOn)
            return;
        msgOn = false;
        HudSet(HudTop);
    }

    // ---- the bars ----
    void HudSet(byte what) { hud |= what; }

    bool aff;                                       // could the selected defender be paid for, as shown

    short hudAt;                                    // when the numbers were drawn last

    void Hud()
    {
        if (hud == 0)
            return;
        if ((hud & ~(HudFunds | HudScore)) == 0 && (short)(frames - hudAt) < 10)
            return;                                 // (the score and the funds: five times a second at most)
        if ((hud & HudFunds) != 0 && (Funds >= TT(selType, 0)) != aff)
            hud |= HudInfo;
        hudAt = frames;
        byte h = hud;
        hud = 0;
        if ((h & (HudScore | HudTop)) == HudScore && !msgOn)
        {
            res.SetInk(5, 0);
            res.ScoreDigits(0, 8, Score);
        }
        if ((h & HudTop) != 0)
        {
            if (msgOn)
            {
                Screen.Fill(Screen.At(0, 0), Screen.Pen(6), 80, 16);
                res.SetInk(8, 6);
                res.Centered(0, msg1);
                if (msg2 != 255)
                {
                    res.SetInk(5, 6);
                    res.Centered(8, msg2);
                }
            }
            else
            {
                Screen.Fill(Screen.At(0, 0), 0, 80, 16);
                res.SetInk(8, 0);
                res.Write(0, 0, Str.STitle);
                res.SetInk(5, 0);
                res.ScoreLine(0, 8, Score);
            }
        }
        if ((h & HudWave) != 0)
        {
            Screen.Fill(Screen.At(0, HudY1), 0, 22, 8);
            res.SetInk(5, 0);
            res.Write(0, HudY1, Str.SWave);
            res.SetInk(8, 0);
            res.Number(5, HudY1, WaveNum, 2, true);
            res.Char(7, HudY1, Glyph.Slash);
            res.Number(8, HudY1, Waves, 2, true);
        }
        if ((h & HudFunds) != 0)
        {
            res.SetInk(8, 0);
            res.Number(19, HudY1, Funds, 4, false);
        }
        if ((h & HudHp) != 0)
        {
            res.SetInk(Hp < 30 ? 9 : 8, 0);
            res.Number(28, HudY1, Hp, 3, false);
        }
        if ((h & HudStatus) != 0)
        {
            Screen.Fill(Screen.At(66, HudY1), 0, 14, 8);
            if (paused)
            {
                res.SetInk(9, 0);
                res.Write(33, HudY1, Str.SPause);
            }
            else if (waveState != 0)
            {
                res.SetInk(10, 0);
                res.Write(33, HudY1, Str.SGo);
            }
            else
            {
                res.SetInk(7, 0);
                res.Write(33, HudY1, Str.SNext);
                res.Number(33 + res.Length(Str.SNext), HudY1, cdSec, 2, true);
            }
        }
        if ((h & HudInfo) != 0)
        {
            Screen.Fill(Screen.At(0, HudY2), 0, 80, 8);
            int v = cellmap[curR * Cols + curC];
            if ((v & 0x80) != 0)                    // a defender: its name, and what selling it gives back
            {
                byte t = tType[v & 0x1F];
                res.SetInk(5, 0);
                res.Write(0, HudY2, Str.SName1 + t - 1);
                res.SetInk(8, 0);
                res.Write(20, HudY2, Str.SSell);
                res.Number(20 + res.Length(Str.SSell), HudY2, TT(t, 7), 3, false);
            }
            else
            {
                aff = Funds >= TT(selType, 0);
                res.SetInk(aff ? 8 : 4, 0);
                res.Write(0, HudY2, Str.SInfo1 + selType - 1);
                byte f = SynFind(selType, curC, curR);  // the neighbour bonus it would get here
                if (f != 0 && (f < 17 || synCnt < SynMax))
                {
                    res.SetInk(f >= 17 ? 10 : 9, 0);
                    res.Percent(36, HudY2, f);
                }
            }
        }
    }
}
