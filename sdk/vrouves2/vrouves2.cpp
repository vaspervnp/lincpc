/* vrouves2.cpp - Let's Go for Vrouves (Πάμε για βρούβες) in C++ (plan item 66): the same game as
   sdk/vrouves (C#), rule for rule and picture for picture, written again in the C++ of the SDK to see
   how much smaller and faster it comes out. It reads the same data files (tools/vrouves.py):

       vrouves2 [directory of the data]         (/usr/share/vrouves if nothing is said)

   It needs the package vrouves for them (linpk install vrouves2 brings it along). The keys are the
   game's: the cursor keys, Q A O P or the joystick move the cursor, 1-9 choose a defender, SPACE /
   RETURN / ENTER / COPY / fire build, S or DEL sell, N calls the next wave, H pauses, ESC asks and a
   second ESC quits, L switches English / Greek, M the music; on the title D the difficulty.

   Where the C# version has classes (Res, Game, Title, Scene, Font, Dat), this has plain functions and
   globals: the game is one of each anyway. The tables and rules are those of Game.cs, Draw.cs,
   Title.cs and Vrouves.cs, in the same order, so that the two can be read side by side. The scene, the
   font and the run-length pictures are the C library's routines that LinCPC.Graphics calls too
   (gfx_scene, gfx_glyphs, gfx_unrle in sdk/lib/libc.asm). gen.h is made from sdk/vrouves/Gen.cs
   (tools/gen2h.py).

       tools/lcc.py sdk/vrouves2/vrouves2.cpp -I build/vrouves2 -o VROUVES2 --pages 48 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <lincpc.h>
#include <gfx.h>
#include <snd.h>
#include "gen.h"

/* the C library's routines behind LinCPC.Graphics (sdk/lib/libc.asm) */
void gfx_scene(char *hdr, char *tiles, char *map, char *images, char *list, char *dirty, char *buf);
void gfx_glyphs(int at, char *hdr, char *font, char *text, int n, char *buf, int stride);
char *gfx_unrle(char *src, char *end, char *dst, int room);
void bytes_down(char *p, int n);        /* every byte that is not 0, one less (libc.asm) */

#ifdef __LINCPC__
/* what a wave runs every frame and for every invader, defender and shot: in part 0, beside the scene's
   routines, so that they call each other with plain calls (a call into another part costs ~0.2 ms) */
#pragma first tick wave_update spawn_tick road_of enemy_move enemy_step base_hit damage_enemy
#pragma first crush_at tank_crush in_range find_target neighbour syn_find syn_dmg syn_update fire_*
#pragma first spawn_proj tower_think knockback proj_step spawn_fx add_score pay banner_tick has TT
#pragma first render can_build s_put s_hide s_touch s_flush sb rnd poll down hit on fire_hit
#pragma first game_run music feed screen_check jif input cursor draw_hud hud_set sfx
#endif

int sb(int v)                           /* a byte as a signed one */
{
    return v >= 128 ? v - 256 : v;
}

/* ======================================================================== the data files
   "VRV1", the number of sections, (offset, length) words, then the sections. */
struct Dat {
    int fd;
    char tab[64];
};

const char *dir;
char pathbuf[96];

char *mkpath(const char *name)
{
    strcpy(pathbuf, dir);
    strcat(pathbuf, "/");
    strcat(pathbuf, name);
    return pathbuf;
}

int dat_open(Dat *d, const char *name)  /* 1: open */
{
    char h[5];
    d->fd = open(mkpath(name), O_RDONLY, 0);
    if (d->fd < 0)
        return 0;
    if (read(d->fd, h, 5) != 5 || h[0] != 'V' || h[1] != 'R' || h[2] != 'V' || h[3] != '1' || h[4] > 16
        || read(d->fd, d->tab, h[4] * 4) != h[4] * 4) {
        close(d->fd);
        return 0;
    }
    return 1;
}

unsigned dat_off(Dat *d, int s) { return d->tab[s * 4] | (d->tab[s * 4 + 1] << 8); }
unsigned dat_len(Dat *d, int s) { return d->tab[s * 4 + 2] | (d->tab[s * 4 + 3] << 8); }

void dat_readat(Dat *d, int s, unsigned off, char *into, int n)
{
    lseek(d->fd, dat_off(d, s) + off);
    read(d->fd, into, n);
}

void dat_read(Dat *d, int s, char *into) { dat_readat(d, s, 0, into, dat_len(d, s)); }

char *dat_take(Dat *d, int s)           /* a section in memory of its own (for good: free gives nothing back) */
{
    char *a = (char *)malloc(dat_len(d, s) + 1);
    if (a)
        dat_read(d, s, a);
    return a;
}

/* ======================================================================== what the whole game shares */
#define TILE_BYTES (Stage_MaxTiles * 48)
char *pens, *glyphs, *images, *enemyFrames, *strEn, *strGr, *strData, *scoreTxt, *sfxTab, *sfxNotes, *melody, *bass;
unsigned melodyN, bassN;                /* notes */
char *tiles, *tilemap;                  /* the stage's: one buffer for all of them, and the scene's map */
char *fbuf, *slist, *sdirty, *sbuf;     /* the font's and the scene's work */
int lang, difficulty, lives;
char musicOn = 1;
char stageEn[256], stageGr[256];        /* the stage's three texts, both languages */
int stageAt[6];
#define STAGE_TEXT 1000
#define STAGE_ID 1000
#define WIN_ID 1001
#define LOSE_ID 1002

int res_load()                          /* 1: read */
{
    Dat d;
    if (!dat_open(&d, "vrouves.dat"))
        return 0;
    pens = dat_take(&d, Section_Pens);
    glyphs = dat_take(&d, Section_Glyphs);
    images = dat_take(&d, Section_Images);
    enemyFrames = dat_take(&d, Section_EnemyFrames);
    strEn = dat_take(&d, Section_StringsEn);
    strGr = dat_take(&d, Section_StringsGr);
    strData = dat_take(&d, Section_StringData);
    scoreTxt = dat_take(&d, Section_ScoreText);
    sfxTab = dat_take(&d, Section_SfxTable);
    sfxNotes = dat_take(&d, Section_SfxNotes);
    melody = dat_take(&d, Section_Melody);
    melodyN = dat_len(&d, Section_Melody) / 6;
    bass = dat_take(&d, Section_Bass);
    bassN = dat_len(&d, Section_Bass) / 6;
    close(d.fd);
    tiles = (char *)malloc(TILE_BYTES);
    tilemap = (char *)malloc(20 * 14);
    fbuf = (char *)malloc(80 * 8);
    slist = (char *)malloc(78 * 8);
    sdirty = (char *)malloc(20 * 14);
    sbuf = (char *)malloc(20 * 4 * 12);
    return fbuf && slist && sdirty && sbuf && pens && glyphs && images && enemyFrames && strEn && strGr && strData && scoreTxt && sfxTab && sfxNotes
        && melody && bass && tiles && tilemap;
}

char pens17[17];

void set_pens()
{
    int i;
    for (i = 0; i < 16; i++)
        pens17[i] = pens[i];
    pens17[16] = GFX_BLACK;
    gfx_inks(pens17);
}

void set_ink(int pen, int colour)
{
    pens17[pen] = colour;
    gfx_inks(pens17);
}

/* ---- the dice (main.asm: rand, a 16-bit xorshift; the seed takes the frame count at the title) ---- */
unsigned seed = 0xA5F3;

int rnd()
{
    unsigned h = seed >> 8, l = seed & 255, a, c;
    c = h & 1;                          /* ld a,h  rra (the carry, as it comes in: taken as clear) */
    a = (l >> 1) | (c << 7);            /* ld a,l  rra */
    c = l & 1;
    h = a ^ h;                          /* xor h   ld h,a */
    a = (h >> 1) | (c << 7);            /* ld a,l  rra; ld a,h  rra */
    l = (a ^ l) & 255;                  /* xor l   ld l,a */
    h = (l ^ h) & 255;                  /* xor h   ld h,a */
    seed = (h << 8) | l;
    return h;
}

/* ---- time: 50ths of a second ---- */
unsigned jif() { return (unsigned)jiffies(); }

/* ---- the keys: read once a frame, what is down and then what was pressed since the last look ---- */
char keys[20];
char anyKey, anyLast;

void poll()
{
    int *w = (int *)keys, now;
    gfx_keys(keys);
    gfx_press(keys + 10);
    now = w[0] | w[1] | w[2] | w[3] | w[4] | w[5] | w[6] | w[7] | w[8] | w[9];  /* (a loop of 20: 5 times as long) */
    anyKey = now || anyLast;
    anyLast = now != 0;
}

int down(int k) { return keys[k >> 3] & (1 << (k & 7)); }
int hit(int k) { return keys[10 + (k >> 3)] & (1 << (k & 7)); }
int on(int k) { return down(k) || hit(k); }
int fire_hit()
{
    return hit(KEY_SPACE) || hit(KEY_RETURN) || hit(KEY_ENTER) || hit(KEY_COPY) || hit(KEY_FIRE1) || hit(KEY_FIRE2);
}

/* ---- the font: glyphs 8 lines high, 2 bytes of Mode 0 wide (LinCPC.Graphics.Font) ---- */
char fhdr[4 + 256];
int inkNow = -1, paperNow = -1;

void font_init()
{
    fhdr[0] = 8;
    fhdr[1] = 2;
    fhdr[2] = 2;
}

void font_pens(int ink, int paper)
{
    int pattern, b, i, p;
    if (ink == inkNow && paper == paperNow)
        return;
    inkNow = ink;
    paperNow = paper;
    i = gfx_pen(0, ink);
    p = gfx_pen(0, paper);
    for (pattern = 0; pattern < 4; pattern++) {
        b = (pattern & 2) ? i & 0xAA : p & 0xAA;
        b |= (pattern & 1) ? i & 0x55 : p & 0x55;
        fhdr[4 + pattern] = b;
    }
}

