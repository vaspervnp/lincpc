// Game.cs - a stage of Let's Go for Vrouves: the rules, as the CPC game has them (VrouvesCPC:
// src/game.asm, synergy.asm, lyra.asm, shepherd.asm, priest.asm; the numbers are those of
// VrouvesPC's docs/cpc_mechanics.md). A tick is a 25th of a second; the screen is drawn every
// other tick (12.5 times a second) by Draw.cs.
//
// The numbers are bytes and shorts, as the CPC game's are (plan item 69): lcs works out an int in
// 32 bits unless it can prove that it stays within 16, and it cannot for a field or a parameter
// that is an int. An index, a type or a cell is a byte (so what is worked out of it is known to fit
// in 16 bits), money, hit points and timers are shorts, and a cast back to one of them, (short)(a + b),
// is worked out in 16 bits too.
using System;
using LinCPC.Graphics;

partial class Game
{
    // ---- the tables (game.asm: etype_tab, ttype_tab) ----
    public const byte Drone = 1, Guard = 2, Tank = 3;
    public const byte Cretan = 1, Yiayia = 2, Bride = 3, Psssst = 4, Cauldron = 5, Baker = 6, Lyra = 7, Shepherd = 8,
                     Priest = 9;
    // enemies: base hp, hp per wave, speed (16ths of a step a tick), armour, reward, damage to the base
    static readonly byte[] ETab = { 6, 3, 20, 0, 3, 4,  16, 8, 9, 2, 4, 8,  50, 19, 7, 4, 10, 20 };
    // defenders: cost, range, cooldown, damage, hits drones, projectile, sound, sell
    static readonly byte[] TTab = {
        35, 30, 18, 6, 1, PBullet, Sfx.Rifle, 17,
        50, 18, 22, 14, 0, 0, Sfx.Bash, 25,
        70, 28, 6, 4, 1, PPistol, Sfx.Pistol, 35,
        80, 36, 10, 5, 1, PLaser, Sfx.Laser, 40,
        110, 22, 32, 8, 0, 0, Sfx.Puff, 55,
        60, 34, 36, 16, 1, PDakos, Sfx.Throw, 30,
        90, 26, 26, 4, 1, 0, Sfx.Lyra, 45,
        70, 44, 26, 14, 1, PStone, Sfx.Sling, 35,
        60, 30, 75, 0, 1, 0, Sfx.Bell, 30 };
    public const byte PBullet = 1, PPistol = 2, PLaser = 3, PDakos = 4, PStone = 5;
    static readonly byte[] PSpeed = { 6, 9, 7, 10, 10, 15, 3, 5, 4, 6 };
    static readonly byte[] TowerImage = { Spr.Cretan, Spr.Yiayia, Spr.Bride, Spr.Psssst, Spr.Cauldron, Spr.Baker, Spr.Lyra,
                                          Spr.Shepherd, Spr.Priest };
    static readonly byte[] ProjImage = { Spr.Bullet, Spr.Pistol, Spr.Laser, Spr.Dakos, Spr.Stone };
    public const byte FxSpark = 1, FxPuff = 2, FxBash = 3, FxPoof = 4, FxBoom = 5, FxZap = 6, FxNote = 7;
    // effects: frame a, frame b, how long
    static readonly byte[] FxTab = { Spr.SparkA, Spr.SparkB, 6,  Spr.PuffA, Spr.PuffB, 12,  Spr.BashA, Spr.BashB, 8,
                                     Spr.PoofA, Spr.PoofB, 10,  Spr.BoomA, Spr.BoomB, 12,  Spr.ZapA, Spr.SparkB, 6,
                                     Spr.NoteA, Spr.NoteB, 10 };
    // neighbours (synergy.asm): defender, partner, damage in 16ths; the first that applies counts
    static readonly byte[] SynTab = { Yiayia, Baker, 19,  Bride, Cretan, 24,  Psssst, Cretan, 13,  Baker, Cretan, 8,
                                      Lyra, Lyra, 8,  Lyra, Yiayia, 24,  Shepherd, Lyra, 24 };
    const int MaxEn = 16, MaxTw = 32, MaxPr = 20, MaxFx = 8, Cols = 20, Rows = 14, Waves = 10, SynMax = 3;
    const int StartFunds = 120, FirstCountdown = 45, NextCountdown = 15, BellStill = 40, BellStun = 60;

