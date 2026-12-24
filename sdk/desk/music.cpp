// music.cpp - Music: songs for the AY's three channels, written in a window (plan item 201)
//
//      deskmusic [file.mus]
//
//      on the PC:   tools/lcc.py sdk/desk/music.cpp -o DESKMUS --pages 41
//
// A tracker: a song is a list of positions, each a pattern of 32 rows; a row has three cells, one a
// channel: the note, the instrument, the volume. The file, the instruments and what plays them are
// <music.h>'s, and the song is played from the very bytes that are edited: a change is heard as soon
// as the notes that are on their way have sounded (half a second).
//
// The whole window is one grid of 38 columns, since the desktop has six for all its programs: at the
// left the positions, in the middle 16 rows of the pattern, at the right the tempo, the octave, the
// instrument, what plays; under them a piano for the mouse. It is as wide as a desktop in Mode 0.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <desk.h>
#include <music.h>
#define U_BUF 512
#include "util.h"
#include "filedlg.h"

enum { COLS = 38, SEEN = 16, NPAT = 24, NPOS = 64 };
enum { C_ROW = 6, C_CH = 9, C_SIDE = 30, R_KEYS = 18 };
// the song as it is edited: the file's first 272 bytes, the positions, the patterns
char g_h[MUS_ORD], g_o[NPOS], g_p[NPAT * MUS_PAT];
char g_undo[MUS_PAT], g_clip[MUS_PAT];
int g_undone = -1;                      // the pattern that g_undo is of, -1: none
int g_clipped;                          // g_clip has: 0 nothing, 1 a channel (its first), 2 a pattern

int g_win, g_grid, g_st;
int g_pos, g_row, g_ch, g_sub;          // the cursor: position, row, channel, 0 note, 1 instrument, 2 volume
int g_top, g_otop;                      // the first row that shows, the first position
int g_oct = 4, g_step = 1, g_ins = 1, g_write = 1;
int g_plays;                            // 0 nothing, 1 the song, 2 the pattern
int g_prow = -1;                        // the row that is heard, if it shows
char g_one[1];                          // the order of a pattern played alone
int g_changed, g_quit, g_close;
char g_path[64];
int g_swin, g_sgrid, g_sname, g_stry, g_sprev, g_snext;         // the window of the sounds
int g_nwin, g_nfield, g_nok;            // the window of the name

const char *g_names = "C-C#D-D#E-F-F#G-G#A-A#B-";
const char *g_low = "zsxdcvgbhnjm,l.;/", *g_high = "q2w3er5t6y7ui9o0p";

// the instruments a new song has: a name, then <music.h>'s eight numbers
const char *g_sname0[15] = {"Lead", "Flute", "Pluck", "Bass", "Organ", "Minor", "Major", "Bell", "Kick",
    "Tom", "Snare", "Hat", "Crash", "Zap", "Siren"};
const char g_snum[15][8] = {
    {13, 1, 9, 0, 0, 0, 0, 0x22}, {12, 3, 14, 0, 0, 0, 0, 0x12}, {12, 0, 3, 0, 0, 0, 0, 2},
    {12, 0, 5, 0, 0, 0, 0, 2}, {10, 1, 0, 0, 0, 0, 0xC0, 1}, {10, 0, 5, 0, 0, 0, 0x37, 2},
    {10, 0, 5, 0, 0, 0, 0x47, 2}, {11, 0, 6, 0, 0, 0, 0xC0, 1}, {15, 0, 1, 12, 2, 48, 0, 2},
    {15, 0, 2, 20, 2, 12, 0, 2}, {13, 0, 1, 9 + 128, 0, 0, 0, 2}, {9, 0, 1, 2 + 128, 0, 0, 0, 2},
    {14, 0, 3, 16 + 128, 0, 0, 0, 2}, {14, 0, 2, 0, 0, 20, 0, 2}, {11, 2, 0, 0, 0, 0, 0, 0xA2}
};
void sound_shown();

void say(const char *s)
{
    ctl_text(g_win, g_st, s);
}

char *cell(int pos, int row, int ch)
{
    return g_p + g_o[pos] * MUS_PAT + row * 6 + ch * 2;
}

void two(char *t, int v)                // two digits
{
    t[0] = '0' + v / 10;
    t[1] = '0' + v % 10;
}

int hex(int v)
{
    return v < 10 ? '0' + v : 'A' + v - 10;
}

// ---- the grid ----------------------------------------------------------------------------------
char g_t[COLS + 2];

unsigned g_late;                        // rows that wait to be drawn, a bit each (while it plays: draw_rows)

void draw_row(int r)                    // a row of the pattern, if it shows
{
    if (r < g_top || r >= g_top + SEEN)
        return;
    g_late &= ~(1 << r - g_top);
    char *t = g_t, *c = cell(g_pos, r, 0);
    memset(t, r & 3 ? ' ' : '.', 23);
    two(t, r);
    t[2] = ' ';
    for (int ch = 0; ch < 3; ch++, c += 2) {
        char *q = t + 3 + ch * 7;
        q[6] = ' ';
        if (c[0] == MUS_OFF)
            memcpy(q, "===", 3);
        else if (c[0]) {
            memcpy(q, g_names + (c[0] - 1) % 12 * 2, 2);
            q[2] = '1' + (c[0] - 1) / 12;
        }
        if (c[0] || c[1])
            q[3] = ' ';
        if (c[1] & 15)
            q[4] = hex(c[1] & 15);
        if (c[1] >> 4)
            q[5] = hex(c[1] >> 4);
    }
    t[23] = 0;
    if (r == g_prow)
        for (int k = 0; k < 23; k++)
            t[k] |= 128;
    if (r == g_row) {                   // the cursor: the note, or one letter
        char *q = t + 3 + g_ch * 7 + (g_sub ? 3 + g_sub : 0);
        for (int k = g_sub ? 1 : 3; k > 0; k--)
            *q++ ^= 128;
    }
    grid_put(g_win, g_grid, 1 + r - g_top, C_ROW, t);
}