void font_write(int x, int y, char *t, int n)       /* x in bytes */
{
    if (n <= 0)
        return;
    if (n * 2 + x > 80)
        n = (80 - x) / 2;
    gfx_glyphs(gfx_at(x, y), fhdr, glyphs, t, n, fbuf, 0);
}

void font_render(char *into, int stride, char *t, int n)
{
    if (n > 0)
        gfx_glyphs(-1, fhdr, glyphs, t, n, into, stride);
}

/* ---- text: a string is glyph numbers, 0xFE between lines, 0xFF at the end ---- */
char *text(int id, int *at)             /* the bytes a text is in, and where it starts there */
{
    char *tab;
    if (id >= STAGE_TEXT) {
        *at = stageAt[(lang == 0 ? 0 : 3) + id - STAGE_TEXT];
        return lang == 0 ? stageEn : stageGr;
    }
    tab = lang == 0 ? strEn : strGr;
    *at = tab[id * 2] | (tab[id * 2 + 1] << 8);
    return strData;
}

int line_len(char *t)
{
    int n = 0;
    while (t[n] < 0xFE)
        n++;
    return n;
}

int length(int id)
{
    int at;
    char *t = text(id, &at);
    return line_len(t + at);
}

void write_bytes(int col, int y, char *t)       /* line after line */
{
    int n;
    for (;;) {
        n = line_len(t);
        font_write(col * 2, y, t, n);
        if (t[n] == 0xFF)
            return;
        t += n + 1;
        y += 8;
    }
}

void say(int col, int y, int id)
{
    int at;
    char *t = text(id, &at);
    write_bytes(col, y, t + at);
}

void centered(int y, int id)
{
    int at, n;
    char *t = text(id, &at);
    n = line_len(t + at);
    font_write((40 - n) / 2 * 2, y, t + at, n);
}

char num[8];

void number(int col, int y, unsigned value, int digits, int zeros)
{
    int k;
    for (k = digits - 1; k >= 0; k--) {
        num[k] = Glyph_Zero + value % 10;
        value /= 10;
    }
    for (k = 0; k < digits - 1 && !zeros && num[k] == Glyph_Zero; k++)
        num[k] = Glyph_Space;
    font_write(col * 2, y, num, digits);
}

void glyph(int col, int y, int g)
{
    num[0] = g;
    font_write(col * 2, y, num, 1);
}

void score_line(int col, int y, unsigned points)  /* "SCORE 01903 LIVES 3" */
{
    char *t = scoreTxt;
    int n, n2;
    if (lang != 0) {                    /* (the Greek pair follows the English one) */
        t += line_len(t) + 1;
        t += line_len(t) + 1;
    }
    n = line_len(t);
    font_write(col * 2, y, t, n);
    number(col + n, y, points, 5, 1);
    t += n + 1;
    n2 = line_len(t);
    font_write((col + n + 5) * 2, y, t, n2);
    number(col + n + 5 + n2, y, lives, 1, 1);
}

void percent(int col, int y, int factor)            /* the neighbour bonus: +50%, +20%, -20%, -50% */
{
    num[0] = factor >= 17 ? Glyph_Plus : Glyph_Minus;
    num[1] = Glyph_Zero + (factor == 24 || factor == 8 ? 5 : 2);
    num[2] = Glyph_Zero;
    num[3] = Glyph_Percent;
    font_write(col * 2, y, num, 4);
}

/* ---- sound: effects on channel C, by priority; the music on A and B (hw.asm) ---- */
int sfxPrio;

void sfx(int id)
{
    int at = 1 + id * 4, first = sfxTab[at] | (sfxTab[at + 1] << 8), n = sfxTab[at + 2], prio = sfxTab[at + 3];
    if (snd_busy(2) > 0 && sfxPrio > prio)
        return;                         /* something more important is sounding */
    sfxPrio = prio;
    snd_stop(4);
    snd_play(2, sfxNotes + first * 6, n);
}

unsigned feed(int ch, char *notes, unsigned total, unsigned at)
{
    int room = 8 - snd_busy(ch), took;
    unsigned n;
    while (room > 0) {
        n = total - at < (unsigned)room ? total - at : room;
        took = snd_play(ch, notes + at * 6, n);
        if (took <= 0)
            break;
        at += took;
        room -= took;
        if (at >= total)
            at = 0;
    }
    return at;
}

unsigned melAt, bassAt;
char silent;

void music()                            /* the queues fed as they empty */
{
    if (!musicOn) {
        if (!silent) {
            snd_stop(3);
            silent = 1;
        }
        return;
    }
    silent = 0;
    melAt = feed(0, melody, melodyN, melAt);
    bassAt = feed(1, bass, bassN, bassAt);
}

/* ---- the screen ---- */
int checks;

int screen_check()                      /* Screen.Check: 1 when it was lost and is back */
{
    if (gfx_state() != 0 || (++checks & 15) == 0)
        return gfx_wait() == 1;
    return 0;
}

void fill(int x, int y, int w, int h, int pen) { gfx_fill(gfx_at(x, y), gfx_pen(0, pen), w, h); }

/* ======================================================================== the scene (LinCPC.Graphics.Scene)
   the village: 20 x 14 tiles of 4 bytes by 12 lines, from line 16, and 78 sprites over it */
#define PF_Y 16
#define COLS 20
#define ROWS 14
#define SLOTS 78
char shdr[16 + 256];

void scene_init()
{
    int b, keep, i;
    shdr[0] = 0;
    shdr[1] = PF_Y;
    shdr[2] = COLS;
    shdr[3] = ROWS;
    shdr[4] = 4;
    shdr[5] = 12;
    shdr[6] = SLOTS;
    for (b = 0; b < 256; b++) {         /* a pixel of pen 0 leaves the screen's pixel */
        keep = 0;
        if ((b & 0xAA) == 0)
            keep |= 0xAA;
        if ((b & 0x55) == 0)
            keep |= 0x55;
        shdr[16 + b] = keep;
    }
    for (i = 0; i < SLOTS; i++) {
        slist[i * 8 + 2] = 255;
        slist[i * 8 + 6] = 255;
    }
    memset(sdirty, 1, COLS * ROWS);
}

void s_put(int n, int x, int y, int image)
{
    char *s = slist + n * 8;
    s[0] = x;
    s[1] = y;
    s[2] = image;
}

void s_hide(int n) { slist[n * 8 + 2] = 255; }
void s_touch(int c, int r) { sdirty[r * COLS + c] = 1; }
void s_touch_all() { memset(sdirty, 1, COLS * ROWS); }
void s_cover(int row, int rows) { shdr[7] = row; shdr[8] = rows; }
void s_flush() { gfx_scene(shdr, tiles, tilemap, images, slist, sdirty, sbuf); }

/* ======================================================================== a stage (Game.cs) */
#define DRONE 1
#define GUARD 2
#define TANK 3
#define CRETAN 1
#define YIAYIA 2
#define BRIDE 3
#define PSSSST 4
#define CAULDRON 5
#define BAKER 6
#define LYRA 7
#define SHEPHERD 8
#define PRIEST 9
#define P_BULLET 1
#define P_PISTOL 2
#define P_LASER 3
#define P_DAKOS 4
#define P_STONE 5
#define FX_SPARK 1
#define FX_PUFF 2
#define FX_BASH 3
#define FX_POOF 4
#define FX_BOOM 5
#define FX_ZAP 6
#define FX_NOTE 7
#define MAX_EN 16
#define MAX_TW 32
#define MAX_PR 20
#define MAX_FX 8
#define WAVES 10
#define SYN_MAX 3
#define START_FUNDS 120
#define FIRST_COUNTDOWN 45
#define NEXT_COUNTDOWN 15
#define BELL_STILL 40
#define BELL_STUN 60

/* enemies: base hp, hp per wave, speed (16ths of a step a tick), armour, reward, damage to the base */
char ETab[18] = {6, 3, 20, 0, 3, 4,  16, 8, 9, 2, 4, 8,  50, 19, 7, 4, 10, 20};
/* defenders: cost, range, cooldown, damage, hits drones, projectile, sound, sell */
char TTab[72] = {
    35, 30, 18, 6, 1, P_BULLET, Sfx_Rifle, 17,
    50, 18, 22, 14, 0, 0, Sfx_Bash, 25,
    70, 28, 6, 4, 1, P_PISTOL, Sfx_Pistol, 35,
    80, 36, 10, 5, 1, P_LASER, Sfx_Laser, 40,
    110, 22, 32, 8, 0, 0, Sfx_Puff, 55,
    60, 34, 36, 16, 1, P_DAKOS, Sfx_Throw, 30,
    90, 26, 26, 4, 1, 0, Sfx_Lyra, 45,
    70, 44, 26, 14, 1, P_STONE, Sfx_Sling, 35,
    60, 30, 75, 0, 1, 0, Sfx_Bell, 30};
char PSpeed[10] = {6, 9, 7, 10, 10, 15, 3, 5, 4, 6};
char TowerImage[9] = {Spr_Cretan, Spr_Yiayia, Spr_Bride, Spr_Psssst, Spr_Cauldron, Spr_Baker, Spr_Lyra,
                      Spr_Shepherd, Spr_Priest};
char ProjImage[5] = {Spr_Bullet, Spr_Pistol, Spr_Laser, Spr_Dakos, Spr_Stone};
/* effects: frame a, frame b, how long */
char FxTab[21] = {Spr_SparkA, Spr_SparkB, 6,  Spr_PuffA, Spr_PuffB, 12,  Spr_BashA, Spr_BashB, 8,
                  Spr_PoofA, Spr_PoofB, 10,  Spr_BoomA, Spr_BoomB, 12,  Spr_ZapA, Spr_SparkB, 6,
                  Spr_NoteA, Spr_NoteB, 10};
