// filedlg.h - the desktop's Open and Save dialog, and a file's name in a window's title (plan
// item 162). The dialog is a program of its own, deskopen (sdk/desk/filedlg.cpp), the same for
// every program: this starts it and waits for its answer. After <desk.h>.
#ifndef DESK_FILEDLG_H
#define DESK_FILEDLG_H
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>

char fd_buf[112];                       // what the dialog is told, its answer, a title

// Open (save 0) or Save (1) a file of the kind ext ("txt"; "*": any), which the user may change
// in the dialog. path: the file there is now, or a directory, or "" (the home directory); the
// file chosen, when the answer is 1. 0: closed without one; -1: the dialog is not installed.
// (The program's own windows get no events meanwhile: what comes for them is dropped.)
int u_dialog(int save, const char *ext, char *path)
{
    char res[16];
    strcpy(res, "/tmp/fd00000");        // (the pid in it: two programs may ask at once)
    unsigned id = getpid();
    for (int i = 11; i > 6; i--) {
        res[i] = '0' + id % 10;
        id /= 10;
    }
    unlink(res);
    strcpy(fd_buf, save ? "s " : "o ");
    strcat(fd_buf, ext);
    strcat(fd_buf, " ");
    strcat(fd_buf, res);
    if (path[0]) {
        strcat(fd_buf, " ");
        strcat(fd_buf, path);
    }
    int pid = spawn("/usr/bin/deskopen", fd_buf);
    if (pid < 0)
        return -1;
    struct DeskEvent e;
    while (waitpid(pid, WNOHANG) == 0)
        if (desk_event(&e, 10) < 0)
            break;
    int fd = open(res, O_RDONLY, 0), n = 0;
    if (fd >= 0) {
        n = read(fd, fd_buf, 63);
        close(fd);
        unlink(res);
    }
    if (n <= 0)
        return 0;
    fd_buf[n] = 0;
    strcpy(path, fd_buf);
    return 1;
}

// the window's title: the program's name, and the file's without its directory
void u_title(int win, const char *app, const char *path)
{
    const char *b = path;
    for (const char *q = path; *q; q++)
        if (*q == '/')
            b = q + 1;
    strcpy(fd_buf, app);
    if (*b) {
        strcat(fd_buf, " - ");
        strcat(fd_buf, b);
    }
    win_title(win, fd_buf);
}

#endif