// All that show. The desktop takes half a second for them: while a song plays they are drawn two at a
// time, the one that is heard first (follow), and the queues are filled in between
void draw_rows()
{
    if (g_plays) {
        g_late = 0xFFFF;
        return;
    }
    for (int r = g_top; r < g_top + SEEN; r++)
        draw_row(r);
}

void draw_order(int k)                  // a position, if it shows
{
    char t[8];
    if (k < g_otop || k >= g_otop + SEEN)
        return;
    memcpy(t, "      ", 7);
    if (k < mus_npos) {
        two(t, k + 1);
        two(t + 3, g_o[k]);
        if (k == mus_loop)
            t[2] = ':';
        if (k == g_pos)
            for (int i = 0; i < 5; i++)
                t[i] |= 128;
    }
    grid_put(g_win, g_grid, 1 + k - g_otop, 0, t);
}

void draw_orders()
{
    if (g_pos < g_otop || g_pos >= g_otop + SEEN)
        g_otop = g_pos & ~(SEEN - 1);
    for (int k = g_otop; k < g_otop + SEEN; k++)
        draw_order(k);
}

void side(int r, const char *s, int inv)
{
    char t[12];
    int n = strlen(s);
    memset(t, ' ', 8);
    memcpy(t, s, n < 8 ? n : 8);
    t[8] = 0;
    if (inv)
        for (int k = 0; k < 7; k++)
            t[k] |= 128;
    grid_put(g_win, g_grid, r, C_SIDE, t);
}

void number(int r, int v)               // "- 12 +"
{
    char t[8];
    strcpy(t, "- 00 +");
    two(t + 2, v);
    side(r, t, 0);
}

enum { S_TEMPO = 1, S_OCT = 3, S_STEP = 5, S_INS = 7, S_NAME, S_SONG = 10, S_PATT, S_STOP, S_WRITE = 14, S_PNUM = 16 };

const char *ins_name(int k)             // of instrument k (1-15), in u_buf
{
    memcpy(u_buf, g_h + MUS_INS + (k - 1) * MI_SIZE, 8);
    u_buf[8] = 0;
    return u_buf;
}

void draw_side(int r)
{
    if (r == S_TEMPO) number(r, mus_tempo);
    else if (r == S_OCT) number(r, g_oct);
    else if (r == S_STEP) number(r, g_step);
    else if (r == S_INS) number(r, g_ins);
    else if (r == S_NAME) side(r, ins_name(g_ins), 0);
    else if (r == S_SONG) side(r, "> Song", g_plays == 1);
    else if (r == S_PATT) side(r, "> Patt.", g_plays == 2);
    else if (r == S_STOP) side(r, "Stop", 0);
    else if (r == S_WRITE) side(r, g_write ? "Write" : "Try", g_write);
    else if (r == S_PNUM) number(r, g_o[g_pos]);
}

void draw_piano()                       // two octaves: a white key is two cells, a black one the cell over its right edge
{
    char b[40], w[40];
    memset(b, ' ', 30);
    for (int k = 0; k < 15; k++) {
        w[k * 2] = "CDEFGAB"[k % 7];
        w[k * 2 + 1] = '|';
        if (k < 14 && k % 7 != 2 && k % 7 != 6)
            b[k * 2 + 1] = ' ' | 128;
    }
    b[30] = w[30] = 0;
    grid_put(g_win, g_grid, R_KEYS, 0, b);
    grid_put(g_win, g_grid, R_KEYS + 1, 0, w);
}

void draw_all()
{
    grid_put(g_win, g_grid, 0, 0, "Song  Rw A      B      C");
    side(0, "Tempo", 0);
    side(2, "Octave", 0);
    side(4, "Step", 0);
    side(6, "Sound", 0);
    side(15, "Pattern", 0);
    for (int r = 1; r < 17; r++)
        if (r != 2 && r != 4 && r != 6 && r != 15)
            draw_side(r);
    draw_orders();
    draw_rows();
    draw_piano();
}

// ---- the cursor --------------------------------------------------------------------------------
void to_row(int r)                      // the cursor on that row of this position
{
    int old = g_row;
    g_row = r;
    if (r < g_top || r >= g_top + SEEN) {
        g_top = r & SEEN;
        draw_rows();
    } else {
        draw_row(old);
        if (old != r)
            draw_row(r);
    }
}

void to_pos(int k)                      // another position of the song
{
    if (k < 0 || k >= mus_npos || k == g_pos)
        return;
    int old = g_pos, same = g_o[old] == g_o[k];
    g_pos = k;
    if (k < g_otop || k >= g_otop + SEEN)
        draw_orders();
    else {
        draw_order(old);
        draw_order(k);
    }
    draw_side(S_PNUM);
    if (!same)
        draw_rows();
}

// ---- playing -----------------------------------------------------------------------------------
void as_song()                          // <music.h> plays the song that is edited
{
    mus_ins = g_h + MUS_INS;
    mus_ord = g_o;
    mus_pat = g_p;
    mus_npos = g_h[5];
    mus_loop = g_h[6];
    mus_tempo = g_h[4];
}

int free_sound()                        // the sound is this program's, or can be
{
    char n[6];
    snd_note(n, 0, 0, 0, 0, 1, 0);
    if (snd_play(0, n, 1) >= 0)
        return 1;
    say("Another program has the sound");
    return 0;
}

