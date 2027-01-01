// sbwrite.h - the program that the SuperBASIC compiler makes (sbc.cpp, plan item 240): the runtime out of sbrt
// (tools/mksbrt.py says what that is), with the machine code behind its last part but one and the data behind the last
#ifndef SBWRITE_H
#define SBWRITE_H

int g_rt, g_op;                         // sbrt, the program
char g_ob[128], g_ib[128], g_nbuf[64];
int g_on_, g_in, g_iat, g_nin, g_nat;
long g_size;
unsigned g_pool, g_len, g_ends[4];      // sbrt's head: where the pool is, how long all but two parts is, their tables' ends
unsigned g_h[4];                        // a part's head: its size, zeros behind it, its two tables

void oflush()
{
    if (g_on_ && write(g_op, g_ob, g_on_) != g_on_)
        fail(R_FILE);
    g_size += g_on_;
    g_on_ = 0;
}

void o1(int v)
{
    if (g_on_ == 128)
        oflush();
    g_ob[g_on_++] = v;
}

void ow(unsigned v) { o1(v); o1(v >> 8); }

void obytes(const char *p, unsigned n)
{
    unsigned k;
    while (n) {
        if (g_on_ == 128)
            oflush();
        k = 128 - g_on_;
        if (k > n)
            k = n;
        memcpy(g_ob + g_on_, p, k);
        g_on_ += k;
        p += k;
        n -= k;
    }
}

void owords(const unsigned *p, int n)
{
    while (n--)
        ow(*p++);
}

void part(int fd, unsigned n)           // n bytes of a file, as they are
{
    char b[128];
    int k;
    while (n) {
        k = read(fd, b, n < 128 ? n : 128);
        if (k <= 0)
            fail(E_READ);
        obytes(b, k);
        n -= k;
    }
}

unsigned rword(int fd)
{
    if (read(fd, g_word, 2) != 2)
        fail(E_READ);
    return getw(g_word);
}

void open_runtime()                     // before the code is made: where it will be
{
    char h[4];
    int k;
    const char *name = "/usr/share/sb/sbrt";
#ifdef PC
    if (getenv("SBRT"))
        name = getenv("SBRT");
#endif
    g_rt = open(name, O_RDONLY, 0);
    if (g_rt < 0 || read(g_rt, h, 4) != 4 || memcmp(h, "SBR1", 4)) {
        printf("sbc: %s is not there\n", name);
        exit(1);
    }
    g_pool = rword(g_rt);
    g_len = rword(g_rt);
    for (k = 0; k < 4; k++)
        g_ends[k] = rword(g_rt);
    lseekl(g_rt, 16L + g_len);          // the part of the machine code
    for (k = 0; k < 4; k++)
        g_h[k] = rword(g_rt);
    g_base = g_h[0];
    g_rend[0] = g_ends[0];
    g_rend[1] = g_ends[1];
}

int next_note()                         // the next note, -1: there is none
{
    if (g_nat >= g_nin) {
        g_nin = read(g_fn, g_nbuf, 64);
        g_nat = 0;
        if (g_nin <= 0)
            return -1;
    }
    g_nat += 2;
    return getw(g_nbuf + g_nat - 2);
}

int cbyte()
{
    if (g_iat >= g_in) {
        g_in = read(g_fc, g_ib, 128);
        g_iat = 0;
        if (g_in <= 0)
            fail(E_READ);
    }
    return g_ib[g_iat++] & 255;
}

void notes_again()
{
    lseekl(g_fn, 0L);
    g_nin = g_nat = 0;
}

void relocations(int t)                 // the notes of one kind as a table: distances (src/k1/exec.asm)
{
    unsigned left = g_notes, end = g_ends[t], d, at;
    notes_again();
    while (left--) {
        at = next_note();
        if ((at >> 14 == 2) != t)
            continue;
        at = g_base + (at & 0x3FFF);
        d = (at - end) & 0xFFFF;
        while (d >= 255) {
            o1(255);
            d -= 255;
        }
        o1(d);
        end = at + 2;
    }
}

