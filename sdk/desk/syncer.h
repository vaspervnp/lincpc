// syncer.h - Synchronize in Calendar and Contacts: the command davsync (sdk/bridge/davsync.cpp, plan item 257)
#ifndef DESK_SYNCER_H
#define DESK_SYNCER_H
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

unsigned sy_key[3];

int sy_other(const char *path)          // is the file another than at the last call? (davsync may run at any time)
{
    struct stat st;
    unsigned was[3];
    memcpy((char *)was, (char *)sy_key, 6);
    if (stat(path, &st) < 0)
        st.st_size = st.st_time = st.st_date = 0;
    sy_key[0] = st.st_size;
    sy_key[1] = st.st_time;
    sy_key[2] = st.st_date;
    return memcmp((char *)was, (char *)sy_key, 6) != 0;
}

// what: "calendar" or "contacts", whose file this program has written. 1: the file may be another now. said: what came of it,
// in `size` bytes. What the window is told meanwhile is dropped
int sy_run(const char *what, char *said, int size)
{
    struct DeskEvent e;
    char out[20], fds[4];
    int fd, pid, n, at = 0, i;
    strcpy(out, "/tmp/.sy");
    itoa(getpid(), out + 8);
    fd = open(out, O_RDWR | O_CREAT | O_TRUNC, 0600);
    fds[0] = fds[1] = fds[2] = fd;
    fds[3] = 0;
    desk_busy(1);
    pid = spawnfd("/usr/bin/davsync", what, fds);
    while (pid > 0 && waitpid(pid, WNOHANG) == 0 && desk_event(&e, 25) >= 0)
        ;
    desk_busy(0);
    lseek(fd, 0);
    n = read(fd, said, size - 1);
    close(fd);
    unlink(out);
    said[n > 0 ? n : 0] = 0;
    if (pid < 0)
        strcpy(said, "davsync is not installed");
    for (i = 0; said[i] && said[i] != '\n'; i++)        // (its first line, without "davsync: calendar: ")
        if (said[i] == ':' && said[i + 1] == ' ')
            at = i + 2;
    said[i] = 0;
    if (at)
        memmove(said, said + at, i - at + 1);
    return pid > 0;
}
#endif