    // ---- the stage ----
    readonly Res res;
    public readonly byte StageNo;           // 0 .. 19
    readonly byte[] tilemap, cellmap, sacks, ground, air, ground2, waves;
    readonly short unlock;
    readonly byte toughness;
    readonly byte ann1, ann2;               // the strings announcing a new defender (255: none)
    readonly byte flagX, flagY;
    readonly bool priestStage;

    // ---- enemies ----
    readonly byte[] eType = new byte[MaxEn], eHp = new byte[MaxEn], eArm = new byte[MaxEn], eSpd = new byte[MaxEn],
        eAcc = new byte[MaxEn], eX = new byte[MaxEn], eY = new byte[MaxEn], eSlow = new byte[MaxEn],
        eAnim = new byte[MaxEn], eGen = new byte[MaxEn], eSeg = new byte[MaxEn], eRem = new byte[MaxEn],
        eSub = new byte[MaxEn], eRoad = new byte[MaxEn];
    readonly short[] eProg = new short[MaxEn];
    short enCount, genCtr;
    // ---- defenders ----
    readonly byte[] tType = new byte[MaxTw], tCol = new byte[MaxTw], tRow = new byte[MaxTw], tCd = new byte[MaxTw],
        tCx = new byte[MaxTw], tCy = new byte[MaxTw], tDis = new byte[MaxTw], tSyn = new byte[MaxTw];
    short synCnt;
    // ---- shots and effects ----
    readonly byte[] pType = new byte[MaxPr], pX = new byte[MaxPr], pY = new byte[MaxPr], pTgt = new byte[MaxPr],
        pDmg = new byte[MaxPr], pFlag = new byte[MaxPr], pTx = new byte[MaxPr], pTy = new byte[MaxPr], pGen = new byte[MaxPr];
    readonly byte[] fType = new byte[MaxFx], fX = new byte[MaxFx], fY = new byte[MaxFx], fT = new byte[MaxFx];

    // ---- the state of play ----
    public short Funds, Hp, WaveNum, GameOver;          // GameOver: 1 won, 2 lost
    public int Score;                                   // (0 .. 65535)
    public bool Quit;
    short waveState, cdSec, cdSub, sacksGone;
    short spType, spLeft, spIv, spTimer, spAt;          // the wave being sent: its group, and where the next group is
    byte curC = 7, curR = 3, selType = Cretan;
    bool paused, quitAsk;
    short banTimer, msgTimer;
    short budget;                                     // target searches left this tick
    short trRange, trRange2, trCd, trDmg, trFlags, trProj; // the defender thinking (16 bits: they fit)
    short best;                                       // find_target's answer
    // Slots are taken from the lowest free one: the loops over them stop at the last one in use. The
    // marks go up when a slot is taken and down at the end of a tick (a step of a loop over an empty
    // slot costs about a quarter of a millisecond: all 76 of them, half of a tick's 40 ms).
    short enTop, twTop, prTop, fxTop;

    public Game(Res res, int stage, int score)
    {
        this.res = res;
        StageNo = (byte)stage;
        Score = score;
        using var d = new Dat(res.Path(string.Format("stage{0:D2}.dat", stage + 1)));
        byte[] info = d.Take(StageSection.Info);
        unlock = (short)(info[0] | (info[1] << 8));
        ann1 = info[2];
        ann2 = info[3];
        toughness = info[4];
        flagX = info[6];
        flagY = info[7];
        priestStage = (unlock & (1 << (Priest - 1))) != 0;
        tilemap = res.TileMap;
        d.Take(StageSection.TileMap, tilemap, 0);
        cellmap = d.Take(StageSection.CellMap);
        sacks = d.Take(StageSection.Sacks);
        ground = d.Take(StageSection.Ground);
        air = d.Take(StageSection.Air);
        ground2 = d.Take(StageSection.Ground2);
        waves = d.Take(StageSection.Waves);
        res.StageTexts(d);
        tiles = res.Tiles;                  // its tiles, from the bank of all of them
        byte[] ti = d.Take(StageSection.Tiles);
        using (var bank = new Dat(res.Path("tiles.dat")))
            for (int k = 0, n = ti.Length / 2; k < n;)     // tiles that follow each other there: one read
            {
                int first = ti[2 * k] | (ti[2 * k + 1] << 8), run = 1;
                while (k + run < n && (ti[2 * (k + run)] | (ti[2 * (k + run) + 1] << 8)) == first + run)
                    run++;
                bank.ReadAt(0, first * 48, tiles, k * 48, run * 48);
                k += run;
            }
        Funds = StartFunds;
        Hp = 100;
        cdSec = FirstCountdown;
        cdSub = 25;
        SceneOpen();
    }