void stop()
{
    int old = g_prow, was = g_plays;
    if (!was)
        return;
    g_plays = 0;
    g_prow = -1;
    mus_stop();
    snd_close();                        // (another program may have it)
    as_song();
    if (g_late)
        draw_rows();
    draw_row(old);
    draw_side(was == 1 ? S_SONG : S_PATT);
}

void play(int what, int pos, int row)   // 1 the song from there, 2 the pattern of this position
{
    stop();
    if (!free_sound())
        return;
    as_song();
    if (what == 2) {
        g_one[0] = g_o[g_pos];
        mus_ord = g_one;
        mus_npos = 1;
        mus_loop = pos = 0;
    }
    g_plays = what;
    mus_start(pos, row);
    draw_side(what == 1 ? S_SONG : S_PATT);
}

void follow()                           // the row that is heard
{
    int w = mus_where(), old = g_prow, row = w & 255, n = 2;
    if (row == old && (g_plays == 2 || w >> 8 == g_pos)) {
        for (int k = 0; k < SEEN && g_late && n; k++)
            if (g_late >> k & 1) {
                draw_row(g_top + k);
                n--;
            }
        return;
    }
    g_prow = row;
    if (g_plays == 1 && w >> 8 != g_pos) {
        g_top = row & SEEN;
        to_pos(w >> 8);                 // (it draws the rows, unless the pattern is the same)
        draw_rows();
        draw_row(row);
    } else if (row < g_top || row >= g_top + SEEN) {
        g_top = row & SEEN;
        draw_rows();
        draw_row(row);
    } else {
        draw_row(old);
        draw_row(row);
    }
}

void try_note(int note)                 // it sounds, on the cursor's channel
{
    if (g_plays || !free_sound())
        return;
    as_song();
    mus_note(g_ch, note, g_ins, 0, 40);
}

// ---- changes -----------------------------------------------------------------------------------
void touch()                            // this position's pattern is about to change: as it is, for Undo
{
    g_undone = g_o[g_pos];
    memcpy(g_undo, g_p + g_undone * MUS_PAT, MUS_PAT);
    g_changed = 1;
}

void undo()
{
    if (g_undone < 0) {
        say("Nothing to undo");
        return;
    }
    char *p = g_p + g_undone * MUS_PAT;
    for (int k = 0; k < MUS_PAT; k++) {
        int v = p[k];
        p[k] = g_undo[k];
        g_undo[k] = v;
    }
    g_changed = 1;
    draw_rows();
}

void forward()                          // the cursor goes on by the step
{
    if (g_plays)
        draw_row(g_row);
    else
        to_row((g_row + g_step) & (MUS_ROWS - 1));
}

void enter(int note)                    // a note, at the cursor: written, or only heard
{
    if (note < 1 || note > 96)
        return;
    try_note(note);
    if (!g_write)
        return;
    touch();
    char *c = cell(g_pos, g_row, g_ch);
    c[0] = note;
    c[1] = c[1] & 0xF0 | g_ins;
    forward();
}

void set_ins(int k)
{
    g_ins = k < 1 ? 15 : k > 15 ? 1 : k;
    draw_side(S_INS);
    draw_side(S_NAME);
    sound_shown();
}

void channel(int what)                  // 0 copied, 1 pasted, 2 cleared, 3 higher, 4 lower
{
    if (what == 1 && g_clipped != 1) {
        say(g_clipped ? "A whole pattern is copied" : "Nothing is copied");
        return;
    }
    if (what)
        touch();
    char *c = cell(g_pos, 0, g_ch), *q = g_clip;
    for (int r = 0; r < MUS_ROWS; r++, c += 6, q += 2)
        if (!what) {
            q[0] = c[0];
            q[1] = c[1];
        } else if (what == 1) {
            c[0] = q[0];
            c[1] = q[1];
        } else if (what == 2)
            c[0] = c[1] = 0;
        else if (c[0] && c[0] != MUS_OFF && (what == 3 ? c[0] < 96 : c[0] > 1))
            c[0] += what == 3 ? 1 : -1;
    if (what)
        draw_rows();
    else {
        g_clipped = 1;
        say("The channel is copied");
    }
}

void pattern(int what)                  // 0 copied, 1 pasted
{
    if (!what) {
        memcpy(g_clip, cell(g_pos, 0, 0), MUS_PAT);
        g_clipped = 2;
        say("The pattern is copied");
    } else if (g_clipped != 2)
        say(g_clipped ? "A channel is copied" : "Nothing is copied");
    else {
        touch();
        memcpy(cell(g_pos, 0, 0), g_clip, MUS_PAT);
        draw_rows();
    }
}

int patterns()                          // so many are used: by a position, or not empty
{
    int n = 0;
    for (int k = 0; k < g_h[5]; k++)
        if (g_o[k] >= n)
            n = g_o[k] + 1;
    for (int k = NPAT - 1; k >= n; k--)
        if (memrun(g_p + k * MUS_PAT, MUS_PAT, 0, 0) != MUS_PAT)
            n = k + 1;
    return n;
}

