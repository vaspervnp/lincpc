// pf_lincpc.cpp - `code` on LinCPC: the kernel's calls.
enum { PF_NDELAY = 16 };                // for ttymode: reading does not wait

int pf_seek(int fd, unsigned position)
{
    return lseek(fd, position);
}

void pf_tty(int raw)                    // 1: every key as it is pressed, no echo, CTRL+C is a key; 2: and no waiting
{
    ttymode(0, raw == 0 ? COOKED : raw == 2 ? PF_NDELAY : 0);
}

// The bytes of a cursor key (ESC [ A) are all there at once on a console. In a Terminal window of
// the desktop, over telnet and over ssh another program types them into the terminal one at a
// time, and the ones behind the ESC come a moment later: looked for at once they were not there,
// the ESC counted alone and "[A" was typed into the text (plan item 194). Sleeping between the
// looks lets that program run. (On a console, terminals 0 to 5, nothing is waited for: an ESC
// alone is the ESC key at once, as it was.)
int pf_next(char *c)
{
    int tries = ioctl(0, TIOCGTTY, 0) < 6 ? 1 : 25;
    for (int i = 0; i < tries; i++) {
        if (read(0, c, 1) > 0)
            return 1;
        if (tries > 1)
            msleep(20);
    }
    return 0;
}

void pf_size(int *columns, int *rows)   // a window is smaller than a console
{
    char info[64];
    int tty = ioctl(1, TIOCGTTY, 0);
    if (tty >= 0 && sysinfo(SI_TERM, tty, info) >= 0) {
        *columns = info[1];
        *rows = info[2];
    }
}

int pf_pid()
{
    return getpid();
}

// The home is the sixth field of the line of /etc/passwd whose third field
// is the user's number: name:x:1000:1000:name:/home/name:/bin/sh
int pf_home(char *path)
{
    char buf[64];
    int fd = open("/etc/passwd", O_RDONLY, 0);
    int n, i, c, field = 0, len = 0, mine = 0;
    unsigned uid = getuid(), v = 0;
    if (fd < 0)
        return -1;
    while ((n = read(fd, buf, 64)) > 0)
        for (i = 0; i < n; i++) {
            c = buf[i];
            if (c == ':' || c == '\n') {
                if (field == 2)
                    mine = v == uid;
                if (field == 5 && mine) {
                    path[len] = 0;
                    close(fd);
                    return len ? 0 : -1;
                }
                if (c == '\n') {
                    field = 0;
                    v = 0;
                    mine = 0;
                } else
                    field++;
                len = 0;
            } else if (field == 2)
                v = v * 10 + (c - '0');
            else if (field == 5 && len < PATHLEN - 1)
                path[len++] = c;
        }
    close(fd);
    return -1;
}

int pf_opendir(const char *path)
{
    return opendir(path);
}

int pf_readdir(int d, char *name)
{
    return readdir(d, name) > 0;
}

void pf_closedir(int d)
{
    close(d);
}

int pf_isdir(const char *path)
{
    struct stat st;
    if (stat(path, &st) < 0)
        return -1;
    return (st.st_mode & S_IFMT) == S_IFDIR;
}

long pf_filesize(const char *path)
{
    struct stat st;
    long size;
    if (stat(path, &st) < 0)
        return -1;
    size = st.st_sizehi;
    return (size << 16) + st.st_size;
}

int pf_mkdir(const char *path)
{
    return mkdir(path, 0755);
}

int pf_job(const char *job)
{
    return exec("/usr/bin/codemk", job);
}

void pf_error(int err, char *text)
{
    strerror_r(err, text, 40);
}