/* neighbours (synergy.asm): defender, partner, damage in 16ths; the first that applies counts */
char SynTab[21] = {YIAYIA, BAKER, 19,  BRIDE, CRETAN, 24,  PSSSST, CRETAN, 13,  BAKER, CRETAN, 8,
                   LYRA, LYRA, 8,  LYRA, YIAYIA, 24,  SHEPHERD, LYRA, 24};

/* ---- the stage ---- */
char cellmap[COLS * ROWS], sacks[32], ground[128], air[128], ground2[128], waves[160];
int ground2Len;
unsigned unlock;
int toughness, ann1, ann2, flagX, flagY;
char priestStage;

/* ---- enemies ---- */
char eType[MAX_EN], eHp[MAX_EN], eArm[MAX_EN], eSpd[MAX_EN], eAcc[MAX_EN], eX[MAX_EN], eY[MAX_EN], eSlow[MAX_EN],
     eAnim[MAX_EN], eGen[MAX_EN], eSeg[MAX_EN], eRem[MAX_EN], eSub[MAX_EN], eRoad[MAX_EN];
int eProg[MAX_EN];
int enCount, genCtr;
/* ---- defenders ---- */
char tType[MAX_TW], tCol[MAX_TW], tRow[MAX_TW], tCd[MAX_TW], tCx[MAX_TW], tCy[MAX_TW], tDis[MAX_TW], tSyn[MAX_TW];
int synCnt;
/* ---- shots and effects ---- */
char pType[MAX_PR], pX[MAX_PR], pY[MAX_PR], pTgt[MAX_PR], pDmg[MAX_PR], pFlag[MAX_PR], pTx[MAX_PR], pTy[MAX_PR],
     pGen[MAX_PR];
char fType[MAX_FX], fX[MAX_FX], fY[MAX_FX], fT[MAX_FX];

/* ---- the state of play ---- */
int funds, hp, waveNum, gameOver;       /* gameOver: 1 won, 2 lost */
unsigned score;
char quit;
int waveState, cdSec, cdSub, sacksGone;
int spType, spLeft, spIv, spTimer, spAt;
int curC, curR, selType;
char paused, quitAsk;
int banTimer, msgTimer;
int budget;
int trRange, trRange2, trCd, trDmg, trFlags, trProj;
int best;
int enTop, twTop, prTop, fxTop;         /* the slots in use stop below these */

/* Draw.cs's state */
#define HUD_Y1 184
#define HUD_Y2 192
#define BANNER_Y (PF_Y + 6 * 12)
#define SL_TOWER 0
#define SL_ENEMY 32
#define SL_PROJ 48
#define SL_FX 68
#define SL_FLAG 76
#define SL_CURSOR 77
#define HUD_WAVE 1
#define HUD_INFO 2
#define HUD_STATUS 4
#define HUD_FUNDS 8
#define HUD_HP 16
#define HUD_TOP 32
#define HUD_SCORE 64                    /* only the score's digits (a kill: not the whole top bar) */
int hud;
char banOn, msgOn;
int ban1, ban2, msg1, msg2;
unsigned frames;
int rep;
int rEn, rPr, rFx;
char aff;

void hud_set(int what) { hud |= what; }
void msg_show(int id1, int id2);
void msg_clear();
void banner_show(int id1, int id2);
void banner_clear();
void redraw_cell(int c, int r);

int has(int t) { return (unlock & (1 << (t - 1))) != 0; }
char *ttRow[10];                        /* each type's row of TTab (tt_init) */
int tyR2[10];                           /* each type's range, squared: worked out once */
int TT(int t, int k) { return ttRow[t][k]; }

void tt_init()                          /* (once, at the start) */
{
    int i;
    for (i = 1; i < 10; i++) {
        ttRow[i] = TTab + (i - 1) * 8;
        tyR2[i] = TT(i, 1) * TT(i, 1);
    }
}
int nDis;                               /* defenders put out (tDis) */

void stage_texts(Dat *d)
{
    int k, ae = 0, ag = 0, se, sg;
    for (k = 0; k < 3; k++) {
        se = StageSection_StageEn + 2 * k;
        sg = se + 1;
        stageAt[k] = ae;
        stageAt[3 + k] = ag;
        dat_readat(d, se, 0, stageEn + ae, dat_len(d, se));
        dat_readat(d, sg, 0, stageGr + ag, dat_len(d, sg));
        ae += dat_len(d, se);
        ag += dat_len(d, sg);
    }
}

int game_init(int stage, unsigned sc)   /* 1: the stage is there */
{
    Dat d, bank;
    char name[12], info[9], ti[160];
    int k, n, run, i;
    unsigned first;
    strcpy(name, "stage00.dat");
    name[5] = '0' + (stage + 1) / 10;
    name[6] = '0' + (stage + 1) % 10;
    if (!dat_open(&d, name))
        return 0;
    dat_read(&d, StageSection_Info, info);
    unlock = info[0] | (info[1] << 8);
    ann1 = info[2];
    ann2 = info[3];
    toughness = info[4];
    flagX = info[6];
    flagY = info[7];
    priestStage = (unlock & (1 << (PRIEST - 1))) != 0;
    dat_read(&d, StageSection_TileMap, tilemap);
    dat_read(&d, StageSection_CellMap, cellmap);
    dat_read(&d, StageSection_Sacks, sacks);
    dat_read(&d, StageSection_Ground, ground);
    dat_read(&d, StageSection_Air, air);
    ground2Len = dat_len(&d, StageSection_Ground2);
    dat_read(&d, StageSection_Ground2, ground2);
    dat_read(&d, StageSection_Waves, waves);
    stage_texts(&d);
    n = dat_len(&d, StageSection_Tiles) / 2;
    dat_read(&d, StageSection_Tiles, ti);
    close(d.fd);
    if (!dat_open(&bank, "tiles.dat"))
        return 0;
    for (k = 0; k < n;) {               /* tiles that follow each other there: one read */
        first = ti[2 * k] | (ti[2 * k + 1] << 8);
        run = 1;
        while (k + run < n && (ti[2 * (k + run)] | (ti[2 * (k + run) + 1] << 8)) == first + run)
            run++;
        dat_readat(&bank, 0, first * 48, tiles + k * 48, run * 48);
        k += run;
    }
    close(bank.fd);
    score = sc;
    funds = START_FUNDS;
    hp = 100;
    waveNum = gameOver = 0;
    quit = 0;
    waveState = sacksGone = 0;
    cdSec = FIRST_COUNTDOWN;
    cdSub = 25;
    spType = spLeft = spIv = spTimer = spAt = 0;
    curC = 7;
    curR = 3;
    selType = CRETAN;
    paused = quitAsk = 0;
    banTimer = msgTimer = 0;
    enCount = genCtr = synCnt = 0;
    enTop = twTop = prTop = fxTop = 0;
    memset(eType, 0, MAX_EN);
    memset(tType, 0, MAX_TW);
    memset(tCd, 0, MAX_TW);
    memset(tDis, 0, MAX_TW);
    nDis = 0;
    memset(pType, 0, MAX_PR);
    memset(fType, 0, MAX_FX);
    hud = 0;
    banOn = msgOn = 0;
    frames = 0;
    rep = 0;
    rEn = MAX_EN;
    rPr = MAX_PR;
    rFx = MAX_FX;
    aff = 0;
    for (i = 0; i < SLOTS; i++)         /* SceneOpen */
        s_hide(i);
    s_touch_all();
    return 1;
}

/* ---- money and points ---- */
void add_score(int n)
{
    long s = (long)score + n;
    if (s < 0)
        s = 0;
    if (s > 65535L)
        s = 65535L;
    score = (unsigned)s;
}

void pay(int f, int points)
{
    funds += f;
    add_score(points);
}

/* ---- effects ---- */
void spawn_fx(int type, int x, int y)
{
    int f = 0;
    while (f < MAX_FX && fType[f] != 0)
        f++;
    if (f == MAX_FX)
        return;
    if (x < 0 || x >= 128) x = 0;
    if (x > 76) x = 76;
    if (y < 0 || y >= 200) y = 0;
    if (y > 156) y = 156;
    fType[f] = type;
    if (f >= fxTop)
        fxTop = f + 1;
    fX[f] = x;
    fY[f] = y;
    fT[f] = FxTab[(type - 1) * 3 + 2];
}

/* ---- waves ---- */
void load_group()
{
    if (waves[spAt] == 0) {
        spLeft = 0;
        return;
    }
    spType = waves[spAt];
    spLeft = waves[spAt + 1];
    spIv = spTimer = waves[spAt + 2];
    spAt += 3;
}

void start_wave()
{
    int w;
    if (banTimer != 0)
        banner_clear();
    if (waveNum >= WAVES)
        return;
    spAt = 0;                           /* the wave's groups: (type, count, interval) ..., 0 */
    for (w = 0; w < waveNum; w++) {
        while (waves[spAt] != 0)
            spAt += 3;
        spAt++;
    }
    waveNum++;
    waveState = 1;
    load_group();
    spTimer = 10;
    if (waveNum == WAVES) {
        msg_show(Str_BFinal, 255);
        msgTimer = 100;
    } else
        msg_clear();
    sfx(Sfx_Wave);
    hud_set(HUD_WAVE | HUD_STATUS);
}

/* ---- enemies ---- */
char *road_of(int i) { return eRoad[i] == 1 ? air : eRoad[i] == 2 ? ground2 : ground; }