    // ---- the defenders this stage has: bit t-1 ----
    bool Has(byte t) => (unlock & (1 << (t - 1))) != 0;
    byte TT(byte t, byte k) => TTab[(t - 1) * 8 + k];

    // ---- one tick (game_tick) ----
    void Tick()
    {
#if RICH
        nTicks++;
#endif
        budget = 4;
        WaveUpdate();
        for (byte i = 0; i < enTop; i++)
            if (eType[i] != 0)
                EnemyMove(i);
        for (byte j = 0; j < twTop; j++)    // (one that only waits, or whose turn to look has not
            if (tType[j] != 0)              // come, is passed here: no call; plan item 85)
            {
                if (tDis[j] == 0)
                {
                    if (tCd[j] != 0)
                    {
                        tCd[j]--;
                        continue;
                    }
                    if (budget == 0)
                        continue;
                }
                TowerThink(j);
            }
        for (byte p = 0; p < prTop; p++)
            if (pType[p] != 0)
                ProjStep(p);
        for (byte f = 0; f < fxTop; f++)
            if (fType[f] != 0 && --fT[f] == 0)
                fType[f] = 0;
        while (enTop > 0 && eType[enTop - 1] == 0)
            enTop--;
        while (twTop > 0 && tType[twTop - 1] == 0)
            twTop--;
        while (prTop > 0 && pType[prTop - 1] == 0)
            prTop--;
        while (fxTop > 0 && fType[fxTop - 1] == 0)
            fxTop--;
        BannerTick();
    }

    // ---- waves ----
    void WaveUpdate()
    {
        if (Hp == 0)
        {
            GameOver = 2;
            return;
        }
        if (waveState == 0)
        {
            if (cdSub == 0)
            {
                if (cdSec == 0)
                {
                    StartWave();
                    return;
                }
                cdSec--;
                cdSub = 25;
                HudSet(HudStatus);
            }
            cdSub--;
            return;
        }
        SpawnTick();
        if (spLeft != 0 || enCount != 0)
            return;
        Funds += (short)(15 + 3 * WaveNum); // wave cleared
        HudSet(HudFunds | HudStatus);
        if (WaveNum == Waves)
        {
            AddScore(Funds);                // stage won: the vrouves left are points
            GameOver = 1;
            return;
        }
        waveState = 0;
        cdSec = NextCountdown;
        cdSub = 25;
        MsgShow(Str.BClear, Str.BNext);
        res.Sfx(Sfx.Sell);
    }

    void StartWave()
    {
        if (banTimer != 0)
            BannerClear();
        if (WaveNum >= Waves)
            return;
        spAt = 0;                           // the wave's groups: (type, count, interval) ..., 0
        for (short w = 0; w < WaveNum; w++)
        {
            while (waves[spAt] != 0)
                spAt += 3;
            spAt++;
        }
        WaveNum++;
        waveState = 1;
        LoadGroup();
        spTimer = 10;
        if (WaveNum == Waves)
        {
            MsgShow(Str.BFinal, 255);
            msgTimer = 100;
        }
        else
            MsgClear();
        res.Sfx(Sfx.Wave);
        HudSet(HudWave | HudStatus);
    }

    void LoadGroup()
    {
        if (waves[spAt] == 0)
        {
            spLeft = 0;
            return;
        }
        spType = waves[spAt];
        spLeft = waves[spAt + 1];
        spIv = spTimer = waves[spAt + 2];
        spAt += 3;
    }

    void SpawnTick()
    {
        if (spLeft == 0 || --spTimer != 0)
            return;
        if (!SpawnEnemy(spType))
        {
            spTimer = 1;                    // no room: the next tick
            return;
        }
        spTimer = spIv;
        if (--spLeft == 0)
            LoadGroup();
    }

    public void CallWaveNow()               // N: half the seconds left as vrouves, all of them as points
    {
        if (waveState != 0)
            return;
        Pay((short)(cdSec >> 1), cdSec);
        HudSet(HudFunds | HudTop);
        StartWave();
    }

