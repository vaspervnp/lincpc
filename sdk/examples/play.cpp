// play.cpp - plays songs for the AY (.mus: the desktop's Music makes them; plan item 201), and .ym and .pt3 files, those of the
// Atari ST, the Amstrad and the Spectrum (plan item 238), which it gives to playay (sdk/play)
//
//      play FILE...            one after another; a key goes to the next one, q or ESC ends
//      play -r FILE            round and round (a song that has an end, too)
//      play -b [-r] FILE...    in the background: the shell, or the desktop, goes on
//      play -s                 stops the one in the background
//
//      on the PC:   tools/lcc.py sdk/examples/play.cpp -o PLAY --pages 32
//
// The sound is one program's at a time: play says so when another one has it. The number of the one
// in the background is in /tmp/.play; play -q FILE, which is what -b starts, writes it there itself (Music
// has the desktop start it so: 32 pages, a program of the desktop's has 41 at most).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>
#include <music.h>

enum { ROOM = 272 + 64 + 32 * MUS_PAT };        // the largest song: 32 patterns
const char *g_pid = "/tmp/.play";
char *g_song;
int g_quiet, g_round;

void error(const char *what)            // "play: FILE: No such file or directory"
{
    char m[64];
    sysinfo(SI_STRERR, errno, m);
    printf("play: %s: %s\n", what, m);
}

int other(const char *path)             // a file for playay: a .ym, packed or not, or a .pt3
{
    char h[8];
    int fd = open(path, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, h, 7);
    if (fd >= 0)
        close(fd);
    return n == 7 && (!memcmp(h, "YM", 2) || !memcmp(h + 2, "-lh", 3) || !memcmp(h, "ProTrac", 7) || !memcmp(h, "Vortex ", 7));
}

void add(char *arg, const char *name)   // one more word for a program
{
    int q = strchr(name, ' ') != 0;
    strcat(arg, q ? " \"" : " ");
    strcat(arg, name);
    if (q)
        strcat(arg, "\"");
}

int by_playay(const char *path)         // as song()
{
    char arg[100];
    int pid, st = 0, r;
    if (strlen(path) > 90) {
        printf("play: the name is too long\n");
        return -1;
    }
    strcpy(arg, g_round ? "-r" : "");
    add(arg, path);
    snd_close();
    pid = spawn("/usr/bin/playay", arg);
    if (pid < 0) {
        error("/usr/bin/playay");
        return -1;
    }
    while ((r = wait(&st)) != pid && r > 0)
        ;
    return st == 0 ? 0 : st == 1 ? 1 : -1;
}

// In the background playay takes this program's place (its 32 pages are better free), with the songs that come after: when it
// has played its own it becomes play -q again. All the names were in one line before, so they are now
void become(int k, int first, int argc, char **argv)
{
    char arg[110];
    int i;
    strcpy(arg, g_round ? "-q -r" : "-q");
    for (i = k; i < argc; i++) {
        add(arg, argv[i]);
    }
    for (i = first; g_round && i < k; i++) {
        add(arg, argv[i]);
    }
    snd_close();
    exec("/usr/bin/playay", arg);
}

int load(const char *path)              // 0, or -1 and a line that says why
{
    int fd = open(path, O_RDONLY, 0), n = fd < 0 ? -1 : read(fd, g_song, ROOM);
    if (fd >= 0)
        close(fd);
    if (n < 0)
        error(path);
    else if (n < MUS_ORD + 1 + MUS_PAT || mus_open(g_song) < 0 || n < MUS_ORD + mus_npos + g_song[7] * MUS_PAT)
        printf("play: %s is no song (.mus, .ym, .pt3)\n", path);
    else
        return 0;
    return -1;
}

int background()                        // the one in the background: its number, or 0
{
    char b[8];
    int fd = open(g_pid, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, b, 7);
    if (fd >= 0)
        close(fd);
    b[n > 0 ? n : 0] = 0;
    n = atoi(b);
    return n > 0 && kill(n, 0) == 0 ? n : 0;
}