int spawn_enemy(int t)
{
    int i = 0, k, h, n;
    char *road;
    while (i < MAX_EN && eType[i] != 0)
        i++;
    if (i == MAX_EN)
        return 0;
    eType[i] = t;
    if (i >= enTop)
        enTop = i + 1;
    k = (t - 1) * 6;
    h = ETab[k];
    for (n = waveNum + toughness; n > 0; n--) {     /* (it stops at 255 on the way) */
        h += ETab[k + 1];
        if (h > 255)
            h = 255;
    }
    eHp[i] = h;
    eSpd[i] = ETab[k + 2];
    eArm[i] = ETab[k + 3];
    eAcc[i] = 0;
    eProg[i] = 0;
    eSlow[i] = 0;
    eSeg[i] = 0;
    eAnim[i] = rnd();
    genCtr = (genCtr + 1) & 255;
    eGen[i] = genCtr;
    eRoad[i] = t == DRONE ? 1 : (genCtr & 1) != 0 && ground2Len > 0 ? 2 : 0;
    road = road_of(i);
    eX[i] = road[0];
    eY[i] = road[1];
    eSub[i] = road[2];
    eRem[i] = road[3];
    enCount++;
    return 1;
}

void spawn_tick()
{
    if (spLeft == 0 || --spTimer != 0)
        return;
    if (!spawn_enemy(spType)) {
        spTimer = 1;                    /* no room: the next tick */
        return;
    }
    spTimer = spIv;
    if (--spLeft == 0)
        load_group();
}

void wave_update()
{
    if (hp == 0) {
        gameOver = 2;
        return;
    }
    if (waveState == 0) {
        if (cdSub == 0) {
            if (cdSec == 0) {
                start_wave();
                return;
            }
            cdSec--;
            cdSub = 25;
            hud_set(HUD_STATUS);
        }
        cdSub--;
        return;
    }
    spawn_tick();
    if (spLeft != 0 || enCount != 0)
        return;
    funds += 15 + 3 * waveNum;          /* wave cleared */
    hud_set(HUD_FUNDS | HUD_STATUS);
    if (waveNum == WAVES) {
        add_score(funds);               /* stage won: the vrouves left are points */
        gameOver = 1;
        return;
    }
    waveState = 0;
    cdSec = NEXT_COUNTDOWN;
    cdSub = 25;
    msg_show(Str_BClear, Str_BNext);
    sfx(Sfx_Sell);
}

void call_wave_now()                    /* N: half the seconds left as vrouves, all of them as points */
{
    if (waveState != 0)
        return;
    pay(cdSec >> 1, cdSec);
    hud_set(HUD_FUNDS | HUD_TOP);
    start_wave();
}

int enemy_step(int i)                   /* 1: it has arrived */
{
    char *road = road_of(i);
    int at = 4 + eSeg[i] * 3, sub, n;
    eY[i] = eY[i] + sb(road[at + 1]);
    sub = eSub[i] + 1;
    if (sub >= 3) {
        eX[i] = eX[i] + sb(road[at]);
        sub = 0;
    }
    eSub[i] = sub;
    eProg[i]++;
    if (--eRem[i] != 0)
        return 0;
    eSeg[i]++;
    n = road[at + 5];
    if (n == 0)
        return 1;
    eRem[i] = n;
    return 0;
}

void base_hit(int dmg)
{
    int k;
    hp = hp - dmg < 0 ? 0 : hp - dmg;
    hud_set(HUD_HP);
    sfx(Sfx_Hurt);
    while (sacksGone < 5 && hp <= 80 - 20 * sacksGone) {   /* the sacks go at 80, 60, 40, 20, 0 */
        k = sacksGone * 4;
        tilemap[sacks[k + 1] * COLS + sacks[k]] = sacks[k + 3];
        redraw_cell(sacks[k], sacks[k + 1]);
        sacksGone++;
    }
}

void damage_enemy(int i, int dmg, int ignore)       /* ignore: the armour does not count */
{
    int h, t;
    if (!ignore) {
        dmg -= eArm[i];
        if (dmg <= 0)
            dmg = 1;
    }
    h = eHp[i] - dmg;
    if (h > 0) {
        eHp[i] = h;
        return;
    }
    t = eType[i];                       /* killed */
    pay(ETab[(t - 1) * 6 + 4], ETab[(t - 1) * 6 + 5]);
    eType[i] = 0;
    enCount--;
    spawn_fx(t == TANK ? FX_BOOM : FX_POOF, eX[i], eY[i]);
    sfx(Sfx_Die);
    hud_set(HUD_FUNDS | HUD_SCORE);
}

void crush_at(int c, int r)
{
    int v, j;
    if (c < 0 || c >= COLS || r < 0 || r >= ROWS)
        return;
    v = cellmap[r * COLS + c];
    if ((v & 0x80) == 0)
        return;
    j = v & 0x1F;
    if (tType[j] != CAULDRON || tDis[j] != 0)
        return;
    tDis[j] = 125;
    nDis++;
    redraw_cell(c, r);
    sfx(Sfx_Crush);
}

void tank_crush(int i)                  /* tanks dent the cauldrons next to their cell */
{
    int c = ((eX[i] + 2) >> 2) & 63, r = (eY[i] + 6) / 12;
    crush_at(c - 1, r);
    crush_at(c + 1, r);
    crush_at(c, r - 1);
    crush_at(c, r + 1);
}

void enemy_move(int i)
{
    int c = eSpd[i], s = eSlow[i], t, n;
    if (s != 0) {
        eSlow[i] = s - 1;
        c >>= 1;
        if (s > BELL_STILL)             /* the Priest's bell: standing still */
            c = 0;
    }
    t = eAcc[i] + c;
    eAcc[i] = t & 15;
    for (n = t >> 4; n > 0; n--)
        if (enemy_step(i)) {
            int dmg = ETab[(eType[i] - 1) * 6 + 5];     /* it reached the base */
            eType[i] = 0;
            enCount--;
            base_hit(dmg);
            return;
        }
    eAnim[i]++;
    if (eType[i] == TANK && (eAnim[i] & 7) == 0)
        tank_crush(i);
}

/* ---- defenders ---- */
int in_range(int i, int j)              /* a circle in cells: a byte counts 3, a line 1 */
{
    int dx = eX[i] + 2 - tCx[j], dy;
    if (dx < 0)
        dx = -dx;
    dx = dx + dx + dx;
    if (dx > trRange)
        return 0;
    dy = eY[i] + 6 - tCy[j];
    if (dy < 0)
        dy = -dy;
    return dy <= trRange && dx * dx + dy * dy <= trRange2;
}

int find_target(int j)                  /* the one furthest along within reach -> best */
{
    int bp = 0, i, p;
    for (i = 0; i < enTop; i++) {
        if (eType[i] == 0 || eType[i] == DRONE && trFlags == 0 || !in_range(i, j))
            continue;
        p = eProg[i] + 1;
        if (p > bp) {
            bp = p;
            best = i;
        }
    }
    return bp != 0;
}

int neighbour(int c, int r, int type)   /* one of that type left, right, above or below */
{
    int k, dc, dr;
    for (k = 0; k < twTop; k++) {
        if (tType[k] != type)
            continue;
        dc = tCol[k] - c;
        dr = tRow[k] - r;
        if (dr == 0 && (dc == 1 || dc == -1) || dc == 0 && (dr == 1 || dr == -1))
            return 1;
    }
    return 0;
}

int syn_find(int type, int c, int r)    /* the factor of the first pair that applies, 0: none */
{
    int k;
    for (k = 0; k < 21; k += 3)
        if (SynTab[k] == type && neighbour(c, r, SynTab[k + 1]))
            return SynTab[k + 2];
    return 0;
}

int syn_dmg(int j, int dmg) { return tSyn[j] == 0 ? dmg : (dmg * tSyn[j] + 8) >> 4; }

void syn_update()                       /* after a build or a sale: bonuses for three at most */
{
    int pass, j, f;
    synCnt = 0;
    for (pass = 0; pass < 2; pass++)
        for (j = 0; j < twTop; j++) {
            if (tType[j] == 0 || (tSyn[j] >= 17) != (pass == 0))
                continue;
            f = syn_find(tType[j], tCol[j], tRow[j]);
            if (f >= 17) {
                if (synCnt < SYN_MAX)
                    synCnt++;
                else
                    f = 0;
            }
            tSyn[j] = f;
        }
}

void fire_yiayia(int j)                 /* slows every walker in reach, whacks the target */
{
    int i;
    for (i = 0; i < enTop; i++)
        if (eType[i] > DRONE && in_range(i, j))
            eSlow[i] = 40;
    spawn_fx(FX_BASH, eX[best], eY[best]);
    damage_enemy(best, trDmg, 0);
}

void fire_cauldron(int j)               /* hurts every walker in reach, armour or not, and slows them */
{
    int clouds = 2, i;
    for (i = 0; i < enTop; i++) {
        if (eType[i] <= DRONE || !in_range(i, j))
            continue;
        eSlow[i] = 30;
        if (clouds > 0) {
            clouds--;
            spawn_fx(FX_PUFF, eX[i], eY[i]);
        }
        damage_enemy(i, trDmg, 1);
    }
}

void fire_lyra(int j)                   /* every invader in reach; the drones, charmed, slow down */
{
    int notes = 2, i;
    for (i = 0; i < enTop; i++) {
        if (eType[i] == 0 || !in_range(i, j))
            continue;
        if (eType[i] == DRONE)
            eSlow[i] = 30;
        if (notes > 0) {
            notes--;
            spawn_fx(FX_NOTE, eX[i], eY[i]);
        }
        damage_enemy(i, trDmg, 0);
    }
}

