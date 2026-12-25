/* play.h - what the console games of sdk/games share (plan item 224): the best scores in a file of
   the player's home, numbers for gfx_text, and a key held down that repeats. Mode 0. */
#ifndef PLAY_H
#define PLAY_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <gfx.h>
#include <snd.h>

char p_file[56];                        /* the file of the best scores, "" when there is no home */
char p_down[10], p_new[10];             /* the keys that are down, and those that went down since the last frame */

/* The home is the sixth field of the player's line of /etc/passwd: p_file = that and /name */
void p_home(const char *name)
{
    char buf[64];
    int field = 0, len = 0, mine = 0, found = 0, n = 0, i, c;
    unsigned uid = getuid(), v = 0;
    int fd = open("/etc/passwd", O_RDONLY, 0);
    p_file[0] = 0;
    if (fd < 0)
        return;
    while (!found && (n = read(fd, buf, 64)) > 0)
        for (i = 0; i < n && !found; i++) {
            c = buf[i];
            if (c == ':' || c == '\n') {
                if (field == 2)
                    mine = v == uid;
                if (field == 5 && mine)
                    found = 1;
                else if (c == '\n') {
                    field = len = mine = 0;
                    v = 0;
                } else
                    field++;
            } else if (field == 2)
                v = v * 10 + c - '0';
            else if (field == 5 && mine && len < 40)
                p_file[len++] = c;
        }
    close(fd);
    p_file[found ? len : 0] = 0;
    if (found) {
        strcat(p_file, "/");
        strcat(p_file, name);
    }
}

void p_load(unsigned *v, int count)     /* the numbers of the file, 0 where there is none */
{
    char t[48];
    int fd = p_file[0] ? open(p_file, O_RDONLY, 0) : -1;
    int n = fd < 0 ? 0 : read(fd, t, 47), i = 0;
    if (fd >= 0)
        close(fd);
    t[n > 0 ? n : 0] = 0;
    while (count--) {
        *v = 0;
        while (t[i] == ' ')
            i++;
        while (t[i] >= '0' && t[i] <= '9')
            *v = *v * 10 + t[i++] - '0';
        if (t[i])
            i++;
        v++;
    }
}

char *p_num(char *to, unsigned n, int width)    /* n in that many places, spaces in front; what is behind it */
{
    int i;
    for (i = width - 1; i >= 0; i--) {
        to[i] = n || i == width - 1 ? '0' + n % 10 : ' ';
        n = n / 10;
    }
    to[width] = 0;
    return to + width;
}

void p_save(const unsigned *v, int count)
{
    char t[48], *p = t;
    int fd = p_file[0] ? open(p_file, O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1;
    if (fd < 0)
        return;
    while (count--) {
        p = p_num(p, *v++, 5);
        *p++ = count ? ',' : '\n';
    }
    write(fd, t, p - t);
    close(fd);
}

int p_isdown, p_isnew;                  /* is there one at all? (most frames have none: nothing to look for) */

void p_keys()                           /* the keys of this frame */
{
    int *w = (int *)p_down, *n = (int *)p_new;
    gfx_keys(p_down);
    gfx_press(p_new);
    p_isdown = w[0] | w[1] | w[2] | w[3] | w[4];
    p_isnew = n[0] | n[1] | n[2] | n[3] | n[4];
}

int down(int a, int b, int c)
{
    if (!p_isdown)
        return 0;
    return gfx_key(p_down, a) || gfx_key(p_down, b) || gfx_key(p_down, c);
}

int hit(int a, int b, int c)            /* one of them went down */
{
    if (!p_isnew)
        return 0;
    return gfx_key(p_new, a) || gfx_key(p_new, b) || gfx_key(p_new, c);
}

int again(int *held, int is, int first, int then)       /* a key that repeats: does it count in this frame? */
{
    if (!is) {
        *held = 0;
        return 0;
    }
    if (++*held == 1)
        return 1;
    if (*held < first)
        return 0;
    *held = first - then;
    return 1;
}

void p_text(int column, int line, const char *s, int pen)       /* 20 columns; line 0 to 199 */
{                                       /* (gfx_text, for one mode and in a tenth of its time) */
    char cell[32], two[4], *p;          /* two: a byte of the screen for two bits of a letter */
    const char *g;
    int at = gfx_at(column * 4, line), i, b;
    two[0] = 0;
    two[1] = gfx_bit(0, 1, pen);
    two[2] = gfx_bit(0, 0, pen);
    two[3] = two[1] | two[2];
    for (; *s; s++) {
        g = (const char *)(0x3C00 + *s * 8);
        p = cell;
        for (i = 0; i < 8; i++) {
            b = *g++;
            *p++ = two[b >> 6];
            *p++ = two[(b >> 4) & 3];
            *p++ = two[(b >> 2) & 3];
            *p++ = two[b & 3];
        }
        gfx_blit(at, cell, 4, 8);
        at += 4;
    }
}

/* The same where was[] is on the screen already: only the letters that differ (was[0] = 0: all) */
void p_line(char *was, int line, const char *s, int pen)
{
    char one[2];
    int i, all = !*was;
    one[1] = 0;
    for (i = 0; s[i]; i++)
        if (all || was[i] != s[i]) {
            one[0] = was[i] = s[i];
            p_text(i, line, one, pen);
        }
    was[i] = 0;
}

void p_note(int channel, int period, int volume, int fade, int frames, int slide)
{
    char n[6];
    snd_note(n, period, 0, volume, fade, frames, slide);
    snd_play(channel, n, 1);
}

int p_option(int argc, char **argv, int letter, int other)      /* the number behind -letter */
{
    int i;
    for (i = 1; i + 1 < argc; i++)
        if (argv[i][0] == '-' && argv[i][1] == letter)
            return atoi(argv[i + 1]);
    return other;
}
#endif