    // ---- enemies ----
    byte[] RoadOf(byte i) => eRoad[i] == 1 ? air : eRoad[i] == 2 ? ground2 : ground;

    bool SpawnEnemy(short type)
    {
        byte t = (byte)type, i = 0;
        while (i < MaxEn && eType[i] != 0)
            i++;
        if (i == MaxEn)
            return false;
        eType[i] = t;
        if (i >= enTop)
            enTop = (short)(i + 1);
        int k = (t - 1) * 6;
        int hp = ETab[k];
        for (short n = (short)(WaveNum + toughness); n > 0; n--)    // (it stops at 255 on the way)
        {
            hp += ETab[k + 1];
            if (hp > 255)
                hp = 255;
        }
        eHp[i] = (byte)hp;
        eSpd[i] = ETab[k + 2];
        eArm[i] = ETab[k + 3];
        eAcc[i] = 0;
        eProg[i] = 0;
        eSlow[i] = 0;
        eSeg[i] = 0;
        eAnim[i] = (byte)res.Rand();
        genCtr = (short)((genCtr + 1) & 255);
        eGen[i] = (byte)genCtr;
        eRoad[i] = (byte)(t == Drone ? 1 : (genCtr & 1) != 0 && ground2.Length > 0 ? 2 : 0);
        byte[] road = RoadOf(i);
        eX[i] = road[0];
        eY[i] = road[1];
        eSub[i] = road[2];
        eRem[i] = road[3];
        enCount++;
        return true;
    }

    void EnemyMove(byte i)
    {
        int c = eSpd[i];
        int s = eSlow[i];
        if (s != 0)
        {
            eSlow[i] = (byte)(s - 1);
            c >>= 1;
            if (s > BellStill)              // the Priest's bell: standing still
                c = 0;
        }
        int t = eAcc[i] + c;
        eAcc[i] = (byte)(t & 15);
        for (int n = t >> 4; n > 0; n--)
            if (EnemyStep(i))
            {
                byte dmg = ETab[(eType[i] - 1) * 6 + 5];    // it reached the base
                eType[i] = 0;
                enCount--;
                BaseHit(dmg);
                return;
            }
        eAnim[i]++;
        if (eType[i] == Tank && (eAnim[i] & 7) == 0)
            TankCrush(i);
    }

    bool EnemyStep(byte i)                  // true: it has arrived
    {
        byte[] road = RoadOf(i);
        int at = 4 + eSeg[i] * 3;
        eY[i] = (byte)(eY[i] + (sbyte)road[at + 1]);
        int sub = eSub[i] + 1;
        if (sub >= 3)
        {
            eX[i] = (byte)(eX[i] + (sbyte)road[at]);
            sub = 0;
        }
        eSub[i] = (byte)sub;
        eProg[i]++;
        if (--eRem[i] != 0)
            return false;
        eSeg[i]++;
        int n = road[at + 5];
        if (n == 0)
            return true;
        eRem[i] = (byte)n;
        return false;
    }

    void BaseHit(byte dmg)
    {
        Hp -= dmg;
        if (Hp < 0)
            Hp = 0;
        HudSet(HudHp);
        res.Sfx(Sfx.Hurt);
        while (sacksGone < 5 && Hp <= 80 - 20 * sacksGone)      // the sacks go at 80, 60, 40, 20, 0
        {
            int k = sacksGone * 4;
            tilemap[sacks[k + 1] * Cols + sacks[k]] = sacks[k + 3];
            RedrawCell(sacks[k], sacks[k + 1]);
            sacksGone++;
        }
    }

    // A = damage; ignore: the armour does not count
    void DamageEnemy(byte i, short dmg, bool ignore)
    {
        if (!ignore)
        {
            dmg -= eArm[i];
            if (dmg <= 0)
                dmg = 1;
        }
        short hp = (short)(eHp[i] - dmg);
        if (hp > 0)
        {
            eHp[i] = (byte)hp;
            return;
        }
        byte t = eType[i];                  // killed
        Pay(ETab[(t - 1) * 6 + 4], ETab[(t - 1) * 6 + 5]);
        eType[i] = 0;
        enCount--;
        SpawnFx(t == Tank ? FxBoom : FxPoof, eX[i], eY[i]);
        res.Sfx(Sfx.Die);
        HudSet(HudFunds | HudScore);
    }

