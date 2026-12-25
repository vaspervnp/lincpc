// cpcrun.cpp - out of LinCPC and into a CPC program, a game for instance (plan item 224)
//
//      cpcrun FILE.dsk [PROGRAM]   a disc image on the SD card: its PROGRAM, or the one that starts it
//      cpcrun -l FILE.dsk          what is in it
//      cpcrun FILE.sna             a snapshot on the SD card
//      cpcrun FILE.bas|FILE.bin    a program on the SD card
//      cpcrun -d [PROGRAM]         the disc in the drive (PROGRAM: DISC if nothing is said)
//      cpcrun -t LINE              any line of BASIC
//      cpcrun                      to BASIC
//      cpcrun -a                   the card's AUTOEXEC.BAS put right (below)
//      -y: without asking      -n: only the line that BASIC would get
//
//      on the PC:   tools/mkblob.py sdk/cpcrun/go.asm build/cpcrun/go.h go
//                   tools/lcc.py sdk/cpcrun/cpcrun.cpp -o CPCRUN -I build/cpcrun
//
// The files are saved, everything that runs here ends, and the machine goes back to its firmware
// (go.asm), which starts BASIC with a line that is typed for the user:
//      |CD,"/games/elite.dsk":RUN"DISC"
// The SD card's commands are those of the M4 Board's ROM. A reset, or the power switch, brings
// LinCPC back as at any boot: nothing on the card is changed for this.
//
// One thing stands in the way of that. The board remembers the directory it is in when the CPC is
// reset, and a disc image is one: an AUTOEXEC.BAS with |CD,"LINCPC.DSK" looks for LinCPC inside the
// game. It wants |CD,"/LINCPC.DSK". Whoever has the first is told so, and -a puts the slash in.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>
#include "go.h"

enum { MT_M4FS = 5, NTERM = 4, GO_LINE = 16, LINE = 139, NDIR = 64 };
char g_go[go_size];
char g_line[LINE + 1];
char g_path[128];                       // the file as the card knows it: from its top
char g_dir[NDIR][13];                   // the files of a disc image
int g_ndir;

int desk_call(int address, int a, int b, int c, int d, int e);     // (the library's: a routine in memory)

int say(const char *what, const char *why)
{
    printf("cpcrun: %s%s\n", what, why);
    return 1;
}

int cannot(const char *file)            // what the system says of it
{
    char e[40];
    printf("cpcrun: %s: %s\n", file, strerror_r(errno, e, sizeof e));
    return 1;
}

void add(const char *s)                 // onto the line; one that is too long shows by its length
{
    int n = strlen(g_line);
    while (*s && n < LINE)
        g_line[n++] = *s++;
    g_line[n] = 0;
}