void order(int what)                    // 0 a position more, after this one; 1 this one gone; 2 a new pattern in it
{
    int n = g_h[5];
    if (g_plays == 1)
        stop();
    if (what == 0) {
        if (n == NPOS) {
            say("64 positions at most");
            return;
        }
        for (int k = n; k > g_pos; k--)
            g_o[k] = g_o[k - 1];
        g_h[5]++;
        if (g_h[6] < n && g_h[6] > g_pos)
            g_h[6]++;
    } else if (what == 1) {
        if (n == 1) {
            say("A song has one position at least");
            return;
        }
        for (int k = g_pos; k < n - 1; k++)
            g_o[k] = g_o[k + 1];
        g_h[5]--;
        if (g_h[6] < n && g_h[6] > g_pos)
            g_h[6]--;
        if (g_h[6] == n - 1)
            g_h[6]--;
        if (g_pos == n - 1)
            g_pos--;
    } else {
        int k = patterns();
        if (k >= NPAT) {
            say("24 patterns at most");
            return;
        }
        g_o[g_pos] = k;
    }
    g_changed = 1;
    if (g_plays != 2)
        as_song();
    else {                              // (the pattern that plays is played on)
        mus_npos = g_h[5];
        mus_loop = g_h[6];
    }
    draw_orders();
    draw_side(S_PNUM);
    if (what)
        draw_rows();
    else
        to_pos(g_pos + 1);
    if (g_plays == 2) {
        mus_npos = 1;
        mus_loop = 0;
    }
}

void set_loop(int k)                    // the song goes on from this position after its end; 255: it ends
{
    int old = mus_loop;
    g_h[6] = k;
    if (g_plays != 2)
        mus_loop = k;
    g_changed = 1;
    if (old < NPOS)
        draw_order(old);
    if (k < NPOS)
        draw_order(k);
    say(k < NPOS ? "After the end it goes on from here" : "The song ends");
}

void side_click(int r, int col)
{
    int d = col < 2 ? -1 : col > 4 ? 1 : 0, v;
    if (r == S_TEMPO) {
        v = g_h[4] + d;
        if (d && v > 0 && v < 32) {
            g_h[4] = v;
            g_changed = 1;
            if (g_plays) {              // (what is sent was counted in the old one)
                int what = g_plays, w = mus_where();
                play(what, w >> 8, w & 255);
            }
            mus_tempo = v;
            draw_side(r);
        }
    } else if (r == S_OCT && g_oct + d > 0 && g_oct + d < 8) {
        g_oct += d;
        draw_side(r);
    } else if (r == S_STEP && g_step + d >= 0 && g_step + d < 17) {
        g_step += d;
        draw_side(r);
    } else if (r == S_INS && d)
        set_ins(g_ins + d);
    else if (r == S_SONG)
        play(1, 0, 0);
    else if (r == S_PATT)
        play(2, 0, 0);
    else if (r == S_STOP)
        stop();
    else if (r == S_WRITE) {
        g_write = !g_write;
        draw_side(r);
        say(g_write ? "Notes are written" : "Notes are only heard");
    } else if (r == S_PNUM && d) {
        v = g_o[g_pos] + d;
        if (v >= 0 && v < NPAT) {
            g_o[g_pos] = v;
            g_changed = 1;
            draw_side(r);
            draw_order(g_pos);
            draw_rows();
        }
    }
}

// ---- the window of the sounds ------------------------------------------------------------------
enum { NPAR = 11 };
const char *g_par[NPAR] = {"Volume", "Attack", "Fade", "Noise", "Noise for", "Tone", "Slide", "Vibrato",
                           "Chord +", "Chord ++", "Chord speed"};
const char g_max[NPAR] = {15, 7, 15, 31, 50, 1, 127, 15, 15, 15, 15};

int par(int k, int set, int v)          // a number of the sound that is chosen; set: it is v from now on
{
    char *i = g_h + MUS_INS + (g_ins - 1) * MI_SIZE;
    char at = k < 3 ? MI_VOL + k : k == 3 || k == 5 ? MI_NOISE : k == 4 ? MI_HIT : k == 6 ? MI_SLIDE : k < 8 || k == 10 ? MI_ETC : MI_ARP;
    int b = i[at];
    if (k == 6) {
        if (set) i[at] = v;
        return (b ^ 128) - 128;
    }
    int mask = k == 3 ? 31 : k == 5 ? 128 : k == 7 || k == 8 ? 0xF0 : k > 8 ? 15 : 255, up = mask == 128 ? 7 : mask == 0xF0 ? 4 : 0;
    if (k == 5) {                       // (the bit says that there is no tone)
        if (set) i[at] = b & 127 | (v ? 0 : 128);
        return !(b & 128);
    }
    if (set)
        i[at] = b & ~mask | v << up;
    return (b & mask) >> up;
}

void draw_par(int k)
{
    char t[28];
    int v = par(k, 0, 0);
    memset(t, ' ', 23);
    memcpy(t, g_par[k], strlen(g_par[k]));
    t[13] = '-';
    t[21] = '+';
    t[23] = 0;
    char n[8];
    if (k == 5)
        strcpy(n, v ? "yes" : "no");
    else if (k == 4 && !v)
        strcpy(n, "all");
    else if (k == 2 && !v)
        strcpy(n, "none");
    else
        itoa(v, n);
    memcpy(t + 15, n, strlen(n));
    grid_put(g_swin, g_sgrid, k, 0, t);
}

void sound_shown()                      // the window has the sound that is chosen now
{
    char t[20];
    if (!g_swin)
        return;
    strcpy(t, "Sound ");
    u_num(t, g_ins);
    win_title(g_swin, t);
    ctl_text(g_swin, g_sname, ins_name(g_ins));
    for (int k = 0; k < NPAR; k++)
        draw_par(k);
}

void sounds()
{
    if (g_swin)
        return;
    int w = win_new("Sound", 200, 20, 28, 124);
    if (w < 0)
        return;
    g_swin = w;
    desk_nctl[w] = 0;
    g_sprev = ctl_button(w, 1, 3, 4, "<");
    g_snext = ctl_button(w, 6, 3, 4, ">");
    g_sname = ctl_field(w, 12, 3, 14, "");
    g_sgrid = ctl_grid(w, 2, 20, 23, NPAR);
    g_stry = ctl_button(w, 1, 106, 10, "Try it");
    ctl_label(w, 12, 109, "RETURN: name");
    sound_shown();
    win_show(w);
}

