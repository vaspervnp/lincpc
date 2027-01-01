// net.h - the site of LinCPC as an Amstrad speaks with it (plan item 209): community.cpp, deskcomm.cpp
//
// Plain http, because the M4 Board has no TLS, so nothing secret may travel. The person gets a code
// from the site in a browser and types it here once; what is sent is a hash that finds the code. Both
// sides then make a key of the code and a number of the server's, and each request that is somebody's
// is signed with it and counted (docs/COMMUNITY.md has the protocol, web/ the other side of it).
//
// The site is http://lincpc.revive8bit.com, or the address in /etc/community. Who one is here lies in
// ~/.community, which only its owner may read: the number of this machine, the count, the key, the name.
#ifndef COMMUNITY_NET_H
#define COMMUNITY_NET_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#define SHA_ASM
#include "../crypto/sha256.h"
#include "../desk/crc.h"
#include "../desk/util.h"
#include <http.h>

enum { CM_HEAD = 640, CM_PIECE = 512, CM_LINE = 128 };
#define cm_part ((char *)sha256_work)   // pieces of a file on their way: nothing is hashed meanwhile

char cm_site[64];                       // http://host, without a / at its end
char cm_file[64];                       // ~/.community
char cm_id[8], cm_user[20];             // cm_user[0]: somebody is logged in here
unsigned char cm_key[32];
unsigned long cm_count;
struct http cm_h;
char cm_say[CM_LINE];                   // what went wrong, or the first line of an answer
char cm_t[256];                         // for a short while

void cm_step(long done, long all);      // the program's: how far a file is

// ---- small things --------------------------------------------------------------------------------
char *cm_num(char *to, unsigned long n) // n in figures; what is behind it
{
    char t[12];
    int i = 0;
    do {
        t[i++] = '0' + (int)(n % 10);
        n /= 10;
    } while (n);
    while (i)
        *to++ = t[--i];
    *to = 0;
    return to;
}

void cm_hex(char *to, const unsigned char *b, int n)
{
    for (int i = 0; i < n; i++) {
        *to++ = "0123456789abcdef"[b[i] >> 4];
        *to++ = "0123456789abcdef"[b[i] & 15];
    }
    *to = 0;
}

int cm_digit(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 87 : -1; }

void cm_clean(char *s)                  // what comes from the network is shown, never obeyed
{
    for (; *s; s++)
        if ((*s < 32 && *s != '\t') || *s == 127)
            *s = '?';
}

char *cm_field(char *s, int n)          // the n-th field of a line, its fields parted by tabs: cut out in place
{
    while (n-- && *s) {
        while (*s && *s != '\t')
            s++;
        if (*s)
            s++;
    }
    char *e = s;
    while (*e && *e != '\t')
        e++;
    *e = 0;
    return s;
}

int cm_fail(const char *why)
{
    strcpy(cm_say, why);
    return -1;
}

// ---- who one is ----------------------------------------------------------------------------------
void cm_init()
{
    strcpy(cm_site, "http://lincpc.revive8bit.com");
    int fd = open("/etc/community", O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, cm_t, 62);
    if (fd >= 0)
        close(fd);
    for (int i = 0; i < n; i++)
        if (cm_t[i] <= ' ')
            n = i;
    if (n > 7) {
        cm_t[n - (cm_t[n - 1] == '/')] = 0;
        strcpy(cm_site, cm_t);
    }
    u_home(cm_file);
    strcat(cm_file, cm_file[1] ? "/.community" : ".community");
    cm_user[0] = 0;
    fd = open(cm_file, O_RDONLY, 0);
    n = fd < 0 ? 0 : read(fd, cm_t, 120);
    if (fd >= 0)
        close(fd);
    cm_t[n > 0 ? n : 0] = 0;
    char *f[4];
    int k = 0;
    for (char *p = cm_t; *p && k < 4; k++) {
        f[k] = p;
        while (*p > ' ')
            p++;
        if (*p)
            *p++ = 0;
    }
    if (k < 4 || strlen(f[0]) > 7 || strlen(f[2]) != 64 || strlen(f[3]) > 16)
        return;
    strcpy(cm_id, f[0]);
    cm_count = atol(f[1]);
    for (int i = 0; i < 32; i++)
        cm_key[i] = cm_digit(f[2][2 * i]) << 4 | cm_digit(f[2][2 * i + 1]);
    strcpy(cm_user, f[3]);
}