int upper(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

int same(const char *a, const char *b)  // capitals and small letters are the same
{
    while (*a && upper(*a) == upper(*b)) {
        a++;
        b++;
    }
    return upper(*a) == upper(*b);
}

int ends(const char *s, const char *ext)
{
    int n = strlen(s), m = strlen(ext);
    return n > m && same(s + n - m, ext);
}

const char *last_part(const char *s)    // what is behind the last slash
{
    const char *p = s;
    while (*s)
        if (*s++ == '/')
            p = s;
    return p;
}

// ---- where the file is on the SD card ----

int card_path(const char *file)         // -> g_path; 0 when the file is not on the card
{
    char here[64], b[64], dir[64];
    const char *name = last_part(file);
    int n = 0;
    if (!getcwd(here, sizeof here))
        return 0;
    if (name != file) {                 // (through its directory: the system knows what .. is)
        n = name - file;
        if (n >= sizeof dir)
            return 0;
        memcpy(dir, file, n);
        dir[n > 1 ? n - 1 : 1] = 0;     // (without its slash)
        if (chdir(dir) < 0)
            return 0;
    }
    n = getcwd(dir, sizeof dir) != 0;
    chdir(here);
    if (!n)
        return 0;
    for (int slot = 0; slot < 8; slot++) {
        if (sysinfo(SI_MOUNT, slot, b) < 0 || (!b[0] && !b[1]) || b[2] != MT_M4FS)
            continue;
        n = strlen(b + 10);
        if (!memcmp(dir, b + 10, n) && (!dir[n] || dir[n] == '/')) {
            strcpy(g_path, dir + n);
            if (strlen(g_path) + strlen(name) + 2 > sizeof g_path)
                return 0;
            if (strcmp(g_path, "/"))
                strcat(g_path, "/");
            strcat(g_path, name);
            return 1;
        }
    }
    return 0;
}

// ---- the card's AUTOEXEC.BAS ----

int word(const char *p)
{
    return p[0] | p[1] << 8;
}

// Is there a |CD whose name does not start at the top of the card, in the program as BASIC keeps it (which
// is what the board's ROM starts at power-on)? 0: no. 1: yes; with fix it is put right, -1: that failed.
int autoexec(int fix)
{
    char b[64], a[640];
    int slot, fd, n, at, len, sum = 0, i;
    for (slot = 0; slot < 8; slot++)
        if (sysinfo(SI_MOUNT, slot, b) >= 0 && (b[0] || b[1]) && b[2] == MT_M4FS)
            break;
    if (slot == 8)
        return 0;
    strcpy(a, b + 10);
    strcat(a, "/AUTOEXEC.BAS");
    strcpy(b, a);
    fd = open(b, O_RDONLY, 0);
    if (fd < 0)
        return 0;
    n = read(fd, a, sizeof a);
    close(fd);
    for (i = 0; i < 67; i++)
        sum += a[i];
    if (n < 134 || n == sizeof a || word(a + 67) != sum || a[18])       // (AMSDOS's header, a program in BASIC)
        return 0;
    for (at = 128; at + 4 < n && (len = word(a + at)); at += len)
        for (i = at + 4; i < at + len && i + 6 < n; i++)
            if (a[i] == '|' && a[i + 2] == 'C' && a[i + 3] == ('D' | 128) && a[i + 4] == ',' && a[i + 5] == '"' && a[i + 6] != '/') {
                if (!fix)
                    return 1;
                for (int k = n; k > i + 6; k--)
                    a[k] = a[k - 1];
                a[i + 6] = '/';
                a[at] = ++len;                  // the line's length, the program's, and the header's sum
                a[at + 1] = len >> 8;
                len = word(a + 24) + 1;
                a[24] = a[64] = len;
                a[25] = a[65] = len >> 8;
                for (sum = 0, i = 0; i < 67; i++)
                    sum += a[i];
                a[67] = sum;
                a[68] = sum >> 8;
                fd = open(b, O_WRONLY | O_TRUNC, 0);
                if (fd < 0)
                    return -1;
                i = write(fd, a, n + 1);
                close(fd);
                return i == n + 1 ? 1 : -1;
            }
    return 0;
}

// ---- a disc image: its directory ----

int is_dsk(const char *b)
{
    return !memcmp(b, "MV - CPC", 8) || !memcmp(b, "EXTENDED", 8);
}

void entry(const char *e)               // 32 bytes of the directory: a file's first part?
{
    char s[13];
    int i, n = 0;
    if (e[0] > 15 || e[12] || g_ndir == NDIR)
        return;
    for (i = 1; i < 12; i++) {
        int c = e[i] & 127;
        if (c < 32)
            return;
        if (i == 9 && c != ' ')
            s[n++] = '.';
        if (c != ' ')
            s[n++] = c;
    }
    s[n] = 0;
    for (i = 0; i < g_ndir; i++)
        if (!strcmp(g_dir[i], s))
            return;
    if (n)
        strcpy(g_dir[g_ndir++], s);
}

int read_dir(const char *file)          // the image's directory -> g_dir: 0, or 1 with the reason said
{
    char head[256], sec[128];
    unsigned at = 256, size[4];
    int fd = open(file, O_RDONLY, 0), t, i, k, n, first;
    if (fd < 0) {
        return cannot(file);
    }
    if (read(fd, head, 256) != 256 || !is_dsk(head)) {
        close(fd);
        return say(file, " is not a disc image");
    }
    int ext = head[0] == 'E';
    for (t = 0; t < 3; t++) {           // the track where the directory is: 0, 1 or 2, as the sectors' numbers say
        size[0] = ext ? (head[0x34 + t * head[0x31]] & 255) << 8 : (head[0x33] & 255) << 8 | (head[0x32] & 255);
        if (lseek(fd, at) < 0 || read(fd, sec, 128) != 128 || memcmp(sec, "Track-Info", 10))
            break;
        first = 255;
        n = sec[0x15];
        for (i = 0; i < n && i < 13; i++)
            if (sec[0x1A + i * 8] < first)
                first = sec[0x1A + i * 8];
        k = first == 0xC1 ? 0 : first == 0x41 ? 2 : first == 1 ? 1 : -1;
        if (k == t) {
            for (int s = 0; s < 4; s++) {       // its four sectors, wherever they are in the track
                unsigned pos = at + 256;
                for (i = 0; i < n && sec[0x1A + i * 8] != first + s; i++)
                    pos += ext ? sec[0x1E + i * 8] | sec[0x1F + i * 8] << 8 : 512;
                if (i == n || lseek(fd, pos) < 0 || read(fd, head, 256) != 256)
                    break;
                for (i = 0; i < 8; i++)
                    entry(head + i * 32);
                if (read(fd, head, 256) != 256)
                    break;
                for (i = 0; i < 8; i++)
                    entry(head + i * 32);
            }
            break;
        }
        if (k < t)
            break;
        at += size[0];
    }
    close(fd);
    return 0;
}

const char *starter()                   // the program that starts a disc: DISC, else the only one in BASIC, else
{                                       // the first in BASIC, else the first in machine code
    const char *best = 0;
    int p = 0;
    for (int i = 0; i < g_ndir; i++) {
        const char *s = g_dir[i];
        int q = same(s, "DISC.BAS") || same(s, "DISC") || same(s, "DISC.BIN") || same(s, "DISK.BAS") || same(s, "DISK") ? 4
                : ends(s, ".BAS") ? 3 : ends(s, ".BIN") ? 2 : !strchr(s, '.') ? 1 : 0;
        if (q > p) {
            p = q;
            best = s;
        }
    }
    return best;
}

const char *in_dir(const char *s)       // file s of the image, with its extension if that was left out
{
    char b[13];
    int k = strlen(s);
    for (int i = 0; i < g_ndir; i++)
        if (same(g_dir[i], s))
            return g_dir[i];
    for (int i = 0; i < g_ndir; i++) {
        strcpy(b, g_dir[i]);
        if (b[k] == '.') {
            b[k] = 0;
            if (same(b, s))
                return g_dir[i];
        }
    }
    return 0;
}

int list()
{
    for (int i = 0; i < g_ndir; i++)
        printf("%s\n", g_dir[i]);
    if (!g_ndir)
        return say("no files AMSDOS could read are in it", "");
    return 0;
}

// ---- the line ----

int dsk(const char *file, const char *prog)
{
    const char *p;
    if (read_dir(file))
        return 1;
    if (!g_ndir)
        return say(file, " has no files AMSDOS could read: only a drive can start it");
    p = prog ? in_dir(prog) : starter();
    if (!p)
        return say(prog ? prog : file, prog ? " is not in it: cpcrun -l shows what is" : ": say which (cpcrun -l shows them)");
    add("|CD,\"");
    add(g_path);
    add("\":RUN\"");
    add(p);
    return 0;
}

int make_line(const char *file, const char *prog)
{
    struct stat st;
    if (stat(file, &st) < 0) {
        return cannot(file);
    }
    if (!card_path(file))
        return say(file, " is not on the SD card (/mnt): BASIC does not see it");
    if (ends(file, ".dsk"))
        return dsk(file, prog);
    if (ends(file, ".sna")) {
        add("a$=\"");                    // (the board's ROM sends the name as it is, and the board wants
        add(g_path);                    // a NUL behind it)
        add("\"+CHR$(0):|SNA,@a$");
        return 0;
    }
    if (!ends(file, ".bas") && !ends(file, ".bin"))
        return say(file, ": .dsk, .sna, .bas or .bin is what BASIC can start");
    prog = last_part(g_path);           // /games/x.bas: |CD,"/games":RUN"x.bas
    int n = prog - g_path;
    g_path[n > 1 ? n - 1 : 0] = 0;
    add("|CD,\"");
    add(*g_path ? g_path : "/");
    add("\":RUN\"");
    add(last_part(file));
    return 0;
}

int asked(const char *question)
{
    printf("%s", question);
    return read(0, g_path, sizeof g_path) > 0 && upper(g_path[0]) == 'Y';
}

int main(int argc, char **argv)
{
    int yes = 0, dry = 0, i = 1, bad = 0, tty;
    char kind = 0, c;
    for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++)
        for (const char *p = argv[i] + 1; *p; p++) {
            c = *p;
            if (c == 'y')
                yes = 1;
            else if (c == 'n')
                dry = 1;
            else if (c == 'd' || c == 't' || c == 'l' || c == 'a')
                kind = c;
            else
                bad = 1;
        }
    if (bad || ((kind == 't' || kind == 'l') && i == argc)) {
        printf("usage: cpcrun [-y] [-n] FILE.dsk [PROGRAM] | FILE.sna | FILE.bas | FILE.bin\n"
               "       cpcrun [-y] [-n] -d [PROGRAM] | -t 'LINE OF BASIC' |\n"
               "       cpcrun -l FILE.dsk | -a\n");
        return 2;
    }
    if (kind == 'l')
        return read_dir(argv[i]) || list();
    if (kind == 'a') {
        i = autoexec(1);
        printf("AUTOEXEC.BAS: %s\n", i < 0 ? "could not be written" : i ? "now |CD,\"/..." : "nothing to put right");
        return i < 0;
    }
    if (kind == 't')
        for (; i < argc; i++) {
            add(argv[i]);
            if (i + 1 < argc)
                add(" ");
        }
    else if (kind == 'd') {
        add("|DISC:RUN\"");
        add(i < argc ? argv[i] : "DISC");
    } else if (i < argc && make_line(argv[i], i + 1 < argc ? argv[i + 1] : 0))
        return 1;
    if (strlen(g_line) >= LINE)
        return say("the line for BASIC is too long", "");
    if (dry) {
        printf("%s\n", g_line);
        return 0;
    }
    // it takes the machine from everybody: the console has a reset button anyway, a terminal has not
    tty = ioctl(0, TIOCGTTY, 0);
    if (geteuid() && (tty < 0 || tty >= NTERM))
        return say("only at the machine itself, or as root", "");
    if (!yes) {
        printf("The files are saved and everything that runs here ends. A reset brings LinCPC back.\n");
        if (autoexec(0))
            printf("(But AUTOEXEC.BAS will look for it in the game's directory: cpcrun -a puts that right.)\n");
        if (!asked("Leave LinCPC? [y/N] "))
            return 1;
    }
    // (without an M4 Board it is a file on the disc in drive A: LinCPC's own must be in until this is done)
    printf("Saving...\n");
    if (sync() < 0) {
        cannot("the files are not saved");
        if (yes || !asked("Leave all the same? [y/N] "))
            return 1;
    }
    if (!yes && kind == 'd') {
        printf("Put the disc in drive A, then press RETURN. ");
        read(0, g_path, sizeof g_path);
    }
    memcpy(g_go, go_code, go_size);
    strcpy(g_go + GO_LINE, g_line);
    // where it runs: base RAM's third quarter, and not where it lies now
    unsigned a = (unsigned)g_go, to = a < 0x9000 ? 0x9800 : 0x8000;
    for (i = 0; i < go_nrel; i++)
        g_go[go_rel[i]] += to >> 8;
    msleep(200);                        // (the card's own work done, the drive's motor off)
    desk_call((int)a, 0, 0, 0, 0, 0);   // (it does not come back)
    return 1;
}