void sound_click(int row, int col)
{
    int v = par(row, 0, 0), m = g_max[row], d = col < 15 ? -1 : col > 19 ? 1 : 0;
    if (row >= NPAR || col < 12 || !d && row != 5)
        return;
    if (row == 5)
        v = !v;
    else {
        if (row == 6) {                 // (the slide: by one near nothing, by more further on)
            int a = v < 0 ? -v : v;
            d *= a < 8 ? 1 : a < 24 ? 4 : 8;
        }
        v += d;
        if (v > m) v = m;
        if (v < (row == 6 ? -127 : !row || row == 10 ? 1 : 0))
            v = row == 6 ? -127 : !row || row == 10 ? 1 : 0;
    }
    par(row, 1, v);
    g_changed = 1;
    draw_par(row);
    try_note((g_oct - 1) * 12 + 1);
}

void close_sounds()
{
    win_close(g_swin);
    g_swin = 0;
}

// ---- the window of the name --------------------------------------------------------------------
void name()
{
    if (g_nwin)
        return;
    int w = win_new("Name of the song", 60, 60, 34, 34);
    if (w < 0)
        return;
    g_nwin = w;
    desk_nctl[w] = 0;
    g_h[31] = 0;
    g_nfield = ctl_field(w, 2, 5, 30, g_h + 8);
    ctl_label(w, 2, 22, "RETURN: this is its name");
    win_show(w);
}

// ---- questions ---------------------------------------------------------------------------------
int ask(const char *l1, const char *b1, const char *b2, const char *b3) // which button (1-3), 0: closed
{
    int w = win_new("Not saved", 40, 60, 36, 34), b[3], r = -1;
    if (w < 0)
        return 0;
    desk_nctl[w] = 0;
    ctl_label(w, 2, 5, l1);
    int n1 = strlen(b1) + 2, n2 = strlen(b2) + 2, n3 = strlen(b3) + 2;
    b[0] = ctl_button(w, 2, 18, n1, b1);
    b[1] = ctl_button(w, 3 + n1, 18, n2, b2);
    b[2] = ctl_button(w, 34 - n3, 18, n3, b3);
    win_show(w);
    struct DeskEvent e;
    while (r < 0) {
        if (desk_event(&e, -1) <= 0) {
            g_quit = 1;
            return 0;
        }
        if (e.win != w) {
            if (e.kind == EV_CLOSE && e.win == g_win)
                g_close = 1;
        } else if (e.kind == EV_CLOSE)
            r = 0;
        else if (e.kind == EV_CLICK)
            for (int k = 0; k < 3; k++)
                if (e.ctl == b[k])
                    r = k + 1;
    }
    win_close(w);
    return r;
}

// ---- files -------------------------------------------------------------------------------------
void fresh()                            // an empty song, with the sounds of g_snum
{
    memset(g_h, 0, MUS_ORD);
    memset(g_p, 0, NPAT * MUS_PAT);
    memcpy(g_h, "LMU1", 4);
    g_h[4] = 6;
    g_h[5] = g_h[7] = 1;
    g_o[0] = 0;
    for (int k = 0; k < 15; k++) {
        char *i = g_h + MUS_INS + k * MI_SIZE;
        memcpy(i, g_sname0[k], strlen(g_sname0[k]));
        memcpy(i + MI_VOL, g_snum[k], 8);
    }
    g_path[0] = 0;
}

void ready()                            // another song is there: from its beginning
{
    as_song();
    g_pos = g_row = g_ch = g_sub = g_top = g_otop = 0;
    g_undone = -1;
    g_changed = 0;
}

int load(const char *path)              // 0, or -1: the song that was there stays
{
    char h[8];
    int fd = open(path, O_RDONLY, 0);
    if (fd < 0 || read(fd, h, 8) != 8 || memcmp(h, "LMU1", 4) || !h[4] || !h[5] || h[5] > NPOS) {
        if (fd >= 0)
            close(fd);
        say(fd < 0 ? "Cannot read the file" : "That is no song (.mus)");
        return -1;
    }
    if (h[7] > NPAT) {
        close(fd);
        say("It has more than 24 patterns");
        return -1;
    }
    fresh();
    lseek(fd, 0);
    read(fd, g_h, MUS_ORD);
    read(fd, g_o, h[5]);
    int n = h[7] * MUS_PAT;
    for (int at = 0, k; at < n && (k = read(fd, g_p + at, n - at)) > 0; at += k)
        ;
    close(fd);
    for (int k = 0; k < h[5]; k++)
        if (g_o[k] >= NPAT)
            g_o[k] = 0;
    strcpy(g_path, path);
    ready();
    return 0;
}

int put_file(const char *path)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644), n = patterns();
    if (fd < 0)
        return -1;
    g_h[7] = n;
    int bad = write(fd, g_h, MUS_ORD) != MUS_ORD || write(fd, g_o, g_h[5]) != g_h[5]
              || write(fd, g_p, n * MUS_PAT) != n * MUS_PAT;
    if (close(fd) < 0)
        bad = 1;
    return bad ? -1 : 0;
}

int dialog(int sv, const char *ext, char *p)
{
    stop();
    int r = u_dialog(sv, ext, p);
    if (r < 0)
        say("No file dialog: /usr/bin/deskopen");
    return r > 0;
}