void cm_keep()                          // into ~/.community, for its owner's eyes only
{
    char *p = cm_t;
    strcpy(p, cm_id);
    p += strlen(p);
    *p++ = ' ';
    p = cm_num(p, cm_count);
    *p++ = ' ';
    cm_hex(p, cm_key, 32);
    p += 64;
    *p++ = ' ';
    strcpy(p, cm_user);
    p += strlen(p);
    *p++ = '\n';
    int fd = open(cm_file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return;
    chmod(cm_file, 0600);
    write(fd, cm_t, p - cm_t);
    close(fd);
    memset(cm_t, 0, sizeof cm_t);
}

void cm_forget()
{
    unlink(cm_file);
    cm_user[0] = 0;
    memset(cm_key, 0, 32);
}

struct sha256 cm_sha;

void cm_hash(const char *a, const char *b, unsigned char *out)
{
    sha256_init(&cm_sha);
    sha256_add(&cm_sha, (unsigned char *)a, strlen(a));
    sha256_add(&cm_sha, (unsigned char *)b, strlen(b));
    sha256_done(&cm_sha, out);
}

void cm_sign(const char *text, char *hex)       // HMAC-SHA-256 with the key, its first 32 digits
{
    unsigned char pad[64], d[32];
    for (int k = 0; k < 2; k++) {
        memset(pad, k ? 0x5c : 0x36, 64);
        for (int i = 0; i < 32; i++)
            pad[i] ^= cm_key[i];
        sha256_init(&cm_sha);
        sha256_add(&cm_sha, pad, 64);
        if (k)
            sha256_add(&cm_sha, d, 32);
        else
            sha256_add(&cm_sha, (unsigned char *)text, strlen(text));
        sha256_done(&cm_sha, d);
    }
    cm_hex(hex, d, 16);
}

// ---- requests ------------------------------------------------------------------------------------
int cm_broken;                          // the other side takes no more: nothing else is tried

int cm_put(const char *p, int n)        // all of it to the socket: 0, or -1
{
    while (n > 0 && !cm_broken) {
        int k = write(cm_h.fd, p, n);
        if (k <= 0) {
            cm_broken = 1;
            break;
        }
        p += k;
        n -= k;
    }
    return -cm_broken;
}

int cm_puts(const char *s) { return cm_put(s, strlen(s)); }

int cm_line(char *to, int n)            // a line of the answer's body, without what a terminal would obey; -1: the end
{
    int k = 0, c = -1;
    while (cm_h.left && (c = http_byte(&cm_h)) >= 0) {
        if (cm_h.left > 0)
            cm_h.left--;
        if (c == '\n')
            break;
        if (k < n - 1)
            to[k++] = c;
    }
    to[k] = 0;
    cm_clean(to);
    return k || c == '\n' ? k : -1;
}

int cm_bad(int r)                       // what an answer that is none, or a refusal, is in words; r is given back
{
    if (r < 0)
        strcpy(cm_say, http_error(r));
    else if (cm_line(cm_say, CM_LINE) <= 0)
        strcpy(cm_say, http_error(r));
    http_close(&cm_h);
    return r;
}

int cm_get(const char *path)            // GET: the answer's status, its body to be read; other than 200: cm_say has why
{
    char url[164];
    strcpy(url, cm_site);
    strcat(url, path);
    int r = http_open(&cm_h, url);
    return r == 200 ? r : cm_bad(r);
}

int cm_once(const char *path, const char *head, int nhead, int fd, long flen, int sign)
{
    char host[64], p[100], a[4], num[12], c[4], *q;
    int port, r, n;
    long left;
    r = http_url(cm_site, host, &port, p);
    if (r)
        return r;
    if (sign) {                         // the bytes are counted into the signature: CRC-32
        cr_begin();
        cr_add(head, nhead);
        if (fd >= 0) {
            lseek(fd, 0);
            for (left = flen; left > 0; left -= n) {
                n = read(fd, cm_part, CM_PIECE);
                if (n <= 0)
                    return cm_fail("the file cannot be read");
                cr_add(cm_part, n);
            }
        }
        cr_end(c);
        for (n = 0; n < 2; n++) {       // (its high byte first)
            r = c[n];
            c[n] = c[3 - n];
            c[3 - n] = r;
        }
        cm_count++;
        cm_keep();                      // (before it is sent: a number is never used twice)
        strcpy(cm_t, "POST ");
        strcat(cm_t, path);
        strcat(cm_t, " ");
        q = cm_num(cm_t + strlen(cm_t), cm_count);
        *q++ = ' ';
        q = cm_num(q, flen + nhead);
        *q++ = ' ';
        cm_hex(q, (unsigned char *)c, 4);
        cm_sign(cm_t, cm_t + 200);
    }
    for (q = host; (*q >= '0' && *q <= '9') || *q == '.'; q++)
        ;
    if (!*q)
        for (q = host, n = 0; n < 4; n++) {
            a[n] = atoi(q);
            while (*q && *q++ != '.')
                ;
        }
    else if (resolve(host, a) < 0)
        return HTTP_EHOST;
    cm_h.fd = socket(SOCK_STREAM);
    if (cm_h.fd < 0)
        return HTTP_ENET;
    socktimeout(cm_h.fd, 1500);         // 30 seconds without a byte: it is gone
    if (connect(cm_h.fd, a, port) < 0) {
        http_close(&cm_h);
        return HTTP_ECONN;
    }
    cm_broken = 0;
    cm_puts("POST ");
    cm_puts(path);
    cm_puts(" HTTP/1.0\r\nHost: ");
    cm_puts(host);
    cm_puts("\r\nUser-Agent: LinCPC\r\nConnection: close\r\nContent-Length: ");
    cm_num(num, flen + nhead);
    cm_puts(num);
    if (sign) {
        cm_puts("\r\nDevice: ");
        cm_puts(cm_id);
        cm_num(num, cm_count);
        cm_puts(" ");
        cm_puts(num);
        cm_puts(" ");
        cm_puts(cm_t + 200);
    }
    cm_puts("\r\n\r\n");
    r = cm_put(head, nhead);
    if (fd >= 0) {
        lseek(fd, 0);
        for (left = flen; left > 0 && !r; left -= n) {
            cm_step(flen - left, flen);
            n = read(fd, cm_part, CM_PIECE);
            if (n <= 0)
                return cm_fail("the file cannot be read");
            r = cm_put(cm_part, n);
        }
        cm_step(flen, flen);
    }                                   // (a server that has enough of it answers and closes: read what it says)
    cm_h.n = cm_h.at = 0;
    cm_h.length = -1;
    if (http_line(&cm_h, cm_t, 128) < 12 || memcmp(cm_t, "HTTP/1.", 7))
        return HTTP_EPROTO;
    cm_h.status = atoi(cm_t + 9);
    while (http_line(&cm_h, cm_t, 128) > 0)
        if (http_is(cm_t, "content-length:"))
            cm_h.length = atol(cm_t + 15);
    cm_h.left = cm_h.length;
    return cm_h.status;
}

// POST: head, then flen bytes of fd (-1: none). 200, its answer to be read; anything else: cm_say has why
int cm_post(const char *path, const char *head, int nhead, int fd, long flen, int sign)
{
    for (int again = 0;; again++) {
        cm_h.fd = -1;
        cm_say[0] = 0;
        int r = cm_once(path, head, nhead, fd, flen, sign);
        if (r == 200)
            return r;
        if (r < 0 && cm_say[0]) {       // (said already)
            http_close(&cm_h);
            return r;
        }
        cm_bad(r);
        if (r == 409 && !again && !memcmp(cm_say, "count ", 6)) {
            cm_count = atol(cm_say + 6);        // this machine's files are older than what the site has seen
            continue;
        }
        if (r == 401)
            cm_forget();                // logged out over there
        return r;
    }
}

int cm_me()                             // is somebody logged in here?
{
    if (cm_user[0])
        return 1;
    strcpy(cm_say, "log in first");
    return 0;
}

// ---- the login -----------------------------------------------------------------------------------
int cm_login(const char *typed)         // 0, or -1: cm_say has why
{
    char code[16], *q;
    unsigned char d[32];
    int n = 0, fd;
    for (; *typed; typed++) {
        int c = *typed >= 'a' && *typed <= 'z' ? *typed - 32 : *typed;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            if (n == 12)
                return cm_fail("a code has twelve letters and digits");
            code[n++] = c;
        }
    }
    code[n] = 0;
    if (n != 12)
        return cm_fail("a code has twelve letters and digits");
    cm_hash("LinCPC find ", code, d);
    char ask[48];
    cm_hex(ask, d, 8);
    strcat(ask, " ");
    q = ask + 17;
    fd = open("/etc/hostname", O_RDONLY, 0);
    n = fd < 0 ? 0 : read(fd, q, 24);
    if (fd >= 0)
        close(fd);
    q[n > 0 ? n : 0] = 0;
    while (*q > ' ')
        q++;
    *q = 0;
    if (cm_post("/api/login", ask, strlen(ask), -1, 0, 0) != 200)
        return -1;
    cm_line(cm_t, 100);                 // "id nonce name proof"
    http_close(&cm_h);
    char *f[4], *end = 0;
    n = 0;
    for (q = cm_t; *q && n < 4; n++) {
        f[n] = q;
        while (*q > ' ')
            q++;
        if (n == 2)
            end = q;
        if (*q)
            *q++ = 0;
    }
    if (n < 4 || strlen(f[0]) > 7 || strlen(f[1]) != 16 || strlen(f[2]) > 16 || strlen(f[3]) != 32)
        return cm_fail("the answer is not the site's");
    char t[64];
    strcpy(t, code);                    // the key: of the code and the server's number
    strcat(t, " ");
    strcat(t, f[1]);
    cm_hash("LinCPC key ", t, cm_key);
    strcpy(cm_id, f[0]);
    strcpy(cm_user, f[2]);
    strcpy(t, f[3]);
    f[1][-1] = f[2][-1] = ' ';
    *end = 0;
    char want[36];
    cm_sign(cm_t, want);
    if (strcmp(want, t)) {              // whoever answered does not know the code
        cm_user[0] = 0;
        return cm_fail("the answer is not the site's");
    }
    cm_count = 0;
    cm_keep();
    return 0;
}

