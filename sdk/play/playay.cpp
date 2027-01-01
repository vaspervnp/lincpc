// playay.cpp - plays .ym files and .pt3 modules on the AY chip (plan item 238)
//
//      playay [-q] [-r] FILE [MORE...]     play starts it (sdk/examples/play.cpp), whose options these are: -q no words and no
//                                          keys, -r round and round; with MORE it becomes play again for those
//
//      on the PC:   tools/lcc.py sdk/play/playay.cpp -o PLAYAY -I build/play --pages 13
//
// The system's own notes (snd.h) have no envelopes and one noise for each note, so this program tells the chip all its fourteen
// registers itself, 50 times a second (chip.asm); a silent note makes the sound its own first, and the system makes silence when
// it ends, however it does. Some frames are worked out ahead; one whose time has gone is left out, so the tune keeps its pace.
// A module is in memory; ymopen makes files of a .ym in /tmp first (song.h).
// It answers 0: the song has ended or a key was pressed, 1: enough (q, ESC), 2: it cannot be played.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#ifdef __LINCPC__
#include <lincpc.h>
#include <snd.h>
#include "place.h"
#pragma behind main chip_code
#pragma behind main chip_rel
#pragma behind main spr_code
#pragma behind main spr_rel
#include "chipb.h"
#include "sprb.h"
int g_chip, st_core;                    // where the routines in assembler are
#else
#include "../../tests/play/pc.h"
#endif
#include "song.h"
int p3_read(int fd);                    // (pt3.h, which is behind main: its functions are a part of their own)
void p3_name(char *to, int at);
int p3_open(unsigned size);
int p3_frame(char *r);
int p3_round;                           // the module has come to its end so often

enum { HALF = ST_AT };
int g_pt3;
char g_ring[2 * HALF * ST_REGS];        // frames that wait: one half plays while the other is filled
int g_len[2];                           // so many are in each, 0: it is to be filled
#ifdef __LINCPC__
#pragma behind main st_ix
#endif
unsigned st_ix[(ST_MOST / ST_PIECE + 1) * ST_REGS];     // the numbers of the song's pieces
int st_fd[ST_FILES];                    // its files

const char *open_song(const char *path)         // 0: it is there; else why not, "": that has been said, "q": a key
{
    char h[8], arg[100], *p;
    int n, k, st, fd = open(path, O_RDONLY, 0);
    if (fd < 0)
        return "it cannot be opened";
    n = read(fd, h, 1);
    if (n == 1 && (h[0] == 'P' || h[0] == 'V')) {
        lseek(fd, 0);
        n = p3_read(fd);
        close(fd);
        if (n < 0)
            return "it is too large";
        if (p3_open(n) < 0)
            return "it is no module of ProTracker 3";
        p3_name(g_song.name, 0x1E);
        p3_name(g_song.by, 0x42);
        g_song.clock = 2;
        g_song.hz = 50;
        g_pt3 = 1;
        return 0;
    }
    close(fd);
    if (strlen(path) > 80)
        return "its name is too long";
    paths(getpid());
    p = number(arg, getpid());
    strcpy(p, g_quiet ? " -q" : "");
    add(arg, path);
    if (g_quiet) {                      // (there are no descriptors to pass on)
        h[0] = h[1] = h[2] = 255;
        h[3] = 0;
        k = spawnfd("/usr/bin/ymopen", arg, h);
    } else
        k = spawn("/usr/bin/ymopen", arg);
    if (k < 0)
        return "/usr/bin/ymopen does not start";
    st = 1;
    while ((n = wait(&st)) != k && n > 0)
        ;
    if (st)
        return st == 3 ? "q" : "";
    fd = open(file('i'), O_RDONLY, 0);
    if (fd < 0 || read(fd, (char *)&g_song, sizeof g_song) != sizeof g_song)
        return "there is no room in /tmp";
    n = g_song.each * ST_REGS * sizeof(unsigned);
    if (n > (int)sizeof st_ix || read(fd, (char *)st_ix, n) != n)
        return "there is no room in /tmp";
    close(fd);
    for (k = 0; k < (int)g_song.files; k++)
        st_fd[k] = open(file('0' + k), O_RDONLY, 0);
    return 0;
}

char st_tmp[ST_AT];

// The frames from k on, up to 32 of them, 14 bytes each: a register in each call (a file's piece is read, some milliseconds:
// all of them at once are more than a 50th, and the chip would wait). So many frames when the last was done, else 0
int st_part(unsigned k, char *to, int r)
{
    unsigned at = k % ST_PIECE, e = st_ix[k / ST_PIECE + r * g_song.each];
    int n = ST_AT - at % ST_AT, v;
    if ((unsigned)n > g_song.frames - k)
        n = g_song.frames - k;
    if (e & 0x8000)
        memset(st_tmp, e, n);
    else {
        v = st_fd[e / ST_FILE];
        lseek(v, e % ST_FILE * ST_PIECE + at);
        read(v, st_tmp, n);
    }
    to += r;
#ifdef __LINCPC__
    desk_call(st_core, (int)st_tmp, (int)to, n, 0);
#else
    for (v = 0; v < n; v++)
        to[v * ST_REGS] = st_tmp[v];
#endif
    return r == ST_REGS - 1 ? n : 0;
}

unsigned g_k;                           // the frame that comes next
int g_acc, g_half, g_reg, g_end;        // the half that is filled now, the register it is at (of a module: the frame)