int save(int as)                        // 1: it is saved
{
    char p[64];
    strcpy(p, g_path);
    if ((as || !p[0]) && !dialog(1, "mus", p))
        return 0;
    if (put_file(p) < 0) {
        say("Cannot write the file");
        return 0;
    }
    strcpy(g_path, p);
    u_title(g_win, "Music", p);
    g_changed = 0;
    say("Saved");
    return 1;
}

int lose()                              // the song may go: saved, or the user says so
{
    if (!g_changed)
        return 1;
    int r = ask("The song is not saved.", "Save", "Don't save", "Cancel");
    return r == 2 || (r == 1 && save(0));
}

// ---- for programs ------------------------------------------------------------------------------
int x_fd, x_n, x_bad;                   // the file being written, what waits in u_buf
int x_col;                              // so many numbers are on the line
int x_c;                                // 1: C's text (a comma after every number), 0: the bytes themselves
unsigned x_count;                       // so many of them
void flush()
{
    x_bad |= write(x_fd, u_buf, x_n) != x_n;
    x_n = 0;
}

void out(const char *s)
{
    int n = strlen(s);
    if (x_n + n > U_BUF - 8)
        flush();
    memcpy(u_buf + x_n, s, n);
    x_n += n;
}

void byte(int v)
{
    char t[8];
    x_count++;
    if (!x_c) {
        if (x_n >= U_BUF - 8)
            flush();
        u_buf[x_n++] = v;
        return;
    }
    if (!x_col)
        out("    ");
    itoa(v, t);
    out(t);
    out(",");
    if (++x_col == 18) {
        out("\n");
        x_col = 0;
    }
}

// The song for SuperBASIC's music: a stream of bytes a voice (its help, Sound and music). What an
// instrument does is written out, piece by piece as mus_piece gives it, with a frame for a step; a
// fade is one of its seven envelopes: env n, 0, 15 times the frames of a step, 0, 0.
// The bytes are a file of their own (NAME.sbm), which the program has with incbin: as numbers in its
// text each would take five, and it has 12,840.
struct MusVoice x_v;
char x_fade[8];                         // the envelopes: their fades
int x_env;

int env_of(int fade)
{
    int best = 0, k;
    if (!fade)
        return 0;
    for (k = 1; k <= x_env; k++) {
        if (x_fade[k] == fade)
            return k;
        if (!best || abs(x_fade[k] - fade) < abs(x_fade[best] - fade))
            best = k;
    }
    if (x_env == 7)                     // (no more: the one that is nearest)
        return best;
    x_fade[++x_env] = fade;
    return x_env;
}

int nearest(int per)                    // the note, 1 to 96, whose period is nearest
{
    int k = 1;
    while (k < 96 && (mus_per[k % 12] >> k / 12) >= per)    // (note k + 1 is not above it yet)
        k++;
    if (k > 1) {
        int up = mus_per[(k - 1) % 12] >> (k - 1) / 12, down = mus_per[(k - 2) % 12] >> (k - 2) / 12;
        if (down - per < per - up)
            k--;
    }
    return k;
}

void voice(int ch, int writes)          // 0: only which envelopes it needs
{
    char n[6];
    int vol = -1, env = 0, noise = 0, slide = 0;
    memset((char *)&x_v, 0, sizeof x_v);
    x_v.ins = mus_ins;
    if (writes) {
        byte(0xA3);
        byte(1);
    }
    while (mus_cells(&x_v, ch))
        while (x_v.left) {
            int age = x_v.age, len = mus_piece(&x_v, n), v = n[3] & 15, e = env_of(n[3] >> 4);
            int z = n[2] ? n[2] | (mus_half ? 0 : 128) : 0;
            x_v.left -= len;
            x_v.age += len;
            if (!writes)
                continue;
            if (v) {
                if (v != vol) byte(0x80 + v);
                if (e != env) byte(0x90 + e);
                if (z != noise) {
                    byte(0xA0);
                    byte(z);
                }
                if (n[5] != slide) {
                    byte(0xA2);
                    byte(n[5]);
                    byte(n[5] & 128 ? 255 : 0);
                }
                vol = v;
                env = e;
                noise = z;
                slide = n[5];
            }
            // (a slide's next piece: a note that begins where the slide has come to, as near as there is one)
            byte(!v ? 0 : !mus_half ? 1 : n[5] && age ? nearest(n[0] | n[1] << 8) : mus_half);
            byte(len);
        }
}

int x_new(const char *p)                // a file to write: 0, or -1
{
    x_fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    x_n = x_col = 0;
    return x_fd < 0 ? -1 : 0;
}

void x_end()
{
    flush();
    if (close(x_fd) < 0)
        x_bad = 1;
}

int x_text(const char *p)               // for C++: a table, as its file has it
{
    int n = patterns() * MUS_PAT, o = g_h[5];
    if (x_new(p) < 0)
        return -1;
    g_h[7] = patterns();
    out("/* a song for <music.h>, made by Music */\nconst char tune[] = {\n");
    for (int k = 0; k < MUS_ORD; k++)
        byte(g_h[k]);
    for (int k = 0; k < o; k++)
        byte(g_o[k]);
    for (int k = 0; k < n; k++)
        byte(g_p[k]);
    out("0\n};\n");
    x_end();
    return 0;
}

