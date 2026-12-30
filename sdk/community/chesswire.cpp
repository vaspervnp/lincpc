// chesswire.cpp - what netchess says to the site and hears from it (plan item 231)
//
//      chesswire FILE list | new w|b|- [NAME] | join ID | open ID | move ID PLY MOVE | end ID resign|draw|cancel
//      chesswire FILE watch ID KEY VERSION
//
//      tools/lcc.py sdk/community/chesswire.cpp -o CHESWIRE -I build/desk --pages 24
//
// The answer goes into FILE, when it is whole: a line "ok" and what the site said (docs/COMMUNITY.md, "Chess"), or
// "no" and why not; "--" and why, if the site could not be reached. watch ends when the game is no more as VERSION was: it asks again and again, for as long as it takes;
// the site keeps each question for some seconds, and a network that is gone for a while does not matter. A program of its
// own, because the board, its rules and the signing do not fit into one beside each other, and so the window goes on
// while this one waits.
#include "net.h"

void cm_step(long, long) {}

char g_req[64];
char g_new[40];

int write_it(const char *file, int r)   // the answer that is open (r 200), or cm_say, into the file
{
    int fd, n;
    strcpy(g_new, file);
    strcat(g_new, "~");
    fd = open(g_new, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return 1;
    if (r == 200) {
        write(fd, "ok\n", 3);
        while ((n = http_read(&cm_h, cm_part, CM_PIECE)) > 0)
            write(fd, cm_part, n);
        http_close(&cm_h);
    } else {
        write(fd, r < 0 ? "-- " : "no ", 3);
        write(fd, cm_say, strlen(cm_say));
        write(fd, "\n", 1);
    }
    close(fd);
    unlink(file);
    return rename(g_new, file) < 0 || r != 200;
}

int watch(const char *file, char **a)
{
    for (;;) {
        strcpy(cm_t, "/api/chess/watch/");
        strcat(cm_t, a[0]);
        strcat(cm_t, "/");
        strcat(cm_t, a[1]);
        strcat(cm_t, "/");
        strcat(cm_t, a[2]);
        int r = cm_get(cm_t);
        if (r == 200 && cm_h.length != 12)      // ("nothing new" is twelve bytes, and no game is)
            return write_it(file, 200);
        if (r == 200)
            http_close(&cm_h);
        else if (r == 404)
            return write_it(file, r);
        else
            sleep(8);
        msleep(500);
    }
}

int main(int argc, char **argv)
{
    int i, r;
    if (argc < 3 || strlen(argv[1]) > 36)
        return 2;
    cm_init();
    if (!strcmp(argv[2], "watch") && argc == 6)
        return watch(argv[1], argv + 3);
    if (!cm_user[0]) {
        cm_fail("log in first: community login");
        return write_it(argv[1], 0);
    }
    for (i = 3; i < argc; i++) {
        if (strlen(g_req) + strlen(argv[i]) > 60)
            return 2;
        if (i > 3)
            strcat(g_req, " ");
        strcat(g_req, argv[i]);
    }
    char path[24];
    strcpy(path, "/api/chess/");
    argv[2][8] = 0;
    strcat(path, argv[2]);
    r = cm_post(path, g_req, strlen(g_req), -1, 0, 1);
    return write_it(argv[1], r);
}