    void TankCrush(byte i)                  // tanks dent the cauldrons next to their cell
    {
        short c = (short)(((eX[i] + 2) >> 2) & 63), r = (short)((eY[i] + 6) / 12);
        CrushAt((short)(c - 1), r);
        CrushAt((short)(c + 1), r);
        CrushAt(c, (short)(r - 1));
        CrushAt(c, (short)(r + 1));
    }

    void CrushAt(short c, short r)
    {
        if (c < 0 || c >= Cols || r < 0 || r >= Rows)
            return;
        int v = cellmap[r * Cols + c];
        if ((v & 0x80) == 0)
            return;
        int j = v & 0x1F;
        if (tType[j] != Cauldron || tDis[j] != 0)
            return;
        tDis[j] = 125;
        RedrawCell((byte)c, (byte)r);
        res.Sfx(Sfx.Crush);
    }

    // ---- defenders ----
    void TowerThink(byte j)
    {
        if (tDis[j] != 0)
        {
            if (--tDis[j] == 0)
                RedrawCell(tCol[j], tRow[j]);
            return;
        }
        if (tCd[j] != 0)
        {
            tCd[j]--;
            return;
        }
        if (budget == 0)                    // only a few look for a target in a tick
            return;
        budget--;
        byte t = tType[j];
        int row = (t - 1) * 8;              // (its row of the table, read in line)
        trRange = TTab[row + 1];
        trRange2 = (short)(trRange * trRange);
        trCd = TTab[row + 2];
        trDmg = SynDmg(j, TTab[row + 3]);
        trFlags = TTab[row + 4];
        trProj = TTab[row + 5];
        if (!FindTarget(j))
        {
            tCd[j] = 4;                     // nobody in reach: look again later
            return;
        }
        if (priestStage)
            Bless(j);
        tCd[j] = (byte)trCd;
        res.Sfx(TTab[row + 6]);
        switch (t)
        {
            case Yiayia: FireYiayia(j); return;
            case Cauldron: FireCauldron(j); return;
            case Lyra: FireLyra(j); return;
            case Priest: FirePriest(j); return;
        }
        short dmg = trDmg;
        byte flag = 0;
        if (t == Bride && res.Rand() < 64)  // one in four: a critical
        {
            dmg *= 3;
            flag = 1;
        }
        SpawnProj((byte)trProj, dmg, flag, (byte)best, j);
    }

    bool FindTarget(byte j)                 // the one furthest along within reach -> best
    {
        short bp = 0;
        for (byte i = 0; i < enTop; i++)
        {
            if (eType[i] == 0 || eType[i] == Drone && trFlags == 0 || !InRange(i, j))
                continue;
            short p = (short)(eProg[i] + 1);
            if (p > bp)
            {
                bp = p;
                best = i;
            }
        }
        return bp != 0;
    }

    bool InRange(byte i, byte j)            // a circle in cells: a byte counts 3, a line 1
    {
        int dx = eX[i] + 2 - tCx[j];
        if (dx < 0)
            dx = -dx;
        dx *= 3;
        if (dx > trRange)
            return false;
        int dy = eY[i] + 6 - tCy[j];
        if (dy < 0)
            dy = -dy;
        return dy <= trRange && (short)(dx * dx + dy * dy) <= trRange2;     // (both under 7000: 16 bits)
    }

    void FireYiayia(byte j)                 // slows every walker in reach, whacks the target
    {
        for (byte i = 0; i < enTop; i++)
            if (eType[i] > Drone && InRange(i, j))
                eSlow[i] = 40;
        SpawnFx(FxBash, eX[best], eY[best]);
        DamageEnemy((byte)best, trDmg, false);
    }

    void FireCauldron(byte j)               // hurts every walker in reach, armour or not, and slows them
    {
        int clouds = 2;
        for (byte i = 0; i < enTop; i++)
        {
            if (eType[i] <= Drone || !InRange(i, j))
                continue;
            eSlow[i] = 30;
            if (clouds > 0)
            {
                clouds--;
                SpawnFx(FxPuff, eX[i], eY[i]);
            }
            DamageEnemy(i, trDmg, true);
        }
    }

    void FireLyra(byte j)                   // every invader in reach; the drones, charmed, slow down
    {
        int notes = 2;
        for (byte i = 0; i < enTop; i++)
        {
            if (eType[i] == 0 || !InRange(i, j))
                continue;
            if (eType[i] == Drone)
                eSlow[i] = 30;
            if (notes > 0)
            {
                notes--;
                SpawnFx(FxNote, eX[i], eY[i]);
            }
            DamageEnemy(i, trDmg, false);
        }
    }