int x_basic(char *p)                    // for SuperBASIC: the bytes, and a program that plays them
{
    char t[8];
    unsigned at[3];
    int n = strlen(p);
    if (n < 4 || n > 58 || strcmp(p + n - 3, ".sb"))
        return -1;
    strcat(p, "m");
    if (x_new(p) < 0)
        return -1;
    mus_loop = 255;                     // (each voice once through the song)
    x_env = 0;
    for (int ch = 0; ch < 3; ch++)
        voice(ch, 0);
    for (int ch = 0; ch < 3; ch++) {
        at[ch] = x_count;
        voice(ch, 1);
        byte(g_h[6] < g_h[5] ? 0xFE : 0xFF);
    }
    as_song();
    x_end();
    p[n] = 0;
    if (x_new(p) < 0)
        return -1;
    out("' a song, made by Music\n");
    for (int k = 1; k <= x_env; k++) {
        out("env ");
        itoa(k, t);
        out(t);
        out(", 0, ");
        itoa(x_fade[k] * 15, t);
        out(t);
        out(", 0, 0\n");
    }
    out("music @tune\nprint \"A key ends.\"\n:again\n  frame\n  if inkey$ = \"\" then goto again\nmusic 0\nend\n");
    out(":notes incbin \"");
    out(p);
    out("m\"\n:tune words @notes, @notes + ");
    itoa((int)at[1], t);
    out(t);
    out(", @notes + ");
    itoa((int)at[2], t);
    out(t);
    out("\n");
    x_end();
    return 0;
}

int export_song(int c)                  // 1: for C++, 0: for SuperBASIC
{
    char p[64];
    strcpy(p, g_path);
    char *q = p + strlen(p);
    while (q > p && *q != '.' && *q != '/')
        q--;
    if (*q == '.')
        strcpy(q, c ? ".h" : ".sb");
    if (!dialog(1, c ? "h" : "sb", p))
        return 0;
    desk_busy(1);
    x_bad = 0;
    x_count = 0;
    x_c = c;
    as_song();
    if ((c ? x_text(p) : x_basic(p)) < 0)
        x_bad = 1;
    desk_busy(0);
    say(x_bad ? "Cannot write the file" : c ? "Written: #include it"
        : x_count > 12000 ? "Written, but too long for sb" : "Written: sb plays it");
    return !x_bad;
}

void background()                       // play goes on with it when this program has ended, too
{
    stop();
    if (put_file("/tmp/.music.mus") < 0) {
        say("No room in /tmp");
        return;
    }
    desk_run("!/usr/bin/play -q -r /tmp/.music.mus");
    say("It plays in the background");
}

// ---- what comes from the desktop ---------------------------------------------------------------
void menu(int m, int k)
{
    if (m == 0) {                       // File
        if (k == 0 || k == 1) {
            char p[64];
            strcpy(p, g_path);
            if (!lose() || (k && (!dialog(0, "mus", p) || load(p) < 0)))
                return;
            stop();
            if (!k) {
                fresh();
                ready();
            }
            u_title(g_win, "Music", g_path);
            draw_all();
            sound_shown();
            say(k ? "Opened" : "A new song");
        } else if (k == 2 || k == 3)
            save(k == 3);
        else if (k == 4 || k == 5)
            export_song(k == 5);
        else
            g_close = 1;
    } else if (m == 1) {                // Edit
        if (k == 0)
            undo();
        else if (k < 4)
            channel(k - 1);
        else if (k < 6)
            pattern(k - 4);
        else
            channel(k - 3);
    } else if (m == 2) {                // Play
        if (k == 0)
            play(1, 0, 0);
        else if (k == 1)
            play(1, g_pos, g_row);
        else if (k == 2)
            play(2, 0, 0);
        else if (k == 3)
            stop();
        else if (k == 4)
            background();
        else {
            desk_run("!/usr/bin/play -s");
            say("The music in the background ends");
        }
    } else if (k < 3)                   // Song
        order(k);
    else if (k == 3)
        set_loop(g_pos);
    else if (k == 4)
        set_loop(255);
    else if (k == 5)
        name();
    else
        sounds();
}

void arrow(int c, int shift)
{
    if (c == 'A')
        to_row((g_row + (shift ? MUS_ROWS - SEEN : MUS_ROWS - 1)) & (MUS_ROWS - 1));
    else if (c == 'B')
        to_row((g_row + (shift ? SEEN : 1)) & (MUS_ROWS - 1));
    else {                              // left, right: a note, an instrument, a volume; with SHIFT a channel
        int at = g_ch * 3 + g_sub;
        if (shift)
            at = (g_ch + (c == 'C' ? 1 : 2)) % 3 * 3;
        else
            at = (at + (c == 'C' ? 1 : 8)) % 9;
        g_ch = at / 3;
        g_sub = at % 3;
        draw_row(g_row);
    }
}

void key(int c)
{
    const char *p;
    if (c == ' ') {                     // the pattern, or silence
        if (g_plays)
            stop();
        else
            play(2, 0, 0);
    } else if (c == 13) {
        if (g_plays)
            stop();
        else
            play(1, g_pos, 0);
    } else if (c == 9) {
        arrow('C', 1);
    } else if (c == 26)
        undo();
    else if (c == 3 || c == 22)
        channel(c == 22);
    else if (c == 19)
        save(0);
    else if (c == 23)
        side_click(S_WRITE, 0);
    else if (c == '+' || c == '-')
        to_pos(g_pos + (c == '+' ? 1 : -1));
    else if (c == '[' || c == ']')
        set_ins(g_ins + (c == ']' ? 1 : -1));
    else if (c == '<' || c == '>')
        side_click(S_OCT, c == '>' ? 5 : 0);
    else if (c == 8 || c == 127 || c == 16) {   // DEL: the note with all it has, or this number
        touch();
        char *q = cell(g_pos, g_row, g_ch);
        if (!g_sub)
            q[0] = q[1] = 0;
        else
            q[1] &= g_sub == 1 ? 0xF0 : 15;
        forward();
    } else if (g_sub) {                 // the instrument, or the volume
        c |= 32;
        int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0)
            return;
        touch();
        char *q = cell(g_pos, g_row, g_ch);
        q[1] = g_sub == 1 ? q[1] & 0xF0 | v : q[1] & 15 | v << 4;
        if (g_sub == 1 && v)
            set_ins(v);
        forward();
    } else if (c == '1') {
        touch();
        char *q = cell(g_pos, g_row, g_ch);
        q[0] = MUS_OFF;
        q[1] = 0;
        forward();
    } else {
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if ((p = strchr(g_low, c)) != 0)
            enter((g_oct - 1) * 12 + 1 + (p - g_low));
        else if ((p = strchr(g_high, c)) != 0)
            enter(g_oct * 12 + 1 + (p - g_high));
    }
}