int cm_logout()                         // here in any case; there, if it can be told
{
    int r = cm_post("/api/logout", "", 0, -1, 0, 1);
    http_close(&cm_h);
    cm_forget();
    return r;
}

// ---- files ---------------------------------------------------------------------------------------
const char *cm_kinds[5] = {"program", "picture", "music", "source", "room"};

int cm_ends(const char *name, const char *e)    // (e in small letters)
{
    int n = strlen(name), k = strlen(e);
    if (n <= k)
        return 0;
    for (name += n - k; *e; e++, name++)
        if ((*name >= 'A' && *name <= 'Z' ? *name + 32 : *name) != *e)
            return 0;
    return 1;
}

int cm_kind(const char *name)           // what a file is, by the end of its name
{
    const char *src = ".c .cpp .h .cs .sb .bas .asm .sql .md .txt .sh ";
    if (cm_ends(name, ".scr"))
        return 1;
    if (cm_ends(name, ".mus"))
        return 2;
    if (cm_ends(name, ".box"))          // (rooms for boxes, plan item 239)
        return 4;
    char e[8];
    while (*src) {
        int k = 0;
        while (*src != ' ')
            e[k++] = *src++;
        e[k] = 0;
        src++;
        if (cm_ends(name, e))
            return 3;
    }
    return 0;
}