void fire_priest(int j)                 /* the bell: drones and guards in reach stand still */
{
    int i;
    for (i = 0; i < enTop; i++)
        if (eType[i] != 0 && eType[i] != TANK && in_range(i, j))
            eSlow[i] = BELL_STUN;
    spawn_fx(FX_BASH, tCx[j] - 2, tCy[j] - 16);
}

void spawn_proj(int type, int dmg, int flag, int i, int j)
{
    int p = 0;
    while (p < MAX_PR && pType[p] != 0)
        p++;
    if (p == MAX_PR)
        return;                         /* lost (the wait and the sound still count) */
    pType[p] = type;
    if (p >= prTop)
        prTop = p + 1;
    pX[p] = tCx[j] * 2;
    pY[p] = tCy[j] - 4;
    pTgt[p] = i;
    pDmg[p] = dmg;
    pFlag[p] = flag;
    pTx[p] = (eX[i] + 2) * 2;
    pTy[p] = eY[i] + 6;
    pGen[p] = eGen[i];
}

void tower_think(int j)
{
    int t, dmg, flag;
    char *row;
    if (tDis[j] != 0) {
        if (--tDis[j] == 0) {
            nDis--;
            redraw_cell(tCol[j], tRow[j]);
        }
        return;
    }
    if (budget == 0)                    /* only a few look for a target in a tick */
        return;
    budget--;
    t = tType[j];
    row = ttRow[t];                     /* (its row of the table, read in line) */
    trRange = row[1];
    trRange2 = tyR2[t];
    trCd = row[2];
    trDmg = syn_dmg(j, row[3]);
    trFlags = row[4];
    trProj = row[5];
    if (!find_target(j)) {
        tCd[j] = 5;                     /* nobody in reach: look again later (4 ticks: tick counts this one) */
        return;
    }
    if (priestStage && tType[j] != PRIEST && neighbour(tCol[j], tRow[j], PRIEST))
        trCd >>= 1;                     /* a Priest next door: the wait halves */
    tCd[j] = trCd + 1;                  /* (+1: tick counts this one down at once) */
    sfx(row[6]);
    switch (t) {
    case YIAYIA: fire_yiayia(j); return;
    case CAULDRON: fire_cauldron(j); return;
    case LYRA: fire_lyra(j); return;
    case PRIEST: fire_priest(j); return;
    }
    dmg = trDmg;
    flag = 0;
    if (t == BRIDE && rnd() < 64) {     /* one in four: a critical */
        dmg *= 3;
        flag = 1;
    }
    spawn_proj(trProj, dmg, flag, best, j);
}

/* ---- shots ---- */
void knockback(int i)                   /* a stone throws a guard back along his road */
{
    char *road;
    int n, at;
    if (eType[i] != GUARD)
        return;
    road = road_of(i);
    for (n = 0; n < 8 && eProg[i] != 0; n++) {
        at = 4 + eSeg[i] * 3;
        if (eRem[i] >= road[at + 2]) {  /* at the start of the segment: into the one before */
            eSeg[i]--;
            eRem[i] = 0;
            at -= 3;
        }
        eRem[i]++;
        eY[i] = eY[i] - sb(road[at + 1]);
        if (eSub[i] == 0) {
            eX[i] = eX[i] - sb(road[at]);
            eSub[i] = 2;
        } else
            eSub[i]--;
        eProg[i]--;
    }
}

void proj_step(int p)
{
    int i = pTgt[p], k, sx, sy, d, t, cx, e, ax, ay;
    char hx = 0, hy = 0;
    if (eType[i] != 0 && eGen[i] == pGen[p]) {
        pTx[p] = (eX[i] + 2) * 2;
        pTy[p] = eY[i] + 6;
    } else
        pFlag[p] |= 0x80;               /* lost: on to where it was */
    k = (pType[p] - 1) * 2;
    sx = PSpeed[k];
    sy = PSpeed[k + 1];
    d = pTx[p] - pX[p];
    if (d >= 0) {
        if (d < sx) { sx = d; hx = 1; }
        pX[p] = pX[p] + sx;
    } else {
        if (-d < sx) { sx = -d; hx = 1; }
        pX[p] = pX[p] - sx;
    }
    d = pTy[p] - pY[p];
    if (d >= 0) {
        if (d < sy) { sy = d; hy = 1; }
        pY[p] = pY[p] + sy;
    } else {
        if (-d < sy) { sy = -d; hy = 1; }
        pY[p] = pY[p] - sy;
    }
    if (!hx || !hy)
        return;
    t = pType[p];                       /* it lands */
    pType[p] = 0;
    if (t == P_DAKOS) {
        cx = pX[p] >> 1;
        spawn_fx(FX_BASH, cx - 2, pY[p] - 6);
        for (e = 0; e < enTop; e++) {
            if (eType[e] == 0)
                continue;
            ax = eX[e] + 2 - cx;
            ay = eY[e] + 6 - pY[p];
            if (ax < 5 && ax > -5 && ay < 13 && ay > -13)
                damage_enemy(e, pDmg[p], 0);
        }
        return;
    }
    spawn_fx(t == P_LASER ? FX_ZAP : FX_SPARK, (pX[p] >> 1) - 1, pY[p] - 2);
    if ((pFlag[p] & 0x80) != 0)
        return;                         /* a lost shot hurts nobody */
    if (t == P_STONE)
        knockback(i);
    if (t == P_LASER && eArm[i] > 0)
        eArm[i]--;                      /* the laser melts the armour, for good */
    damage_enemy(i, pDmg[p], 0);
}

/* ---- the banner and the top bar's messages ---- */
void banner_draw()
{
    int edge = gfx_pen(0, 8);
    fill(0, BANNER_Y, 80, 24, 6);       /* pen 6, a frame of pen 8 */
    gfx_fill(gfx_at(0, BANNER_Y), edge, 80, 1);
    gfx_fill(gfx_at(0, BANNER_Y + 23), edge, 80, 1);
    gfx_fill(gfx_at(0, BANNER_Y), edge, 1, 24);
    gfx_fill(gfx_at(79, BANNER_Y), edge, 1, 24);
    font_pens(8, 6);
    centered(BANNER_Y + 3, ban1);
    if (ban2 != 255) {
        font_pens(5, 6);
        centered(BANNER_Y + 13, ban2);
    }
}

void banner_show(int id1, int id2)
{
    ban1 = id1;
    ban2 = id2;
    banOn = 1;
    banTimer = 0;
    s_cover(6, 2);
    banner_draw();
}

void banner_clear()
{
    int k;
    if (!banOn)
        return;
    banOn = 0;
    banTimer = 0;
    s_cover(0, 0);
    for (k = 0; k < 2 * COLS; k++)      /* the scene there again */
        s_touch(k % COLS, 6 + k / COLS);
}

void msg_show(int id1, int id2)
{
    msg1 = id1;
    msg2 = id2;
    msgOn = 1;
    msgTimer = 0;
    hud_set(HUD_TOP);
}

void msg_clear()
{
    if (!msgOn)
        return;
    msgOn = 0;
    hud_set(HUD_TOP);
}

void banner_tick()                      /* the announcement goes after a while */
{
    if (banTimer != 0 && --banTimer == 0)
        banner_clear();
    if (msgTimer != 0 && --msgTimer == 0)
        msg_clear();
}

/* ---- one tick (game_tick) ---- */
#ifdef RICH
unsigned nTicks, nLoops, tStart;        /* (measuring: game turns and loops, from N on) */
#endif

void tick()
{
#ifdef RICH
    nTicks++;
#endif
    int i;
    char *tc;
    budget = 4;
    wave_update();
    for (i = 0; i < enTop; i++)
        if (eType[i] != 0)
            enemy_move(i);
    /* the defenders: only those whose wait is over think (memchr finds them, in the C library's
       assembly), then every wait is one less at once; a loop over all of them in C cost ~500 cycles
       a defender a tick (plan item 85) */
    tc = tCd;
    while (budget > 0 && tc < tCd + twTop && (tc = memchr(tc, 0, tCd + twTop - tc)) != 0) {
        i = tc - tCd;
        if (tType[i] != 0 && tDis[i] == 0)
            tower_think(i);
        tc++;
    }
    if (nDis)                           /* (a Cauldron put out by a tank: its own count) */
        for (i = 0; i < twTop; i++)
            if (tDis[i] != 0) {
                if (tType[i] == 0) {
                    tDis[i] = 0;
                    nDis--;
                } else
                    tower_think(i);
            }
    bytes_down(tCd, twTop);
    for (i = 0; i < prTop; i++)
        if (pType[i] != 0)
            proj_step(i);
    for (i = 0; i < fxTop; i++)
        if (fType[i] != 0 && --fT[i] == 0)
            fType[i] = 0;
    while (enTop > 0 && eType[enTop - 1] == 0)
        enTop--;
    while (twTop > 0 && tType[twTop - 1] == 0)
        twTop--;
    while (prTop > 0 && pType[prTop - 1] == 0)
        prTop--;
    while (fxTop > 0 && fType[fxTop - 1] == 0)
        fxTop--;
    banner_tick();
}

/* ---- building and selling ---- */
int can_build()
{
    int v = cellmap[curR * COLS + curC];
    return v == 0 || v == 2 && selType == PSSSST;
}

void try_build()
{
    int j = 0, at;
    if (can_build() && funds >= TT(selType, 0))
        while (j < MAX_TW && tType[j] != 0)
            j++;
    if (!can_build() || funds < TT(selType, 0) || j == MAX_TW) {
        sfx(Sfx_Error);
        return;
    }
    tType[j] = selType;
    if (j >= twTop)
        twTop = j + 1;
    tCol[j] = curC;
    tRow[j] = curR;
    tCx[j] = curC * 4 + 2;
    tCy[j] = curR * 12 + 6;
    tCd[j] = 8;
    tDis[j] = 0;
    tSyn[j] = 0;
    at = curR * COLS + curC;
    cellmap[at] = 0x80 | j | (cellmap[at] == 2 ? 0x40 : 0);
    funds -= TT(selType, 0);
    add_score(TT(selType, 3));          /* its damage as points */
    syn_update();
    redraw_cell(curC, curR);
    sfx(Sfx_Build);
    hud_set(HUD_FUNDS | HUD_INFO | HUD_TOP);
}