const char g_white[7] = {0, 2, 4, 5, 7, 9, 11};

void click(int row, int col)
{
    if (row >= R_KEYS) {                // the piano: the upper row has the black keys
        if (col >= 30)
            return;
        int k = col >> 1, n = g_white[k % 7] + k / 7 * 12;
        if (row == R_KEYS && col & 1 && k % 7 != 2 && k % 7 != 6 && k < 14)
            n++;
        enter((g_oct - 1) * 12 + 1 + n);
    } else if (col >= C_SIDE)
        if (row == S_NAME)
            sounds();
        else
            side_click(row, col - C_SIDE);
    else if (!row || row > SEEN)
        ;
    else if (col < 5) {
        if (g_otop + row - 1 < g_h[5])
            to_pos(g_otop + row - 1);
    } else if (col >= C_CH) {
        int c = (col - C_CH) % 7;
        g_ch = (col - C_CH) / 7;
        if (g_ch > 2)
            g_ch = 2;
        g_sub = c < 4 ? 0 : c == 4 ? 1 : 2;
        to_row(g_top + row - 1);
    } else
        to_row(g_top + row - 1);
}

int main(int argc, char **argv)
{
    if (desk_join(2) < 0) {
        printf("deskmusic: no desktop runs (startx)\n");
        return 1;
    }
    fresh();
    ready();
    mus_ahead = 25;
    g_win = win_new("Music", 8, 4, COLS + 2, 152);
    if (g_win < 0)
        return 1;
    win_menu(g_win, "File|New|Open|Save|Save as|For SuperBASIC|For C++|Quit");
    win_menu(g_win, "Edit|Undo|Copy|Paste|Clear|Copy all|Paste all|Higher|Lower");
    win_menu(g_win, "Play|Song|From here|Pattern|Stop|Background|Background off");
    win_menu(g_win, "Song|Insert|Delete|New pattern|Loop here|No loop|Name|Sounds");
    g_grid = ctl_grid(g_win, 1, 1, COLS, 20);
    g_st = ctl_label(g_win, 1, 143, "Z to M, Q to P: notes  1: off");
    if (argc > 1 && load(argv[1]) == 0)
        u_title(g_win, "Music", g_path);
    draw_all();
    win_show(g_win);
    struct DeskEvent e;
    while (!g_quit) {
        if (g_close) {
            g_close = 0;
            if (lose())
                break;
            continue;
        }
        if (g_plays || mus_v[0].on || mus_v[1].on || mus_v[2].on) {
            if (!mus_poll() && g_plays)
                stop();                 // (the song has ended)
            else if (g_plays)
                follow();
        }
        int busy = g_plays || mus_v[0].on || mus_v[1].on || mus_v[2].on;
        int got = desk_event(&e, !busy ? -1 : g_late ? 0 : 3);
        if (got < 0)
            break;
        if (!got)
            continue;
        if (g_swin && e.win == g_swin) {
            if (e.kind == EV_CLOSE)
                close_sounds();
            else if (e.kind == EV_GRID)
                sound_click(e.key, e.col);
            else if (e.kind == EV_CLICK && e.ctl == g_stry)
                try_note((g_oct - 1) * 12 + 1);
            else if (e.kind == EV_CLICK) {
                set_ins(g_ins + (e.ctl == g_snext ? 1 : -1));
            } else if (e.kind == EV_ENTER) {
                char *i = g_h + MUS_INS + (g_ins - 1) * MI_SIZE;
                memset(i, 0, 8);
                memcpy(i, e.text, strlen(e.text) < 8 ? strlen(e.text) : 8);
                g_changed = 1;
                sound_shown();
                draw_side(S_NAME);
            }
        } else if (g_nwin && e.win == g_nwin) {
            if (e.kind == EV_ENTER) {
                memset(g_h + 8, 0, 24);
                memcpy(g_h + 8, e.text, strlen(e.text) < 23 ? strlen(e.text) : 23);
                g_changed = 1;
            }
            if (e.kind == EV_ENTER || e.kind == EV_CLOSE) {
                win_close(g_nwin);
                g_nwin = 0;
            }
        } else if (e.win != g_win)
            ;
        else if (e.kind == EV_CLOSE)
            g_close = 1;
        else if (e.kind == EV_MENU)
            menu(e.ctl, e.key);
        else if (e.kind == EV_GRID && e.ctl == g_grid)
            click(e.key, e.col);
        else if (e.kind == EV_KEY)
            for (char *p = e.text; *p; p++)
                if (p[0] == 27 && p[1] == '[' && p[2]) {
                    p += 2;
                    if (*p >= 'A' && *p <= 'D')
                        arrow(*p, e.ctl == 2);
                } else
                    key(*p);
    }
    stop();
    snd_close();
    if (!g_quit)
        win_close(g_win);
    desk_close();
    return 0;
}
