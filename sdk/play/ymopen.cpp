// ymopen.cpp - unpacks a .ym file for playay (plan item 238)
//
//      ymopen NUMBER [-q] FILE     NUMBER is playay's own: the files that it makes have it in their names (song.h)
//
//      on the PC:   tools/lcc.py sdk/play/ymopen.cpp -o YMOPEN -I build/play --pages 54
//
// A program of its own because an -lh5- archive wants 14K to be unpacked, which the player would keep while it plays: the memory
// that all processes share is 32K. The tables are in the program's bank, behind the code; the window is not.
// It answers 0; 1: it cannot be played, and says why on its standard output, or for the desktop in /tmp/.playing; 3: a key, enough.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
enum { BUF = 512 };
char g_buf[BUF];
int g_fd, g_at, g_n;                    // the file, what of it is in g_buf
#ifdef __LINCPC__
#include <lincpc.h>
#define STAT stat
#else
#define STAT pc_stat
#include "../../tests/play/pc.h"
#endif
#include "ym.h"
int lz_unpack(long size);               // (lzh.h, which is behind main: its functions are a part of their own)

long g_done, g_total;                   // so much of the file is read
int g_tell, g_for;                      // the percent that is told next; playay's number

int lz_get()
{
    if (g_at == g_n) {
        g_n = read(g_fd, g_buf, BUF);
        g_at = 0;
        if (g_n <= 0) {
            g_n = 0;
            return -1;
        }
    }
    return g_buf[g_at++] & 255;
}

void percent()
{
    char t[24], c = 0;
    int k = (int)(g_done / (g_total / 100 + 1));
    if (kill(g_for, 0) < 0 || (!g_quiet && read(0, &c, 1) > 0 && (c == 'q' || c == 'Q' || c == 27 || c == 3))) {
        clear();                        // (play -s: nobody waits any more; or a key: enough)
        exit(c ? 3 : 1);
    }
    if (k < g_tell)
        return;
    g_tell = k + 5;
    if (g_quiet) {
        strcpy(t, "Reading ");
        strcpy(number(t + 8, k), "%");
        tell(t, 0);
    } else {
        strcpy(t, "\rreading: ");
        strcpy(number(t + 10, k), "%");
        write(1, t, strlen(t));
    }
}

int lz_take(const char *p, int n)
{
    g_done += n;
    percent();
    return ym_take(p, n);
}

unsigned le(const char *p) { return (p[0] & 255) | (unsigned)(p[1] & 255) << 8; }

const char *open_song(const char *path)         // 0: it is there; else why not
{
    char *h = g_buf;
    int k, c, level;
    long size;
    g_fd = open(path, O_RDONLY, 0);
    if (g_fd < 0)
        return "it cannot be opened";
    g_n = read(g_fd, g_buf, BUF);
    if (g_n < 32)
        return "it is no song";
    ym_state = YM_HEAD;
    if (h[2] == '-' && h[3] == 'l' && h[4] == 'h' && h[6] == '-') {     // packed by LHA: its head
        ym_size = (long)le(h + 13) << 16 | le(h + 11);
        c = h[5];
        level = h[20];
        if ((c != '5' && c != '0') || level > 2 || ym_size > 900000l || ym_size < 100)
            return "it is packed in a way that is not known here";
        if (level == 2)
            k = le(h);
        else {
            k = (h[0] & 255) + 2;
            if (level == 1 && k > 4 && k < BUF)
                while ((c = le(h + k - 2)) > 2 && c < BUF && k + c < BUF)
                    k += c;
            c = h[5];
        }
        if (k < 21 || k >= g_n)
            return "it is damaged";
        g_at = k;
        g_total = ym_size;
        if (c == '5')
            k = lz_unpack(ym_size);
        else
            for (k = 0, size = ym_size; size > 0 && !k; size -= g_n) {
                if (g_at == g_n) {
                    g_at = 0;
                    g_n = read(g_fd, g_buf, BUF);
                    if (g_n <= 0)
                        break;
                }
                k = lz_take(g_buf + g_at, g_n - g_at);
                g_at = g_n;
            }
        if (k < 0 && ym_state != YM_DONE && !ym_why)
            return "it is damaged";
    } else {
        struct stat st;
        STAT(path, &st);
        ym_size = (long)st.st_sizehi << 16 | st.st_size;
        g_total = ym_size;
        do
            if (lz_take(g_buf, g_n))
                break;
        while ((g_n = read(g_fd, g_buf, BUF)) > 0);
    }
    if (ym_why)
        return ym_why;
    if (ym_state != YM_DONE)
        return ym_state == YM_HEAD ? "it is no song" : "it is damaged";
    if (st_full || st_close() < 0)
        return "there is no room in /tmp";
    return 0;
}

int main(int argc, char **argv)
{
    int k = 2;
    const char *why;
    if (argc > 2 && !strcmp(argv[2], "-q"))
        g_quiet = k++;
    if (argc != k + 1)
        return 1;
    g_for = atoi(argv[1]);
    paths(g_for);
    signal(SIGINT, 1);                  // (percent() sees that playay has ended, and leaves no files)
    why = open_song(argv[k]);
    if (!why)
        return 0;
    clear();
    if (g_quiet)
        tell(why, 0);
    else
        printf("\rplay: %s: %s\n", argv[k], why);
    return 1;
}

#include "lzh.h"