void try_sell()
{
    int at = curR * COLS + curC, v = cellmap[at], j, t;
    if ((v & 0x80) == 0)
        return;
    cellmap[at] = (v & 0x40) != 0 ? 2 : 0;
    j = v & 0x1F;
    t = tType[j];
    funds += TT(t, 7);
    add_score(-TT(t, 3));
    tType[j] = 0;
    syn_update();
    redraw_cell(curC, curR);
    sfx(Sfx_Sell);
    hud_set(HUD_FUNDS | HUD_INFO | HUD_TOP);
}

/* ======================================================================== a stage on the screen (Draw.cs) */
void redraw_cell(int c, int r)          /* a tile or a defender changed there */
{
    int j, img;
    s_touch(c, r);
    for (j = 0; j < MAX_TW; j++) {
        if (tType[j] == 0) {
            s_hide(SL_TOWER + j);
            continue;
        }
        img = tType[j] == CAULDRON && tDis[j] != 0 ? Spr_CauldronX : TowerImage[tType[j] - 1];
        s_put(SL_TOWER + j, tCol[j] * 4, tRow[j] * 12, img);
    }
}

void render()                           /* the sprites straight into the scene's table */
{
    char *sp;
    int ne = enTop > rEn ? enTop : rEn, np = prTop > rPr ? prTop : rPr, nf = fxTop > rFx ? fxTop : rFx;
    int i, dx, dir, v, ok;
    rEn = enTop;                        /* (up to the marks as they were too: what emptied there is hidden once) */
    rPr = prTop;
    rFx = fxTop;
    for (i = 0, sp = slist + SL_ENEMY * 8; i < ne; i++, sp += 8) {
        if (eType[i] == 0) {
            sp[2] = 255;
            continue;
        }
        dx = sb(road_of(i)[4 + eSeg[i] * 3]);
        dir = dx == 0 ? 0 : dx < 0 ? 1 : 2;
        sp[0] = eX[i];
        sp[1] = eY[i];
        sp[2] = enemyFrames[((eType[i] - 1) * 3 + dir) * 2 + ((eAnim[i] >> 2) & 1)];
    }
    for (i = 0, sp = slist + SL_PROJ * 8; i < np; i++, sp += 8)
        if (pType[i] == 0)
            sp[2] = 255;
        else {
            sp[0] = pX[i] >> 1;
            sp[1] = pY[i];
            sp[2] = (pFlag[i] & 1) != 0 ? Spr_PistolCrit : ProjImage[pType[i] - 1];
        }
    for (i = 0, sp = slist + SL_FX * 8; i < nf; i++, sp += 8)
        if (fType[i] == 0)
            sp[2] = 255;
        else {
            sp[0] = fX[i];
            sp[1] = fY[i];
            sp[2] = FxTab[(fType[i] - 1) * 3 + ((fT[i] & 4) != 0 ? 1 : 0)];
        }
    sp = slist + SL_FLAG * 8;
    sp[0] = flagX;
    sp[1] = flagY;
    sp[2] = (frames & 16) != 0 ? Spr_FlagB : Spr_FlagA;
    sp = slist + SL_CURSOR * 8;
    if (gameOver != 0)
        sp[2] = 255;
    else {
        v = cellmap[curR * COLS + curC];
        ok = (v & 0x80) != 0 || can_build() && funds >= TT(selType, 0);
        sp[0] = curC * 4;
        sp[1] = curR * 12;
        sp[2] = !ok ? Spr_CursorBad : (frames & 8) != 0 ? Spr_CursorOkB : Spr_CursorOk;
    }
    s_flush();
}

void draw_all()                         /* at the start, and when the screen was lost */
{
    set_pens();
    s_touch_all();
    if (banOn)
        banner_draw();
    hud = HUD_TOP | HUD_WAVE | HUD_FUNDS | HUD_HP | HUD_INFO | HUD_STATUS;
    gfx_fill(gfx_at(0, HUD_Y1), 0, 80, 16);
    font_pens(5, 0);
    say(12, HUD_Y1, Str_SFunds);
    say(24, HUD_Y1, Str_SHp);
}

unsigned hudAt;                         /* when the numbers were drawn last */

void draw_hud()
{
    int h, v, t, f;
    if (hud == 0)
        return;
    if ((hud & ~(HUD_FUNDS | HUD_SCORE)) == 0 && frames - hudAt < 10)
        return;                         /* (the score and the funds: five times a second at most) */
    if ((hud & HUD_FUNDS) != 0 && (funds >= TT(selType, 0)) != aff)
        hud |= HUD_INFO;
    hudAt = frames;
    h = hud;
    hud = 0;
    if ((h & (HUD_SCORE | HUD_TOP)) == HUD_SCORE && !msgOn) {
        char *st = scoreTxt;            /* the digits after "SCORE " */
        if (lang != 0) {
            st += line_len(st) + 1;
            st += line_len(st) + 1;
        }
        font_pens(5, 0);
        number(line_len(st), 8, score, 5, 1);
    }
    if ((h & HUD_TOP) != 0) {
        if (msgOn) {
            fill(0, 0, 80, 16, 6);
            font_pens(8, 6);
            centered(0, msg1);
            if (msg2 != 255) {
                font_pens(5, 6);
                centered(8, msg2);
            }
        } else {
            gfx_fill(gfx_at(0, 0), 0, 80, 16);
            font_pens(8, 0);
            say(0, 0, Str_STitle);
            font_pens(5, 0);
            score_line(0, 8, score);
        }
    }
    if ((h & HUD_WAVE) != 0) {
        gfx_fill(gfx_at(0, HUD_Y1), 0, 22, 8);
        font_pens(5, 0);
        say(0, HUD_Y1, Str_SWave);
        font_pens(8, 0);
        number(5, HUD_Y1, waveNum, 2, 1);
        glyph(7, HUD_Y1, Glyph_Slash);
        number(8, HUD_Y1, WAVES, 2, 1);
    }
    if ((h & HUD_FUNDS) != 0) {
        font_pens(8, 0);
        number(19, HUD_Y1, funds, 4, 0);
    }
    if ((h & HUD_HP) != 0) {
        font_pens(hp < 30 ? 9 : 8, 0);
        number(28, HUD_Y1, hp, 3, 0);
    }
    if ((h & HUD_STATUS) != 0) {
        gfx_fill(gfx_at(66, HUD_Y1), 0, 14, 8);
        if (paused) {
            font_pens(9, 0);
            say(33, HUD_Y1, Str_SPause);
        } else if (waveState != 0) {
            font_pens(10, 0);
            say(33, HUD_Y1, Str_SGo);
        } else {
            font_pens(7, 0);
            say(33, HUD_Y1, Str_SNext);
            number(33 + length(Str_SNext), HUD_Y1, cdSec, 2, 1);
        }
    }
    if ((h & HUD_INFO) != 0) {
        gfx_fill(gfx_at(0, HUD_Y2), 0, 80, 8);
        v = cellmap[curR * COLS + curC];
        if ((v & 0x80) != 0) {          /* a defender: its name, and what selling it gives back */
            t = tType[v & 0x1F];
            font_pens(5, 0);
            say(0, HUD_Y2, Str_SName1 + t - 1);
            font_pens(8, 0);
            say(20, HUD_Y2, Str_SSell);
            number(20 + length(Str_SSell), HUD_Y2, TT(t, 7), 3, 0);
        } else {
            aff = funds >= TT(selType, 0);
            font_pens(aff ? 8 : 4, 0);
            say(0, HUD_Y2, Str_SInfo1 + selType - 1);
            f = syn_find(selType, curC, curR);   /* the neighbour bonus it would get here */
            if (f != 0 && (f < 17 || synCnt < SYN_MAX)) {
                font_pens(f >= 17 ? 10 : 9, 0);
                percent(36, HUD_Y2, f);
            }
        }
    }
}

/* ---- keys (handle_input) ---- */
char sel[9] = {KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9};

void toggle_pause()
{
    paused = !paused;
    if (paused)
        banner_show(Str_BPause, Str_BPause2);
    else {
        quitAsk = 0;
        banner_clear();
    }
    hud_set(HUD_STATUS);
}

void cursor()
{
    int dir = 0;
    if (on(KEY_UP) || on(KEY_JOY_UP) || on(KEY_Q)) dir |= 1;
    if (on(KEY_DOWN) || on(KEY_JOY_DOWN) || on(KEY_A)) dir |= 2;
    if (on(KEY_LEFT) || on(KEY_JOY_LEFT) || on(KEY_O)) dir |= 4;
    if (on(KEY_RIGHT) || on(KEY_JOY_RIGHT) || on(KEY_P)) dir |= 8;
    if (dir == 0) {
        rep = 0;
        return;
    }
    if (rep == 0)
        rep = 4;                        /* the first move at once, the next after four drawings, */
    else if (--rep != 0)                /* then one at every drawing */
        return;
    else
        rep = 1;
    if ((dir & 1) != 0 && curR > 0) curR--;
    if ((dir & 2) != 0 && curR < ROWS - 1) curR++;
    if ((dir & 4) != 0 && curC > 0) curC--;
    if ((dir & 8) != 0 && curC < COLS - 1) curC++;
    hud_set(HUD_INFO);
    sfx(Sfx_Move);
}