    void FirePriest(byte j)                 // the bell: drones and guards in reach stand still
    {
        for (byte i = 0; i < enTop; i++)
            if (eType[i] != 0 && eType[i] != Tank && InRange(i, j))
                eSlow[i] = BellStun;
        SpawnFx(FxBash, (short)(tCx[j] - 2), (short)(tCy[j] - 16));
    }

    void Bless(byte j)                      // a Priest next door: the wait halves
    {
        if (tType[j] != Priest && Neighbour(tCol[j], tRow[j], Priest))
            trCd >>= 1;
    }

    bool Neighbour(byte c, byte r, byte type)   // one of that type left, right, above or below
    {
        for (byte k = 0; k < twTop; k++)
        {
            if (tType[k] != type)
                continue;
            int dc = tCol[k] - c, dr = tRow[k] - r;
            if (dr == 0 && (dc == 1 || dc == -1) || dc == 0 && (dr == 1 || dr == -1))
                return true;
        }
        return false;
    }

    byte SynFind(byte type, byte c, byte r) // the factor of the first pair that applies, 0: none
    {
        for (byte k = 0; k < SynTab.Length; k += 3)
            if (SynTab[k] == type && Neighbour(c, r, SynTab[k + 1]))
                return SynTab[k + 2];
        return 0;
    }

    short SynDmg(byte j, byte dmg) => tSyn[j] == 0 ? dmg : (short)((dmg * tSyn[j] + 8) >> 4);

    void SynUpdate()                        // after a build or a sale: bonuses for three at most
    {
        synCnt = 0;
        for (int pass = 0; pass < 2; pass++)
            for (byte j = 0; j < twTop; j++)
            {
                if (tType[j] == 0 || (tSyn[j] >= 17) != (pass == 0))
                    continue;
                byte f = SynFind(tType[j], tCol[j], tRow[j]);
                if (f >= 17)
                {
                    if (synCnt < SynMax)
                        synCnt++;
                    else
                        f = 0;
                }
                tSyn[j] = f;
            }
    }

    // ---- shots ----
    void SpawnProj(byte type, short dmg, byte flag, byte i, byte j)
    {
        byte p = 0;
        while (p < MaxPr && pType[p] != 0)
            p++;
        if (p == MaxPr)
            return;                         // lost (the wait and the sound still count)
        pType[p] = type;
        if (p >= prTop)
            prTop = (short)(p + 1);
        pX[p] = (byte)(tCx[j] * 2);
        pY[p] = (byte)(tCy[j] - 4);
        pTgt[p] = i;
        pDmg[p] = (byte)dmg;
        pFlag[p] = flag;
        pTx[p] = (byte)((eX[i] + 2) * 2);
        pTy[p] = (byte)(eY[i] + 6);
        pGen[p] = eGen[i];
    }

    void ProjStep(byte p)
    {
        byte i = pTgt[p];
        if (eType[i] != 0 && eGen[i] == pGen[p])
        {
            pTx[p] = (byte)((eX[i] + 2) * 2);
            pTy[p] = (byte)(eY[i] + 6);
        }
        else
            pFlag[p] |= 0x80;               // lost: on to where it was
        int k = (pType[p] - 1) * 2, sx = PSpeed[k], sy = PSpeed[k + 1];
        int d = pTx[p] - pX[p];
        bool hx = false, hy = false;
        if (d >= 0)
        {
            if (d < sx) { sx = d; hx = true; }
            pX[p] = (byte)(pX[p] + sx);
        }
        else
        {
            if (-d < sx) { sx = -d; hx = true; }
            pX[p] = (byte)(pX[p] - sx);
        }
        d = pTy[p] - pY[p];
        if (d >= 0)
        {
            if (d < sy) { sy = d; hy = true; }
            pY[p] = (byte)(pY[p] + sy);
        }
        else
        {
            if (-d < sy) { sy = -d; hy = true; }
            pY[p] = (byte)(pY[p] - sy);
        }
        if (!hx || !hy)
            return;
        byte t = pType[p];                  // it lands
        pType[p] = 0;
        if (t == PDakos)
        {
            int cx = pX[p] >> 1;
            SpawnFx(FxBash, (short)(cx - 2), (short)(pY[p] - 6));
            for (byte e = 0; e < enTop; e++)
            {
                if (eType[e] == 0)
                    continue;
                int ax = eX[e] + 2 - cx, ay = eY[e] + 6 - pY[p];
                if (ax < 5 && ax > -5 && ay < 13 && ay > -13)
                    DamageEnemy(e, pDmg[p], false);
            }
            return;
        }
        SpawnFx(t == PLaser ? FxZap : FxSpark, (short)((pX[p] >> 1) - 1), (short)(pY[p] - 2));
        if ((pFlag[p] & 0x80) != 0)
            return;                         // a lost shot hurts nobody
        if (t == PStone)
            Knockback(i);
        if (t == PLaser && eArm[i] > 0)
            eArm[i]--;                      // the laser melts the armour, for good
        DamageEnemy(i, pDmg[p], false);
    }