const char *cm_base(const char *path)
{
    const char *b = path;
    for (; *path; path++)
        if (*path == '/')
            b = path + 1;
    return b;
}

int cm_name(const char *s)              // a name the site gives, or takes: no path, no dot in front
{
    int n = 0;
    if (*s == '.')
        return 0;
    for (; *s; s++, n++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '.' || *s == '-' || *s == '_'))
            return 0;
    return n > 0 && n <= 14;
}

int cm_may(const char *path)            // can that file be sent? 0, or -1: cm_say why not
{
    struct stat st;
    if (!cm_name(cm_base(path)))
        return cm_fail("the site takes names of 1 to 14 letters, digits, . - and _");
    if (stat(path, &st) < 0 || (st.st_mode & 0xF000) == 0x4000)
        return cm_fail("there is no such file");
    if (st.st_sizehi > 15)
        return cm_fail("the site takes files up to 1024K");
    return 0;
}

// a work: 0, cm_say "new 12" or "changed 12"; or -1, cm_say why not
int cm_send(const char *path, int kind, const char *title, const char *text)
{
    struct stat st;
    char head[CM_HEAD];
    const char *b = cm_base(path);
    if (!cm_me() || cm_may(path) < 0)
        return -1;
    if (strlen(title) > 120 || strlen(text) > 400)
        return cm_fail("the title or the description is too long");
    int fd = open(path, O_RDONLY, 0);
    if (fd < 0 || stat(path, &st) < 0)
        return cm_fail("the file cannot be read");
    strcpy(head, cm_kinds[kind]);
    strcat(head, "\t");
    strcat(head, b);
    strcat(head, "\t");
    strcat(head, title);
    strcat(head, "\t");
    strcat(head, text);
    strcat(head, "\n");
    int r = cm_post("/api/works", head, strlen(head), fd, (long)st.st_sizehi << 16 | st.st_size, 1);
    close(fd);
    if (r != 200)
        return -1;
    cm_line(cm_say, CM_LINE);
    http_close(&cm_h);
    return 0;
}