void stop(int k)                        // it, and what it has made in /tmp if it is playay (sdk/play/song.h)
{
    char t[24];
    int n, i;
    kill(k, SIGTERM);
    strcpy(t, "/tmp/.ay");
    itoa(k, t + 8);
    i = strlen(t);
    t[i + 1] = 0;
    for (n = 0; n < 6; n++) {
        t[i] = "i01234"[n];
        unlink(t);
    }
    unlink("/tmp/.playing");
}

int song(const char *path)              // 0: it has ended, or a key; 1: the user has had enough; -1: it cannot be played
{
    char c, n[6];
    int k, r;
    if (other(path))
        return by_playay(path);
    if (load(path) < 0)
        return -1;
    snd_note(n, 0, 0, 0, 0, 1, 0);
    for (k = g_quiet ? 40 : 0; (r = snd_play(0, n, 1)) < 0 && k; k--)   // (nothing, for a 50th: is the sound free? The song
        msleep(50);                     // that was told to end may still be waiting for its turn to do so)
    if (r < 0) {
        printf("play: another program has the sound%s\n", background() ? " (play -s stops it)" : "");
        return 1;
    }
    if (g_round && mus_loop >= mus_npos)
        mus_loop = 0;
    if (!g_quiet) {
        g_song[31] = 0;
        int sec = (int)((long)mus_npos * MUS_ROWS * mus_tempo / 50);
        printf("%s%s%d:%d%d\n", g_song + 8, g_song[8] ? "  " : "", sec / 60, sec % 60 / 10, sec % 10);
    }
    mus_ahead = 75;
    mus_start(0, 0);
    while (mus_poll()) {
        msleep(mus_idle() * 20);
        if (!g_quiet && read(0, &c, 1) > 0) {
            mus_stop();
            return c == 'q' || c == 'Q' || c == 27 || c == 3;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    int back = 0, first = 1, st = 0, k;
    for (; first < argc && argv[first][0] == '-'; first++)
        if (argv[first][1] == 'r')
            g_round = 1;
        else if (argv[first][1] == 'b')
            back = 1;
        else if (argv[first][1] == 'q')         // (what -b starts: no words, no keys)
            g_quiet = 1;
        else if (argv[first][1] == 's') {
            k = background();
            if (!k) {
                printf("play: nothing plays in the background\n");
                return 1;
            }
            stop(k);
            unlink(g_pid);
            return 0;
        } else
            first = argc;
    if (first >= argc) {
        printf("usage: play [-r] [-b] FILE...    (.mus, .ym, .pt3)\n       play -s\n");
        return 1;
    }
    g_song = malloc(ROOM);
    if (!g_song) {
        printf("play: no memory\n");
        return 1;
    }
    if (back) {
        char arg[100], fds[4];
        strcpy(arg, g_round ? "-q -r" : "-q");
        for (k = first; k < argc; k++) {
            if (!other(argv[k]) && load(argv[k]) < 0)
                return 1;
            if (strlen(arg) + strlen(argv[k]) > 95) {
                printf("play: too many names\n");
                return 1;
            }
            add(arg, argv[k]);
        }
        fds[0] = fds[1] = fds[2] = 255;
        fds[3] = 1;                     // (a process group of its own: the console's CTRL+C is not for it)
        if (spawnfd("/usr/bin/play", arg, fds) < 0) {
            error("/usr/bin/play");
            return 1;
        }
        return 0;
    }
    if (g_quiet) {                      // (the one that plays until now ends, this one is it)
        char num[8];
        k = background();
        if (k && k != getpid()) {
            stop(k);
            msleep(100);
        }
        int fd = open(g_pid, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd >= 0) {
            itoa(getpid(), num);
            write(fd, num, strlen(num));
            close(fd);
        }
    } else
        ttymode(0, 1 << TL_NDELAY);
    do
        for (k = first, st = 0; k < argc && st <= 0; k++) {
            if (g_quiet && other(argv[k]))
                become(k, first, argc, argv);
            st = song(argv[k]);
        }
    while (!st && g_round);
    snd_close();
    if (!g_quiet)
        ttymode(0, COOKED);
    return st < 0;
}