    void Knockback(byte i)                  // a stone throws a guard back along his road
    {
        if (eType[i] != Guard)
            return;
        byte[] road = RoadOf(i);
        for (int n = 0; n < 8 && eProg[i] != 0; n++)
        {
            int at = 4 + eSeg[i] * 3;
            if (eRem[i] >= road[at + 2])    // at the start of the segment: into the one before
            {
                eSeg[i]--;
                eRem[i] = 0;
                at -= 3;
            }
            eRem[i]++;
            eY[i] = (byte)(eY[i] - (sbyte)road[at + 1]);
            if (eSub[i] == 0)
            {
                eX[i] = (byte)(eX[i] - (sbyte)road[at]);
                eSub[i] = 2;
            }
            else
                eSub[i]--;
            eProg[i]--;
        }
    }

    // ---- effects ----
    void SpawnFx(byte type, short x, short y)
    {
        byte f = 0;
        while (f < MaxFx && fType[f] != 0)
            f++;
        if (f == MaxFx)
            return;
        if (x < 0 || x >= 128) x = 0;
        if (x > 76) x = 76;
        if (y < 0 || y >= 200) y = 0;
        if (y > 156) y = 156;
        fType[f] = type;
        if (f >= fxTop)
            fxTop = (short)(f + 1);
        fX[f] = (byte)x;
        fY[f] = (byte)y;
        fT[f] = FxTab[(type - 1) * 3 + 2];
    }

    // ---- money and points ----
    void Pay(short funds, short points)
    {
        Funds += funds;
        AddScore(points);
    }

    void AddScore(short n)
    {
        int s = Score + n;
        Score = s < 0 ? 0 : s > 65535 ? 65535 : s;
    }

    // ---- building and selling ----
    bool CanBuild()
    {
        int v = cellmap[curR * Cols + curC];
        return v == 0 || v == 2 && selType == Psssst;
    }

    void TryBuild()
    {
        byte j = 0;
        if (CanBuild() && Funds >= TT(selType, 0))
            while (j < MaxTw && tType[j] != 0)
                j++;
        if (!CanBuild() || Funds < TT(selType, 0) || j == MaxTw)
        {
            res.Sfx(Sfx.Error);
            return;
        }
        tType[j] = selType;
        if (j >= twTop)
            twTop = (short)(j + 1);
        tCol[j] = curC;
        tRow[j] = curR;
        tCx[j] = (byte)(curC * 4 + 2);
        tCy[j] = (byte)(curR * 12 + 6);
        tCd[j] = 8;
        tDis[j] = 0;
        tSyn[j] = 0;
        int at = curR * Cols + curC;
        cellmap[at] = (byte)(0x80 | j | (cellmap[at] == 2 ? 0x40 : 0));
        Funds -= TT(selType, 0);
        AddScore(TT(selType, 3));           // its damage as points
        SynUpdate();
        RedrawCell(curC, curR);
        res.Sfx(Sfx.Build);
        HudSet(HudFunds | HudInfo | HudTop);
    }

    void TrySell()
    {
        int at = curR * Cols + curC, v = cellmap[at];
        if ((v & 0x80) == 0)
            return;
        cellmap[at] = (byte)((v & 0x40) != 0 ? 2 : 0);
        int j = v & 0x1F;
        byte t = tType[j];
        Funds += TT(t, 7);
        AddScore((short)-TT(t, 3));
        tType[j] = 0;
        SynUpdate();
        RedrawCell(curC, curR);
        res.Sfx(Sfx.Sell);
        HudSet(HudFunds | HudInfo | HudTop);
    }
}
