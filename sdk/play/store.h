// store.h - a song's columns into the files of song.h (ymopen.cpp, plan item 238)
#ifndef PLAY_STORE_H
#define PLAY_STORE_H
#include "song.h"

unsigned *st_ix;                        // the numbers of the pieces
int st_fd = -1, st_pieces;              // the last file; pieces in all of them
int st_full;
char *st_piece;                         // the piece that is being written, so much of it
int st_n, st_no;                        // and its place in st_ix

void st_out()                           // it is whole (or the column's last)
{
    if (!st_n)
        return;
    int v = st_piece[0] & 255;
    if (memrun(st_piece, st_n, v, v) == st_n)
        st_ix[st_no] = 0x8000 | v;
    else if (!st_full) {
        if (st_pieces == (int)g_song.files * ST_FILE) {
            if (st_fd >= 0)
                close(st_fd);
            st_fd = g_song.files == ST_FILES ? -1 : open(file('0' + g_song.files), O_WRONLY | O_CREAT | O_TRUNC, 0600);
            g_song.files++;
        }
        if (st_fd < 0 || write(st_fd, st_piece, ST_PIECE) != ST_PIECE)
            st_full = 1;
        st_ix[st_no] = st_pieces++;
    }
    st_no++;
    st_n = 0;
}

int st_open()                           // when the number of frames is known: 0, or -1
{
    g_song.each = (g_song.frames + ST_PIECE - 1) / ST_PIECE;
    st_piece = (char *)malloc(ST_PIECE);
    st_ix = (unsigned *)malloc(g_song.each * ST_REGS * sizeof(unsigned));
    return st_ix ? 0 : -1;
}

void st_values(const char *p, int n)    // the next values of the columns
{
    int k;
    while (n > 0) {
        k = ST_PIECE - st_n;
        if (k > n)
            k = n;
        memcpy(st_piece + st_n, p, k);
        st_n += k;
        p += k;
        n -= k;
        if (st_n == ST_PIECE)
            st_out();
    }
}

int st_close()                          // all is there: the numbers. 0, or -1: there is no room
{
    int fd, n = g_song.each * ST_REGS * sizeof(unsigned);
    if (st_fd >= 0)
        close(st_fd);
    fd = open(file('i'), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 || write(fd, (char *)&g_song, sizeof g_song) != sizeof g_song || write(fd, (char *)st_ix, n) != n)
        st_full = 1;
    if (fd >= 0)
        close(fd);
    return st_full ? -1 : 0;
}
#endif
