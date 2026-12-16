// lang.cpp - other languages in the console: loads the kernel's language module (plan item 48)
//
//      lang                    every pack installed (/usr/share/lang/*.lp): what /etc/rc does
//      lang PACK ...           these, in this order (greek latin1 latin2)
//      lang -l                 the packs installed
//      lang off                the module goes (what is on the screen shows as ?)
//
//      on the PC:   tools/lcc.py sdk/lang/lang.cpp -o LANG --pages 40
//
// The console is UTF-8. A pack (tools/mkfont.py, from WOFF2 fonts) has the 8x8 glyphs of a
// language's characters and its keyboard layout; CTRL+SPACE goes through the layouts of the
// packs that are on, and English after the last (the status bar says which). The messages of
// the system stay in English.
//
// The module is kernel code (/usr/lib/lang/kmod.bin, built from src/lang/kmod.asm) followed by
// the data of the packs: their code points sorted, the glyphs in the same order, the layouts.
// The kernel gives it a run of pages (system call 60, lang_sys); lang adds the page it got to
// the addresses in the code that kmod.bin lists, fills in where the data is, copies it all
// there and switches it on. Root only: it is code the kernel runs.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

const char *g_dir = "/usr/share/lang";
const char *g_mod = "/usr/lib/lang/kmod.bin";
enum { MAXP = 6, MAXG = 600 };

char *g_code;                           // the module's code
int g_csize, g_nrel;
unsigned *g_rel;
char *g_pack[MAXP];                     // the packs as read
int g_plen[MAXP], g_np;
char g_names[MAXP][16];
unsigned *g_cp;                         // the glyphs of all of them: code point and where it is
char **g_gl;
int g_ng;

int fail(const char *what, const char *name)
{
    printf("lang: %s%s\n", what, name);
    return 1;
}

// the whole of a file, or NULL
char *slurp(const char *path, int *len)
{
    int fd = open(path, O_RDONLY, 0);
    if (fd < 0)
        return 0;
    struct stat st;
    if (stat(path, &st) < 0 || st.st_sizehi || st.st_size > 16000) {
        close(fd);
        return 0;
    }
    int n = st.st_size;
    char *p = malloc(n + 1);
    if (!p || read(fd, p, n) != n) {
        close(fd);
        return 0;
    }
    close(fd);
    *len = n;
    return p;
}

unsigned u16(const char *p)
{
    return (unsigned char)p[0] | ((unsigned char)p[1] << 8);
}

int addpack(const char *name)
{
    char path[48];
    if (g_np == MAXP)
        return fail("too many packs: ", name);
    if (strlen(name) > 12)
        return fail("no pack ", name);
    strcpy(path, g_dir);
    strcat(path, "/");
    strcat(path, name);
    if (!strchr(name, '.'))
        strcat(path, ".lp");
    int n;
    char *p = slurp(path, &n);
    if (!p)
        return fail("no pack ", path);
    if (n < 8 || p[0] != 'L' || p[1] != 'P' || p[2] != 1)
        return fail("not a language pack: ", path);
    strcpy(g_names[g_np], name);
    g_pack[g_np] = p;
    g_plen[g_np++] = n;
    return 0;
}

// every *.lp of the directory, in the order of their names
int allpacks(int list)
{
    char names[MAXP][16];
    char name[16];
    int k = 0;
    int d = opendir(g_dir);
    if (d < 0)
        return list ? 0 : fail("no packs in ", g_dir);
    while (readdir(d, name)) {
        int l = strlen(name);
        if (l > 3 && !strcmp(name + l - 3, ".lp") && k < MAXP) {
            name[l - 3] = 0;
            int i = k++;
            while (i > 0 && strcmp(names[i - 1], name) > 0) {
                strcpy(names[i], names[i - 1]);
                i--;
            }
            strcpy(names[i], name);
        }
    }
    close(d);
    if (list) {
        for (int i = 0; i < k; i++)
            printf("%s\n", names[i]);
        if (!k)
            printf("lang: no packs (cpk install lang-greek, lang-latin1, lang-latin2)\n");
        return 0;
    }
    if (!k)
        return fail("no packs in ", g_dir);
    for (int i = 0; i < k; i++)
        if (addpack(names[i]))
            return 1;
    return 0;
}

// the glyphs of all packs, sorted by code point; a character two packs have comes once
int glyphs()
{
    for (int k = 0; k < g_np; k++) {
        char *p = g_pack[k];
        int n = u16(p + 5);
        char *g = p + 7;
        for (int i = 0; i < n; i++, g += 10) {
            unsigned cp = u16(g);
            int j = g_ng;
            int dup = 0;
            while (j > 0 && g_cp[j - 1] >= cp) {
                if (g_cp[j - 1] == cp) {
                    dup = 1;
                    break;
                }
                j--;
            }
            if (dup)
                continue;
            if (g_ng == MAXG)
                return fail("too many characters", "");
            for (int m = g_ng; m > j; m--) {
                g_cp[m] = g_cp[m - 1];
                g_gl[m] = g_gl[m - 1];
            }
            g_cp[j] = cp;
            g_gl[j] = g + 2;
            g_ng++;
        }
    }
    return 0;
}