void write_program(const char *name)
{
    unsigned at = 0, left = g_notes, n, w, filled = g_mtop, start = nrt_size, size;
    int k;
    unlink(name);
    g_op = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (g_op < 0)
        fail(R_FILE);
    lseekl(g_rt, 16L);
    part(g_rt, g_len);
    // the part with the machine code
    for (k = 0; k < 4; k++)
        rword(g_rt);
    ow(g_base + co);
    ow(0);
    ow(g_h[2] + g_rlen[0]);
    ow(g_h[3] + g_rlen[1]);
    part(g_rt, g_base);
    lseekl(g_fc, 0L);
    notes_again();
    n = left ? next_note() : 0xFFFF;
    while (at < co) {
        if (!left || at != (n & 0x3FFF)) {
            o1(cbyte());
            at++;
            continue;
        }
        w = cbyte();
        w |= (unsigned)cbyte() << 8;
        ow(n >> 14 == 2 ? w + g_pool : n >> 14 ? code_of(w) + g_base : w + g_base);
        at += 2;
        n = --left ? next_note() : 0xFFFF;
    }
    part(g_rt, g_h[2]);
    relocations(0);
    part(g_rt, g_h[3]);
    relocations(1);
    // the part with the data
    while (filled && !g_prog[filled - 1])
        filled--;
    size = 18 + 4 * g_ninc + 9 * g_nsym + 6 * g_nlab + 2 * g_nline + filled;
    if (size > IMAGE_ROOM)
        fail(E_LARGE);
    for (k = 0; k < 4; k++)
        g_h[k] = rword(g_rt);
    ow(g_h[0] + size);
    ow(0);
    ow(g_h[2]);
    ow(g_h[3]);
    part(g_rt, g_h[0]);
    ow(g_ptop); ow(g_mtop); ow(g_dbase); ow(g_nline); ow(g_nsym); ow(g_nlab); ow(g_ninc); ow(filled); ow(start);
    owords(g_incat, g_ninc);
    owords(g_incn, g_ninc);
    obytes(g_skind, g_nsym);
    obytes(g_stype, g_nsym);
    obytes(g_scap, g_nsym);
    owords(g_saddr, g_nsym);
    owords(g_sd1, g_nsym);
    owords(g_sd2, g_nsym);
    owords(g_lpos, g_nlab);
    owords(g_laddr, g_nlab);
    for (k = 0; k < g_nlab; k++)
        ow(code_of(g_lpos[k]));
    lseekl(g_fl, 0L);
    part(g_fl, 2 * g_nline);
    obytes(g_prog, filled);
    part(g_rt, g_h[2] + g_h[3]);
    oflush();
    close(g_op);
}

int temp(int c)                         // a file of /tmp, for writing and reading
{
    g_tf[strlen(g_tf) - 1] = c;
    return open(g_tf, O_RDWR | O_CREAT | O_TRUNC, 0600);
}

void temps_away()
{
    for (int k = 0; k < 3; k++) {
        g_tf[strlen(g_tf) - 1] = "cnl"[k];
        unlink(g_tf);
    }
}

int main(int argc, char **argv)
{
    char name[64];
    const char *file = argc > 1 ? argv[1] : 0;
    int n;
    if (!file || argc > 3 || file[0] == '-' || strlen(argv[argc - 1]) > 60) {
        printf("usage: sbc FILE.SB [NAME]   (makes the program NAME of a SuperBASIC program)\n");
        return 2;
    }
    if (argc == 3)
        strcpy(name, argv[2]);
    else {                              // FILE without its ending
        strcpy(name, file);
        for (n = strlen(name); n && name[n - 1] != '.' && name[n - 1] != '/'; n--)
            ;
        if (!n || name[n - 1] == '/' || !name[n]) {
            printf("sbc: a name for the program?\n");
            return 2;
        }
        name[n - 1] = 0;
    }
    prec_init();
    kw_index();
#ifndef PC
    stackguard();
#endif
    open_runtime();
    strcpy(g_tf, "/tmp/.sbc");
    itoa(getpid(), g_tf + 9);
    strcat(g_tf, "x");
    konsts();
    if (setjmp(g_jmp)) {
        temps_away();
        if (g_err == R_FILE)
            printf("sbc: there is no room for it\n");
        else
            printf("%s in line %d\n", g_err >= 50 ? g_rmsg[g_err - 50] : g_cmsg[g_err], srcline(g_errline));
        return 1;
    }
    load(file, 0);
    g_mtop = g_dbase = g_ptop < 16 ? 16 : g_ptop;
    char *p = g_prog;
    for (g_line = 0; g_line < g_nline; g_line++)
        p = declare(p) + 1;
    link();
    g_fc = temp('c');
    g_fn = temp('n');
    g_fl = temp('l');
    if (g_fl < 0)
        fail(R_FILE);
    targets();
    compile();
    write_program(name);
    temps_away();
    printf("%s: %u bytes of machine code, %d lines, a file of %uK\n", name, co - nrt_size, g_nline, (unsigned)(g_size >> 10) + 1);
    return 0;
}
#endif
