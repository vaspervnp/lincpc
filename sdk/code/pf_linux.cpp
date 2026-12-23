// pf_linux.cpp - `code` on Linux: what the system does, for a terminal like xterm.
// (This is how the editor is tested on the PC: g++ -funsigned-char sdk/code/code.cpp)
#include <termios.h>
#include <dirent.h>
#include <sys/ioctl.h>

char *itoa(int n, char *buf)
{
    sprintf(buf, "%d", n);
    return buf;
}

int pf_seek(int fd, unsigned position)
{
    return lseek(fd, position, SEEK_SET) < 0 ? -1 : 0;
}

static struct termios pf_cooked;
static int pf_have;

int pf_next(char *c)                    // (see pf_lincpc.cpp: here a key's bytes are there at once)
{
    return read(0, c, 1) > 0;
}

void pf_tty(int raw)
{
    struct termios t;
    if (!pf_have) {
        if (tcgetattr(0, &pf_cooked) < 0)
            return;
        pf_have = 1;
    }
    t = pf_cooked;
    if (raw) {
        t.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
        t.c_iflag &= ~(IXON | ICRNL | INLCR);
        t.c_cc[VMIN] = raw == 2 ? 0 : 1;
        t.c_cc[VTIME] = 0;
    }
    tcsetattr(0, TCSANOW, &t);
}

void pf_size(int *columns, int *rows)
{
    struct winsize w;
    if (ioctl(1, TIOCGWINSZ, &w) == 0 && w.ws_col > 0) {
        *columns = w.ws_col;
        *rows = w.ws_row;
    }
}

int pf_pid()
{
    return getpid();
}

int pf_home(char *path)
{
    const char *h = getenv("HOME");
    if (!h || strlen(h) >= PATHLEN)
        return -1;
    strcpy(path, h);
    return 0;
}

static DIR *pf_dirs[4];

int pf_opendir(const char *path)
{
    int i;
    for (i = 0; i < 4; i++)
        if (!pf_dirs[i]) {
            pf_dirs[i] = opendir(path);
            return pf_dirs[i] ? i : -1;
        }
    return -1;
}

int pf_readdir(int d, char *name)
{
    struct dirent *e;
    while ((e = readdir(pf_dirs[d])) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || strlen(e->d_name) >= NAMELEN)
            continue;
        strcpy(name, e->d_name);
        return 1;
    }
    return 0;
}

void pf_closedir(int d)
{
    closedir(pf_dirs[d]);
    pf_dirs[d] = NULL;
}

int pf_isdir(const char *path)
{
    struct stat st;
    if (stat(path, &st) < 0)
        return -1;
    return S_ISDIR(st.st_mode) ? 1 : 0;
}

long pf_filesize(const char *path)
{
    struct stat st;
    if (stat(path, &st) < 0)
        return -1;
    return st.st_size;
}

int pf_mkdir(const char *path)
{
    return mkdir(path, 0755);
}

int pf_job(const char *job)             // (nothing is built on the PC from inside the editor)
{
    errno = ENOSYS;
    return -1;
}

void pf_error(int err, char *text)
{
    strncpy(text, strerror(err), 39);
    text[39] = 0;
}