// the blob, 128 bytes at a time to the kernel
char g_buf[128];
int g_fill;
unsigned g_at;                          // where in the run the buffer goes

int flush()
{
    if (g_fill && lang_sys(1, g_buf, g_at, g_fill) < 0)
        return 1;
    g_at += g_fill;
    g_fill = 0;
    return 0;
}

int put(const char *p, int n)
{
    while (n--) {
        g_buf[g_fill++] = *p++;
        if (g_fill == 128 && flush())
            return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "-l"))
        return allpacks(1);
    if (argc > 1 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
        printf("usage: lang [PACK ...]   the console's languages: all installed, or these\n"
               "       lang -l           the packs installed\n"
               "       lang off          none\n"
               "CTRL+SPACE: the keyboard's next language\n");
        return 0;
    }
    if (geteuid())
        return fail("only root loads languages", "");
    if (argc > 1 && !strcmp(argv[1], "off")) {
        lang_sys(3, 0, 0, 0);
        return 0;
    }
    if (argc > 1) {
        for (int i = 1; i < argc; i++)
            if (addpack(argv[i]))
                return 1;
    } else if (allpacks(0))
        return 1;
    int n;
    char *m = slurp(g_mod, &n);
    if (!m || n < 7 || m[0] != 'L' || m[1] != 'M' || m[2] != 1)
        return fail("no module ", g_mod);
    g_csize = u16(m + 3);
    g_nrel = u16(m + 5);
    g_code = m + 7 + 2 * g_nrel;
    // linked to the kernel's addresses: built for this one? (its stamp at +15, the kernel's at
    // #0040, tools/kstamp.py; a kernel older than the stamp would take any module)
    if (g_code[15] != 'K' || g_code[16] != 'S' || u16(g_code + 17) != u16((const char *)0x40))
        return fail(g_mod, " was built for another kernel: install the lang package of this system");
    g_cp = (unsigned *)malloc(2 * MAXG);
    g_gl = (char **)malloc(2 * MAXG);
    if (!g_cp || !g_gl)
        return fail("no memory", "");
    if (glyphs())
        return 1;
    // the layouts: each pack's tag, then what follows its glyphs
    unsigned lays = 0;
    for (int k = 0; k < g_np; k++)
        lays += 2 + g_plen[k] - 7 - 10 * u16(g_pack[k] + 5);
    unsigned total = g_csize + 10 * (unsigned)g_ng + lays;
    int pages = (int)((total + 255) >> 8);
    int base = lang_sys(0, 0, 0, pages << 8);
    if (base == -1)
        return fail("no memory for the module", "");
    int page = ((unsigned)base >> 8) - 0x40;
    for (int i = 0; i < g_nrel; i++)
        g_code[u16(m + 7 + 2 * i)] += page;
    unsigned cps = base + g_csize;
    unsigned gly = cps + 2 * g_ng;
    unsigned lay = gly + 8 * g_ng;
    char *h = g_code + 19;            // (after the entries and the stamp)
    h[0] = g_ng;  h[1] = g_ng >> 8;
    h[2] = cps;   h[3] = cps >> 8;
    h[4] = gly;   h[5] = gly >> 8;
    h[6] = lay;   h[7] = lay >> 8;
    h[8] = g_np;
    if (put(g_code, g_csize))
        return fail("the kernel took no module", "");
    for (int i = 0; i < g_ng; i++) {
        char c[2];
        c[0] = g_cp[i];
        c[1] = g_cp[i] >> 8;
        put(c, 2);
    }
    for (int i = 0; i < g_ng; i++)
        put(g_gl[i], 8);
    for (int k = 0; k < g_np; k++) {
        char *p = g_pack[k];
        int skip = 7 + 10 * u16(p + 5);
        put(p + 3, 2);
        put(p + skip, g_plen[k] - skip);
    }
    if (flush())
        return fail("the kernel took no module", "");
    if (lang_sys(2, 0, 0, 0) < 0)
        return fail(errno == ENOEXEC ? "the module was built for another kernel: install the lang package of this system"
                    : "no memory for the terminals' second bytes", "");
    printf("lang:");
    for (int k = 0; k < g_np; k++)
        printf(" %s", g_names[k]);
    printf(" (%d characters, %d pages; CTRL+SPACE: the keyboard)\n", g_ng, pages);
    return 0;
}
