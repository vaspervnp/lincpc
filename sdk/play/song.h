// song.h - what ymopen.cpp leaves in /tmp of a .ym file and playay.cpp plays (plan item 238)
//
// The song is fourteen columns, the values of each register of the chip one after the other, 126K for three minutes. A column is
// cut into pieces of 512 values; a piece that is one value all along (a mixer, an envelope that nobody uses) is only noted, the
// others go into files of 60K, one after the other: /tmp/.ayPID0 to 4 (PID is playay's; play -s takes them away). /tmp/.ayPIDi has struct Song and behind it for each piece of
// each column its number in the files, or 0x8000 + the value.
#ifndef PLAY_SONG_H
#define PLAY_SONG_H
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

enum { ST_REGS = 14, ST_FILES = 5, ST_PIECE = 512, ST_FILE = 120, ST_AT = 32, ST_MOST = 30000 };  // (frames: 10 minutes)

struct Song {
    unsigned frames, loop;              // so many frames; it goes round to this one
    unsigned each, files;               // so many pieces has a column; files there are
    int clock;                          // of the chip it is for: 0 1 MHz, 1 2 MHz, 2 1.77 MHz
    int hz;                             // frames in a second
    char name[48], by[48];
};
struct Song g_song;
char g_path[24];                        // the files' name
int g_quiet, g_round;

char *file(int c)
{
    g_path[strlen(g_path) - 1] = c;
    return g_path;
}

void paths(int pid)
{
    strcpy(g_path, "/tmp/.ay");
    itoa(pid, g_path + 8);
    strcat(g_path, "x");
}

void clear()                            // the files are not wanted any more. (They cannot be unlinked while they are open, as
{                                       // Unix has it: here the room is free at once, and may be another file's)
    for (int k = 0; k < ST_FILES; k++)
        unlink(file('0' + k));
    unlink(file('i'));
}

void add(char *arg, const char *name)   // one more word for a program
{
    int q = strchr(name, ' ') != 0;
    strcat(arg, q ? " \"" : " ");
    strcat(arg, name);
    if (q)
        strcat(arg, "\"");
}

char *number(char *to, unsigned v)
{
    char d[12];
    int n = 0;
    do
        d[n++] = '0' + v % 10;
    while (v /= 10);
    while (n)
        *to++ = d[--n];
    *to = 0;
    return to;
}

char g_state[96];

// For the desktop's Player: /tmp/.playing has a line on what is going on, then the name, who made it, the seconds in all
void tell(const char *what, int secs)
{
    char *p;
    int fd;
    if (!g_quiet)
        return;
    strcpy(g_state, what);
    strcat(g_state, "\n");
    if (strlen(g_song.name) < 40)
        strcat(g_state, g_song.name);
    strcat(g_state, "\n");
    if (strlen(g_song.by) < 32)
        strcat(g_state, g_song.by);
    p = g_state + strlen(g_state);
    *p++ = '\n';
    p = number(p, secs);
    strcpy(p, "\n");
    fd = open("/tmp/.playing", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        write(fd, g_state, strlen(g_state));
        close(fd);
    }
}
#endif