// work n into that file, all of it or none: 0, or -1. exec: it is a program
int cm_fetch(unsigned n, const char *to, int exec)
{
    char p[40];
    long all, got = 0;
    int k = 0, fd;
    strcpy(p, "/api/works/");
    cm_num(p + 11, n);
    strcat(p, "/file");
    if (cm_get(p) != 200)
        return -1;
    all = cm_h.length;
    fd = open(to, O_WRONLY | O_CREAT | O_TRUNC, exec ? 0755 : 0644);
    if (fd < 0) {
        http_close(&cm_h);
        return cm_fail("the file cannot be written here");
    }
    while ((k = http_read(&cm_h, cm_part, CM_PIECE)) > 0) {
        if (write(fd, cm_part, k) != k) {
            k = -2;
            break;
        }
        got += k;
        cm_step(got, all);
    }
    http_close(&cm_h);
    close(fd);
    if (k >= 0 && (all < 0 || got == all))
        return 0;
    unlink(to);
    return cm_fail(k == -2 ? "there is no room for it" : "it broke off on its way");
}

// ---- the games' best -----------------------------------------------------------------------------
// The names are the site's (web/LinCPC.Web/Services/Games.cs). A file of figures: the number at that
// place; "V": the table of Let's Go for Vrouves, whose first line is the best.
enum { CM_GAMES = 8 };
const char *cm_game[CM_GAMES] = {"vrouves", "snake", "blocks", "bricks", "boxes", "mines-9x9", "mines-16x16", "mines-30x16"};
const char *cm_best[CM_GAMES] = {".vrouves V", ".snake 0", ".blocks 0", ".bricks 0", ".boxes 0", ".mines 0", ".mines 1", ".mines 2"};

unsigned cm_score(int g)                // the best of game g in this home, 0: none
{
    char p[64], b[41];
    u_home(p);
    if (p[1])
        strcat(p, "/");
    strcat(p, cm_best[g]);
    int at = strlen(p) - 1, which = p[at];
    p[at - 1] = 0;
    int fd = open(p, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, b, 40);
    if (fd >= 0)
        close(fd);
    if (n <= 0)
        return 0;
    b[n] = 0;
    if (which == 'V')
        return n > 8 && !memcmp(b, "VRV1", 4) ? b[7] | b[8] << 8 : 0;
    char *q = b;
    for (which -= '0'; which && *q; which--) {
        while (*q && *q != ' ')
            q++;
        while (*q == ' ')
            q++;
    }
    n = atoi(q);
    return g == 4 ? (n > 1 ? n - 1 : 0) : n;    // (boxes keeps the room one has come to)
}

int cm_scores()                         // all there are to the site: how many (its answer to be read), or -1
{
    char t[200];
    int k = 0;
    t[0] = 0;
    if (!cm_me())
        return -1;
    for (int g = 0; g < CM_GAMES; g++) {
        unsigned n = cm_score(g);
        if (n) {
            strcat(t, cm_game[g]);
            strcat(t, " ");
            cm_num(t + strlen(t), n);
            strcat(t, "\n");
            k++;
        }
    }
    if (!k)
        return 0;
    return cm_post("/api/scores", t, strlen(t), -1, 0, 1) == 200 ? k : -1;
}
#endif