void input()
{
    int t;
    if (!anyKey) {                      /* most of the time: nothing to look at */
        rep = 0;
        return;
    }
    if (hit(KEY_L)) {
        lang ^= 1;
        draw_all();
    }
    if (hit(KEY_M))
        musicOn = !musicOn;
    if (hit(KEY_H))
        toggle_pause();
    if (hit(KEY_ESC)) {
        if (quitAsk) {
            quit = 1;
            return;
        }
        if (!paused)
            toggle_pause();
        quitAsk = 1;
        banner_show(Str_BQuit, Str_BPause2);
    }
    if (paused)
        return;
    cursor();
    for (t = 1; t <= 9; t++)
        if (hit(sel[t - 1]) && has(t)) {
            selType = t;
            hud_set(HUD_INFO);
        }
    if (fire_hit())
        try_build();
    if (hit(KEY_S) || hit(KEY_DEL))
        try_sell();
    if (hit(KEY_N))
        call_wave_now();
}

/* ---- the stage, from start to end (game_run, end_game): 0: ESC, back to the title ---- */
int game_run()
{
    unsigned then, now, d;
    int due = 0, half = 0, i, wait;
#ifdef RICH
    {                                   /* (for measuring: RICH defenders built on the first free cells) */
        int r, c, n = 0, oc = curC, orr = curR, os = selType;
        funds = 30000;
        seed = 0xA5F3;                  /* (the same wave every time) */
        for (r = 0; r < ROWS && n < RICH; r++)
            for (c = 0; c < COLS && n < RICH; c++) {
                curR = r;
                curC = c;
                selType = 1 + n % 3;
                if (can_build()) {
                    try_build();
                    n++;
                }
            }
        curC = oc;
        curR = orr;
        selType = os;
    }
#endif
    draw_all();
    sfx(Sfx_Wave);
    msg_show(STAGE_ID, Str_BCall);
    if (ann1 != 255) {                  /* a new defender, for five seconds */
        banner_show(ann1, ann2);
        banTimer = 125;
    }
    then = jif();
    while (gameOver == 0) {
        if (screen_check())
            draw_all();
        music();
        poll();
        input();
        if (quit) {
#ifdef RICH
            {
                char b[24];
                unsigned v[3];
                int fd = open("/tmp/rich.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644), k, n = 0, m;
                v[0] = nTicks;
                v[1] = nLoops;
                v[2] = jif() - tStart;
                for (k = 0; k < 3; k++) {
                    char d[6];
                    m = 0;
                    do {
                        d[m++] = '0' + v[k] % 10;
                        v[k] /= 10;
                    } while (v[k]);
                    while (m)
                        b[n++] = d[--m];
                    b[n++] = k < 2 ? ' ' : '\n';
                }
                write(fd, b, n);
                close(fd);
            }
#endif
            return 0;
        }
#ifdef RICH
        if (waveState != 0 && !nLoops)
            tStart = jif(), nTicks = 0;
        if (waveState != 0)
            nLoops++;
#endif
        now = jif();                    /* a tick every 2 frames (40 ms), three at most for a drawing */
        d = now - then;
        then = now;
        if (d > 20)                     /* (the user was on another console) */
            d = 2;
        frames += d;
        half += d;
        due += half >> 1;
        half &= 1;
        if (paused)
            due = 0;
        else {
            if (due > 3)
                due = 3;
            for (; due > 0 && gameOver == 0; due--)
                tick();
        }
        draw_hud();
        render();
    }
    for (i = 0; i < MAX_EN; i++)        /* the end: nothing on top of the banner */
        eType[i] = 0;
    for (i = 0; i < MAX_PR; i++)
        pType[i] = 0;
    for (i = 0; i < MAX_FX; i++)
        fType[i] = 0;
    banner_show(gameOver == 1 ? WIN_ID : LOSE_ID, Str_BSpace);
    sfx(Sfx_Wave);
    for (wait = 12; ; wait = wait > 0 ? wait - 1 : 0) {     /* about a second before fire counts */
        if (gfx_wait() == 1)
            draw_all();
        music();
        poll();
        draw_hud();
        render();
        if (fire_hit() && wait == 0)
            return 1;
    }
}

/* ======================================================================== the title (Title.cs) */
#define PAGES 6
#define HS_PAGE 5
#define PAGE_FRAMES 450
#define HS_N 8
#define ART_AT 2400
#define ART_PIECE 512
#define BIG_AT 2944
#define ART_LINES 8
char difLives[4] = {3, 2, 0, 4};        /* lives.asm: normal, hard, no retries, easy */
char hs[4 + HS_N * 5], line[80];
char tStrEn[64], tStrGr[64], raw[512], nameChars[64];
int nameN;
char *tStrData;                         /* (in tiles: the stage's are not there while the title is) */
Dat tdat;
char hsPath[80];
int page, hsNew = -1;

int home_dir(char *to)                  /* the caller's home, from /etc/passwd: 1 when found */
{
    char buf[64], c;
    int fd = open("/etc/passwd", O_RDONLY, 0), n, i, at = 0, len = 0;
    unsigned uid = getuid(), v = 0;
    char mine = 0;
    if (fd < 0)
        return 0;
    while ((n = read(fd, buf, 64)) > 0)
        for (i = 0; i < n; i++) {
            c = buf[i];
            if (c == ':' || c == '\n') {
                if (at == 2)
                    mine = v == uid;
                if (mine && at == 5) {
                    to[len] = 0;
                    close(fd);
                    return len > 0;
                }
                if (c == '\n') {
                    at = 0;
                    v = 0;
                    len = 0;
                    mine = 0;
                } else
                    at++;
            } else if (at == 2)
                v = v * 10 + (c - '0');
            else if (at == 5 && len < 60)
                to[len++] = c;
        }
    close(fd);
    return 0;
}

int hs_load()
{
    int fd = open(hsPath, O_RDONLY, 0), n;
    char b[4 + HS_N * 5 + 1];
    if (fd < 0)
        return 0;
    n = read(fd, b, sizeof(b));
    close(fd);
    if (n != 4 + HS_N * 5 || b[0] != 'V' || b[1] != 'R' || b[2] != 'V' || b[3] != '1')
        return 0;
    memcpy(hs, b, 4 + HS_N * 5);
    return 1;
}

void hs_write()
{
    int fd = open(hsPath, O_WRONLY | O_CREAT | O_TRUNC, 0x1A4);
    if (fd < 0)
        return;
    write(fd, hs, 4 + HS_N * 5);
    close(fd);
}

void title_init()
{
    Dat d;
    if (!home_dir(hsPath))
        strcpy(hsPath, "/tmp");
    strcat(hsPath, "/.vrouves");
    if (!hs_load()) {
        hs[0] = 'V'; hs[1] = 'R'; hs[2] = 'V'; hs[3] = '1';
        if (dat_open(&d, "title.dat")) {
            dat_read(&d, TitleSection_HiScores, hs + 4);
            close(d.fd);
        }
    }
}

int title_load()
{
    if (!dat_open(&tdat, "title.dat"))
        return 0;
    dat_read(&tdat, TitleSection_StringsEn, tStrEn);
    dat_read(&tdat, TitleSection_StringsGr, tStrGr);
    tStrData = tiles;
    dat_read(&tdat, TitleSection_StringData, tStrData);
    dat_read(&tdat, TitleSection_Raw, raw);
    nameN = dat_len(&tdat, TitleSection_NameChars);
    dat_read(&tdat, TitleSection_NameChars, nameChars);
    return 1;
}

void title_drop() { close(tdat.fd); }

char *ttext(int id)                     /* the title's own texts (T_*) in the language */
{
    char *tab = lang == 0 ? tStrEn : tStrGr;
    return tStrData + (tab[id * 2] | (tab[id * 2 + 1] << 8));
}

void tcentered(int y, int id)
{
    char *t = ttext(id);
    write_bytes((40 - line_len(t)) / 2, y, t);
}

char *raw_text(int k)                   /* a text of TITLE_RAW: English, Greek, one after the other */
{
    char *t = raw;
    int n;
    for (n = 2 * k + lang; n > 0; n--)
        t += line_len(t) + 1;
    return t;
}

void raw_centered(int y, int k)
{
    char *t = raw_text(k);
    write_bytes((40 - line_len(t)) / 2 & ~1, y, t);
}

/* text twice as wide and high (gfx.asm: text_big): written into memory as usual, then each pixel made
   two and each line two */
void big(int x, int y, int ink, char *t, int n)
{
    char *src = tiles + BIG_AT, *row = tiles + BIG_AT + n * 2 * 8, *o;
    int stride = n * 2, r, i, v;
    font_pens(ink, 0);
    font_render(src, stride, t, n);
    for (r = 0; r < 8; r++, src += stride, y += 2) {
        for (i = 0, o = row; i < stride; i++, o += 2) {
            v = src[i];
            o[0] = (v & 0xAA) | ((v & 0xAA) >> 1);
            o[1] = (v & 0x55) | ((v & 0x55) << 1);
        }
        gfx_blit(gfx_at(x, y), row, stride * 2, 1);
        gfx_blit(gfx_at(x, y + 1), row, stride * 2, 1);
    }
}

void difficulty_line()                  /* title_dif */
{
    fill(0, 27, 80, 8, 0);
    font_pens(7, 0);
    raw_centered(27, TRaw_Dif0 + difficulty);
}

void title_static()                     /* title_static */
{
    int at, n;
    char *t;
    fill(0, 0, 80, 40, 0);
    fill(0, 168, 80, 32, 0);
    fill(0, 37, 80, 2, 2);
    fill(0, 168, 80, 2, 2);
    t = text(Str_STitle, &at);
    n = line_len(t + at);
    big((80 - n * 4) / 2, 10, 8, t + at, n);
    font_pens(8, 0);
    tcentered(172, TStr_Start);
    font_pens(5, 0);
    centered(181, Str_SLanghint);
    font_pens(4, 0);
    tcentered(190, TStr_Credit);
    difficulty_line();
}

void sprite(int x, int y, int n)
{
    char *im = images;
    unsigned at = im[n * 4] | (im[n * 4 + 1] << 8);
    gfx_blitm(gfx_at(x, y), im + at, im[n * 4 + 2], im[n * 4 + 3]);
}

void cast(int ink, int hdr, char *sprites, int count, int txt, int y, int step)
{
    int k;
    font_pens(ink, 0);
    tcentered(43, hdr);
    for (k = 0; k < count; k++, y += step) {
        fill(3, y - 1, 6, 14, 1);       /* a patch of grass behind it */
        sprite(4, y, sprites[k]);
        font_pens(5, 0);
        write_bytes(5, y, ttext(txt + k));
    }
}

void art()                              /* title_art_draw: run-length coded lines */
{
    char *t = tiles, *p, *end, *r;
    int k = 0, y = 40, n;
    lseek(tdat.fd, dat_off(&tdat, TitleSection_Art));
    p = end = t + ART_AT;               /* what was read and not used yet: p .. end */
    for (;;) {
        if (end - p < 130) {            /* a whole line at hand (at most 83 bytes coded) */
            memmove(t + ART_AT, p, end - p);
            end -= p - (t + ART_AT);
            p = t + ART_AT;
            n = read(tdat.fd, end, ART_PIECE - (end - (t + ART_AT)));
            if (n > 0)
                end += n;
        }
        r = end == t + ART_AT ? 0 : gfx_unrle(p, end, t + BIG_AT + k * 80, 80);
        if (r == (char *)1)
            r = 0;
        if (r)
            k++;
        if (k == ART_LINES || !r && k > 0) {    /* eight lines on the screen at a time */
            gfx_blit(gfx_at(0, y), t + BIG_AT, 80, k);
            y += k;
            k = 0;
        }
        if (!r)
            return;
        p = r;
    }
}

unsigned hs_score(int k) { return hs[4 + k * 5 + 3] | (hs[4 + k * 5 + 4] << 8); }

void scores()                           /* hs_show */
{
    int k, y;
    font_pens(8, 0);
    raw_centered(43, TRaw_Hshdr);
    for (k = 0; k < HS_N; k++) {
        y = 58 + 13 * k;
        font_pens(k == hsNew ? 8 : 5, 0);
        number(11, y, k + 1, 1, 1);
        memcpy(line, hs + 4 + k * 5, 3);
        line[3] = 0xFF;
        write_bytes(15, y, line);
        number(22, y, hs_score(k), 5, 1);
    }
}

char defSpr[5] = {Spr_Cretan, Spr_Yiayia, Spr_Bride, Spr_Psssst, Spr_Cauldron};
char defSpr2[4] = {Spr_Baker, Spr_Lyra, Spr_Shepherd, Spr_Priest};
char eneSpr[3] = {Spr_DroneA, Spr_GuardA, Spr_TankVa};

void title_page()                       /* title_page */
{
    fill(0, 40, 80, 128, 0);
    switch (page) {
    case 0:
        art();
        font_pens(5, 0);
        write_bytes(12, 108, ttext(TStr_Ctrl));
        write_bytes(30, 108, ttext(TStr_Ctrl2));
        break;
    case 1:
        font_pens(5, 0);
        write_bytes(0, 46, ttext(TStr_Story));
        break;
    case 2:
        cast(8, TStr_Defhdr, defSpr, 5, TStr_Cast1, 54, 19);
        break;
    case 3:
        cast(8, TStr_Defhdr, defSpr2, 4, TStr_Cast6, 54, 19);
        break;
    case 4:
        cast(9, TStr_Enehdr, eneSpr, 3, TStr_Ene1, 58, 22);
        break;
    default:
        scores();
        break;
    }
}

void title_all()
{
    title_static();
    title_page();
}

int title_showing()
{
    unsigned start;
    set_pens();
    title_all();
    start = jif();
    for (;;) {
        if (gfx_wait() == 1)
            title_all();
        music();
        poll();
        if (hit(KEY_ESC))
            return 0;
        if (hit(KEY_L)) {
            lang ^= 1;
            title_all();
        }
        if (hit(KEY_D)) {
            difficulty = (difficulty + 1) & 3;
            difficulty_line();
        }
        if (hit(KEY_M))
            musicOn = !musicOn;
        if (fire_hit())
            return 1;
        if (hit(KEY_RIGHT) || hit(KEY_JOY_RIGHT) || jif() - start >= PAGE_FRAMES) {
            start = jif();
            page = (page + 1) % PAGES;
            title_page();
        }
    }
}

int title_show()                        /* the title until SPACE / fire (1) or ESC (0) */
{
    int play;
    if (!title_load())
        return 0;
    play = title_showing();
    title_drop();
    return play;
}

void name_entry(unsigned sc, int *idx)
{
    int k, pos = 0;
    fill(0, 40, 80, 128, 0);
    font_pens(8, 0);
    raw_centered(52, TRaw_Newhs);
    for (k = 4; k >= 0; k--, sc /= 10)
        line[k] = Glyph_Zero + sc % 10;
    big(30, 66, 8, line, 5);
    font_pens(5, 0);
    raw_centered(96, TRaw_Name);
    font_pens(7, 0);
    raw_centered(150, TRaw_Keys);
    while (pos < 3) {
        for (k = 0; k < 3; k++) {
            line[0] = nameChars[idx[k]];
            big((17 + 2 * k) * 2, 114, k == pos ? 8 : 5, line, 1);
        }
        for (;;) {
            if (gfx_wait() == 1) {
                title_static();
                fill(0, 40, 80, 128, 0);
            }
            music();
            poll();
            if (hit(KEY_UP) || hit(KEY_JOY_UP)) {
                idx[pos] = (idx[pos] + nameN - 1) % nameN;
                sfx(Sfx_Move);
                break;
            }
            if (hit(KEY_DOWN) || hit(KEY_JOY_DOWN)) {
                idx[pos] = (idx[pos] + 1) % nameN;
                sfx(Sfx_Move);
                break;
            }
            if ((hit(KEY_LEFT) || hit(KEY_JOY_LEFT)) && pos > 0) {
                pos--;
                break;
            }
            if (hit(KEY_RIGHT) || hit(KEY_JOY_RIGHT) || fire_hit()) {
                sfx(Sfx_Build);
                pos++;
                break;
            }
        }
    }
}

void title_scored(unsigned sc)          /* after a game: a place in the table? (hs_check ... hs_write) */
{
    int idx[3], place = 0, k;
    hsNew = -1;
    if (sc <= hs_score(HS_N - 1))
        return;
    if (!title_load())
        return;
    set_pens();
    title_static();
    idx[0] = idx[1] = idx[2] = 0;
    name_entry(sc, idx);
    while (place < HS_N && sc <= hs_score(place))
        place++;
    for (k = HS_N - 1; k > place; k--)
        memcpy(hs + 4 + k * 5, hs + 4 + (k - 1) * 5, 5);
    for (k = 0; k < 3; k++)
        hs[4 + place * 5 + k] = nameChars[idx[k]];
    hs[4 + place * 5 + 3] = sc;
    hs[4 + place * 5 + 4] = sc >> 8;
    hsNew = place;
    title_drop();
    hs_write();
    page = HS_PAGE;
}

void ending()                           /* all twenty stages won: the wedding feast, until SPACE / fire */
{
    int fd, i, y;
    for (;;) {
        fd = open(mkpath("ending.dat"), O_RDONLY, 0);
        if (fd < 0)
            return;
        if (read(fd, line, 29) != 29 || line[4] != 2) {
            close(fd);
            return;
        }
        for (i = 0; i < 16; i++)
            pens17[i] = line[13 + i];
        gfx_inks(pens17);
        for (y = 0; y < 200; y++) {
            if (read(fd, line, 80) != 80)
                break;
            gfx_blit(gfx_at(0, y), line, 80, 1);
        }
        close(fd);
        for (;;) {
            if (gfx_wait() == 1)
                break;                  /* the screen was away: drawn again */
            music();
            poll();
            if (fire_hit())
                return;
        }
    }
}

/* ======================================================================== the program */
int main(int argc, char **argv)
{
    unsigned top = 0, sc;
    int stage, on;
    dir = argc > 1 ? argv[1] : "/usr/share/vrouves";
    if (!res_load()) {
        printf("vrouves2: cannot read the game's data in %s (linpk install vrouves), or no memory\n", dir);
        return 1;
    }
    if (gfx_open(0) < 0) {
        puts("vrouves2: only the program in the foreground of the console on the screen can have it");
        return 1;
    }
    font_init();
    scene_init();
    set_pens();
    tt_init();
    title_init();
#ifdef HSTEST
    title_scored(9999);                 /* (lcc -D HSTEST, for the tests: as if a game had just scored 9999) */
#endif
    while (title_show()) {
        seed ^= jif() & 255;
        sc = 0;
        stage = 0;
        lives = difLives[difficulty];
        for (;;) {
            if (!game_init(stage, sc))
                break;
            on = game_run();
            if (!on) {                  /* ESC: the score counts all the same */
                sc = score;
                break;
            }
            if (gameOver == 2) {        /* lost: with a life left, the same stage again */
                if (lives > 0) {
                    lives--;
                    continue;           /* (with the score as it was when it began) */
                }
                break;
            }
            sc = score;                 /* won: the next stage, after the last the wedding */
            if (++stage == Stage_Count) {
                ending();
                break;
            }
        }
        if (sc > top)
            top = sc;
        title_scored(sc);
    }
    snd_close();
    gfx_close();
    printf("vrouves2: %u points at best\n", top);
    return 0;
}