void fill()                             // a step of it, some milliseconds
{
    char *to = g_ring + g_half * HALF * ST_REGS;
    int n, i, k;
    if (g_pt3) {
        if (p3_frame(to + g_reg * ST_REGS) < 0 || (p3_round && !g_round))
            g_end = 1;
        else
            g_reg++;
        if (g_reg < HALF && !g_end)
            return;
        n = g_reg;
    } else {
        if (!g_reg && g_k >= g_song.frames) {
            if (!g_round) {
                g_end = 1;
                return;
            }
            g_k = g_song.loop;
        }
        n = st_part(g_k, to, g_reg++);
        if (!n)
            return;
        g_k += n;
        if (g_song.hz != 50) {              // a song of another pace: so many of its frames for one of ours
            for (i = k = 0; i < n; i++) {
                g_acc += 50;
                if (g_acc >= g_song.hz) {
                    g_acc -= g_song.hz;
                    memcpy(to + k++ * ST_REGS, to + i * ST_REGS, ST_REGS);
                }
            }
            n = k;
        }
    }
    g_reg = 0;
    if (n) {
        g_len[g_half] = n;
        g_half = 1 - g_half;
    }
}

// What comes after this song, if anything does; else the program's own answer
int next(int k, int argc, char **argv, int round, int r)
{
    char arg[110];
    int i;
    if (g_quiet)
        unlink("/tmp/.playing");
    if (k + 1 >= argc)
        return r;
    strcpy(arg, round ? "-q -r" : "-q");
    for (i = k + 1; i < argc; i++) {
        add(arg, argv[i]);
    }
    if (round && r != 2) {              // (one that cannot be played is not tried again)
        add(arg, argv[k]);
    }
    exec("/usr/bin/play", arg);
    return 2;
}

int main(int argc, char **argv)
{
    int k, n, half = 0, at = 0, secs = 0, r = 0, late, steps, round;
    char *a;
    long t;
    char c, note[6];
    const char *why;
    for (k = 1; k < argc && argv[k][0] == '-'; k++)
        if (argv[k][1] == 'q')
            g_quiet = 1;
        else if (argv[k][1] == 'r')
            g_round = 1;
    if (k >= argc || (!g_quiet && k + 1 != argc)) {
        printf("usage: play [-r] [-b] file.ym | file.pt3\n");
        return 2;
    }
    round = g_round;
    if (k + 1 < argc)
        g_round = 0;
    snd_note(note, 0, 0, 0, 0, 1, 0);
    for (n = g_quiet ? 40 : 0; (late = snd_play(0, note, 1)) < 0 && n; n--)
        msleep(50);                     // (nothing, for a 50th: the sound is this program's, or it is not free: then the song
    if (late < 0) {                     // that was told to end may still be waiting for its turn to do so)
        printf("play: another program has the sound\n");
        return 1;
    }
    tell("Reading", 0);
#ifdef __LINCPC__
    g_chip = placed((char *)chip_code, chip_rel, chip_nrel);
    st_core = placed((char *)spr_code, spr_rel, spr_nrel);
#endif
    why = open_song(argv[k]);
    if (why) {
        if (*why == 'q')
            return 1;
        if (!g_pt3 && *g_path)
            clear();
        if (!g_quiet && *why)
            printf("play: %s: %s\n", argv[k], why);
        if (*why)
            tell(why, 0);
        if (k + 1 < argc)
            snd_close();
        else
            return 2;                   // (/tmp/.playing says why)
        return next(k, argc, argv, round, 2);
    }
    n = g_pt3 ? 0 : (int)(g_song.frames / g_song.hz);
    if (!g_quiet) {
        printf("%s%s%s%s", g_pt3 ? "" : "\r", g_song.name, g_song.by[0] ? "  by " : "", g_song.by);
        if (n)
            printf("  %d:%d%d", n / 60, n % 60 / 10, n % 10);
        printf("          \n");
    }
    tell("Playing", n);
#ifndef __LINCPC__
    chip_begin();
#endif
    steps = g_pt3 ? 2 : g_song.hz / 100 + 1;    // (32 frames are 14 steps, of a module 32)
    while (!g_end && !g_len[1])
        fill();
    t = jiffies() + 1;
    while (g_len[half]) {
        for (n = steps; n && !g_end && !g_len[g_half] && (int)(jiffies() - t) < 0; n--)
            fill();                     // (right after a frame, never when the next is near: a step may take half a 50th)
        late = (int)(jiffies() - t);
        if (late < 0) {
            msleep(-late * 20);
            late = (int)(jiffies() - t);
        }
        a = g_ring + (half * HALF + at) * ST_REGS;
        if (late > 0 && at + 1 < g_len[half]) {         // its time has gone: left out, but for the beginning of an envelope
            if (a[13] != (char)255 && a[ST_REGS + 13] == (char)255)
                a[ST_REGS + 13] = a[13];
        } else {
#ifdef __LINCPC__
            desk_call(g_chip, (int)a, g_song.clock, 0, 0);
#else
            chip_play(a, g_song.clock);
#endif
        }
        t++;
        if (++at == g_len[half]) {
            at = g_len[half] = 0;
            half = 1 - half;
            if (!g_len[half]) {         // the other is not ready: the song waits for it
                while (!g_end && !g_len[half])
                    fill();
                t = jiffies() + 1;
            }
        }
        if (++secs == 10) {
            secs = 0;
            if (!g_quiet && read(0, &c, 1) > 0) {
                r = c == 'q' || c == 'Q' || c == 27 || c == 3;
                break;
            }
        }
    }
    snd_stop(7);
    snd_close();
    if (!g_pt3)
        clear();
    return next(k, argc, argv, round, r);
}

#include "pt3.h"
