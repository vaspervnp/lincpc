// mail.cpp - email for LinCPC: mail between the users of the system, and a real mailbox over IMAP
// and SMTP (plan item 81).
//
//      mail                            the mailboxes, full screen
//      mail -s "subject" user ...      sends what comes on standard input (a user of this system,
//                                      or an address with @, which goes out over SMTP)
//      mail -H [-i]                    the list of the local mailbox (-i: of the IMAP INBOX)
//      mail -p N [-i] [-w COLS]        message N of that list as text (1: the newest), so wide
//      mail -d N [-i]                  deletes message N
//      mail -r N [-i] [-w COLS]        a reply to message N: To, Subject, its text quoted
//      mail -T [-i]                    the list with TABs, for a program (Mail on the desktop)
//      mail --setup                    (root) /var/mail and a mailbox for every user: cpk does it
//      mail -c FILE  -f MBOX           another account file, another local mailbox
//
//      on the PC:   tools/lcc.py sdk/examples/mail.cpp -o MAIL --pages 80
//
// Local mail: every user has /var/mail/NAME (mbox, as Unix has it), the owner's, rw--w--w-: anyone
// may add to it, only its owner reads it. An address without @ (or name@lincpc, name@localhost)
// is a user of this system.
//
// A real mailbox: the M4 Board has no TLS, and mail services want it, so the program speaks plain
// IMAP and SMTP to LinCPC Bridge (or tools/mailbridge.py) on a PC, which speaks TLS to the service (docs/MAIL.md);
// a server that takes plain IMAP and SMTP (one at home, say) it reaches directly. Which of the two:
// "bridge on" or "bridge off" (b in the program switches). The account is in ~/.mailrc (key, a
// space, the value; "a" in the program writes it):
//
//      from    Name <me@example.com>
//      bridge  on
//      via     192.168.1.10 1143 1025      the bridge's PC, its IMAP and SMTP ports
//      imap    mail.home.lan 143           bridge off: the servers themselves
//      smtp    mail.home.lan 25
//      user  me@example.com
//      pass  the password (an app password for Gmail and the like; without it, it is asked)
//      tz    +0200
//
// The keys: UP/DOWN choose, RETURN reads, c writes, r replies, d deletes, TAB local / IMAP, g looks
// for new mail, a the account, b the bridge on / off, q quits. Reading: SPACE / - a screen, UP/DOWN a line, r, d, q back.
// Writing: the text as in an editor, CTRL+X sends, ESC gives up.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include "../desk/people.h"

enum { K_UP = 256, K_DOWN, K_LEFT, K_RIGHT, K_DEL, K_HOME, K_END, K_PGUP, K_PGDN, K_ESC, K_NONE };
enum { RAW = 0, NDELAY = 16 };

const char *MAILDIR = "/var/mail/";

#ifdef __LINCPC__
// the strings written in calls to these stay in the code's bank (they use them at once and keep nothing)
#pragma everypart say out outw status copyn addn starts findi sinks ask yes
#endif

// ---- small things ----
char *num(char *p, unsigned v)          // v in digits at p: where they end
{
    char d[7];
    int i = 0;
    do {
        d[i++] = '0' + v % 10;
        v /= 10;
    } while (v);
    while (i)
        *p++ = d[--i];
    *p = 0;
    return p;
}

char *lnum(char *p, long v)             // a long (an IMAP UID)
{
    char d[12];
    int i = 0;
    do {
        d[i++] = '0' + (int)(v % 10);
        v /= 10;
    } while (v);
    while (i)
        *p++ = d[--i];
    *p = 0;
    return p;
}

void copyn(char *to, const char *from, int size)        // at most size - 1 bytes, and a 0
{
    int n = strlen(from);               // (the library's loops: mail spent a quarter of its time
    if (n > size - 1)                   // on a message here and in rline, plan item 136)
        n = size - 1;
    if (n < 0)
        n = 0;
    memcpy(to, from, n);
    to[n] = 0;
}

void addn(char *to, const char *from, int size)
{
    int n = strlen(to);
    copyn(to + n, from, size - n);
}

int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int starts(const char *s, const char *with)     // does s start with this (letters in any case)?
{
    for (; *with; s++, with++)
        if (lower(*s) != lower(*with))
            return 0;
    return 1;
}

int findi(const char *s, const char *part)      // where part is in s, letters in any case, or -1
{
    int i;
    for (i = 0; s[i]; i++)
        if (starts(s + i, part))
            return i;
    return -1;
}

const char *skipsp(const char *s)
{
    while (*s == ' ' || *s == '\t')
        s++;
    return s;
}

long atol10(const char *s)
{
    long v = 0;
    while (*s >= '0' && *s <= '9')
        v = v * 10 + (*s++ - '0');
    return v;
}

void say(int fd, const char *s) { write(fd, s, strlen(s)); }

// ---- the screen ----
int W = 80, H = 24;                     // columns, and rows of text (row H is the status)
char obuf[256];
int on;
char msg[100];                          // what the status line says next
int quiet;                              // no screen: -H, -p, -s

void oflush()
{
    if (on)
        write(1, obuf, on);
    on = 0;
}

void outc(int c)
{
    obuf[on++] = c;
    if (on == sizeof obuf)
        oflush();
}

void out(const char *s)
{
    while (*s)
        outc(*s++);
}

void outnum(unsigned v)
{
    char d[7];
    num(d, v);
    out(d);
}

void at(int row, int col)
{
    outc(27);
    outc('[');
    outnum(row + 1);
    outc(';');
    outnum(col + 1);
    outc('H');
}

void inverse(int yes) { out(yes ? "\033[7m" : "\033[0m"); }
void eol() { out("\033[0K"); }

int outw(const char *s, int cols)       // at most cols columns of s (UTF-8): the columns written
{
    int n = 0;
    for (; *s && *s != '\n'; s++) {
        if ((*s & 0xC0) != 0x80) {
            if (n == cols)
                break;
            n++;
        }
        outc(*s < 32 && *s > 0 ? ' ' : *s);
    }
    return n;
}

void status(const char *s)
{
    int n;
    if (quiet)
        return;
    at(H, 0);
    inverse(1);
    n = outw(s, W - 1);
    for (; n < W - 1; n++)
        outc(' ');
    inverse(0);
    oflush();
}

// ---- keys ----
int pending = -1;

int next_byte(char *c)                  // in an ESC sequence: the next byte, if it comes within 0.5 s
{
    int i;
    for (i = 0; i < 25; i++) {          // (over telnet they come one by one: sleeping lets telnetd run)
        if (read(0, c, 1) > 0)
            return 1;
        msleep(20);
    }
    return 0;
}

int key()
{
    char c;
    int k = K_ESC, n = 0, got;
    oflush();
    if (pending >= 0) {
        k = pending;
        pending = -1;
        return k;
    }
    if (read(0, &c, 1) <= 0)
        return -1;
    if (c != 27)
        return c & 255;
    ttymode(0, NDELAY);
    got = next_byte(&c);
    if (got && c != '[' && c != 'O')
        pending = c & 255;
    else if (got && next_byte(&c)) {
        while (c >= '0' && c <= '9') {
            n = n * 10 + (c - '0');
            if (!next_byte(&c))
                c = '~';
        }
        if (c == 'A')
            k = K_UP;
        else if (c == 'B')
            k = K_DOWN;
        else if (c == 'C')
            k = K_RIGHT;
        else if (c == 'D')
            k = K_LEFT;
        else if (c == 'H' || n == 1 || n == 7)
            k = K_HOME;
        else if (c == 'F' || n == 4 || n == 8)
            k = K_END;
        else if (n == 3)
            k = K_DEL;
        else if (n == 5)
            k = K_PGUP;
        else if (n == 6)
            k = K_PGDN;
        else
            k = K_NONE;
    }
    ttymode(0, RAW);
    return k;
}

char *people();
int ask(const char *q, char *to, int size)      // a line on the status row: 1 RETURN, 0 ESC
{
    int n = strlen(to), k, room;
    for (;;) {
        at(H, 0);
        inverse(1);
        out(q);
        inverse(0);
        room = W - 2 - strlen(q);
        outw(n > room ? to + n - room : to, room);
        eol();
        k = key();
        if (k == 13 || k == 10)
            return 1;
        if (k == 27 || k == K_ESC || k < 0 || k == 3)
            return 0;
        if ((k == 127 || k == 8 || k == K_DEL || k == K_LEFT) && n > 0) {
            n--;
            while (n > 0 && (to[n] & 0xC0) == 0x80)
                n--;
            to[n] = 0;
        } else if (k >= 32 && k < 256 && k != 127 && n < size - 1) {
            to[n++] = k;
            to[n] = 0;
        } else if (k == 9 && q[0] == 'T') {     // TAB after To: the address of a contact whose name was begun
            int cur = n;
            pe_tab(people(), to, &n, &cur, 0, size - 1);
        }
    }
}

int yes(const char *q)
{
    status(q);
    int k = key();
    return k == 'y' || k == 'Y';
}

// ---- who and where ----
char me[24], home[64], host[24];

char p_path[80];

char *people()                          // where the user's contacts are
{
    p_path[0] = 0;
    addn(p_path, strcmp(home, "/") ? home : "", sizeof p_path);
    addn(p_path, "/.contacts", sizeof p_path);
    return p_path;
}
char rcname[80], mbox[80];

int passwd_line(const char *name, unsigned uid, char *user, char *dir)  // by name, or by uid (name 0)
{
    char buf[64], f[64], c;
    int fd = open("/etc/passwd", O_RDONLY, 0), n, i, at = 0, len = 0, found = 0;
    unsigned v = 0;
    char who[24];
    if (fd < 0)
        return 0;
    who[0] = 0;
    while (!found && (n = read(fd, buf, 64)) > 0)
        for (i = 0; i < n && !found; i++) {
            c = buf[i];
            if (c == ':' || c == '\n') {
                f[len] = 0;
                if (at == 0)
                    copyn(who, f, sizeof who);
                if (at == 2)
                    v = atol10(f);
                if (at == 5 && (name ? !strcmp(who, name) : v == uid)) {
                    if (user)
                        copyn(user, who, 24);
                    if (dir)
                        copyn(dir, f, 64);
                    found = 1;
                }
                if (c == '\n')
                    at = 0;
                else
                    at++;
                len = 0;
            } else if (len < 63)
                f[len++] = c;
        }
    close(fd);
    return found;
}

void whoami()
{
    int fd, n, i;
    if (!passwd_line(0, getuid(), me, home)) {
        copyn(me, "root", sizeof me);
        copyn(home, "/root", sizeof home);
    }
    copyn(host, "lincpc", sizeof host);
    fd = open("/etc/hostname", O_RDONLY, 0);
    if (fd >= 0) {
        n = read(fd, host, sizeof host - 1);
        close(fd);
        if (n > 0) {
            host[n] = 0;
            for (i = 0; host[i]; i++)
                if (host[i] == '\n' || host[i] == ' ' || host[i] == '\r')
                    host[i] = 0;
        }
    }
    copyn(rcname, home, sizeof rcname);
    addn(rcname, "/.mailrc", sizeof rcname);
    copyn(mbox, MAILDIR, sizeof mbox);
    addn(mbox, me, sizeof mbox);
}

// ---- the account (~/.mailrc) ----
char c_from[80], c_imap[40], c_smtp[40], c_via[40], c_user[64], c_pass[64], c_tz[8];
int c_iport, c_sport, c_viport, c_vsport, c_bridge;     // (no "bridge" line: off, as mail 1.0 had it)

const char *srv_host(int smtp)          // where IMAP / SMTP go: the bridge, or the server
{
    return c_bridge ? c_via : smtp ? c_smtp : c_imap;
}

int srv_port(int smtp)
{
    return c_bridge ? (smtp ? c_vsport : c_viport) : smtp ? c_sport : c_iport;
}

void hostport(const char *v, char *h, int *port, int dflt)
{
    int i = 0;
    while (*v && *v != ' ' && *v != ':' && i < 39)
        h[i++] = *v++;
    h[i] = 0;
    v = skipsp(*v == ':' ? v + 1 : v);
    *port = *v ? (int)atol10(v) : dflt;
}

void load_rc()
{
    char buf[128], l[160], *v;
    int fd = open(rcname, O_RDONLY, 0), n, i, len = 0;
    copyn(c_tz, "+0000", sizeof c_tz);
    if (fd < 0)
        return;
    while ((n = read(fd, buf, sizeof buf)) > 0)
        for (i = 0; i <= n; i++) {
            if (i < n && buf[i] != '\n') {
                if (len < 159 && buf[i] != '\r')
                    l[len++] = buf[i];
                continue;
            }
            if (i == n)
                break;
            l[len] = 0;
            len = 0;
            v = l;
            while (*v && *v != ' ' && *v != '\t')
                v++;
            if (*v)
                *v++ = 0;
            v = (char *)skipsp(v);
            if (!strcmp(l, "from"))
                copyn(c_from, v, sizeof c_from);
            else if (!strcmp(l, "imap"))
                hostport(v, c_imap, &c_iport, 143);
            else if (!strcmp(l, "smtp"))
                hostport(v, c_smtp, &c_sport, 25);
            else if (!strcmp(l, "via")) {
                hostport(v, c_via, &c_viport, 1143);
                while (*v && *v != ' ')
                    v++;
                v = (char *)skipsp(v);
                while (*v && *v != ' ')
                    v++;
                v = (char *)skipsp(v);
                c_vsport = *v ? (int)atol10(v) : 1025;
            } else if (!strcmp(l, "bridge"))
                c_bridge = !strcmp(v, "on") || !strcmp(v, "yes");
            else if (!strcmp(l, "user"))
                copyn(c_user, v, sizeof c_user);
            else if (!strcmp(l, "pass"))
                copyn(c_pass, v, sizeof c_pass);
            else if (!strcmp(l, "tz"))
                copyn(c_tz, v, sizeof c_tz);
        }
    close(fd);
}

void rc_line(int fd, const char *k, const char *v, int port)
{
    char d[8];
    if (!v[0])
        return;
    say(fd, k);
    say(fd, " ");
    say(fd, v);
    if (port) {
        num(d, port);
        say(fd, " ");
        say(fd, d);
    }
    say(fd, "\n");
}

int save_rc()
{
    int fd = open(rcname, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return 0;
    char d[8];
    rc_line(fd, "from", c_from, 0);
    rc_line(fd, "bridge", c_bridge ? "on" : "off", 0);
    if (c_via[0]) {
        say(fd, "via ");
        say(fd, c_via);
        num(d, c_viport);
        say(fd, " ");
        say(fd, d);
        num(d, c_vsport);
        say(fd, " ");
        say(fd, d);
        say(fd, "\n");
    }
    rc_line(fd, "imap", c_imap, c_iport);
    rc_line(fd, "smtp", c_smtp, c_sport);
    rc_line(fd, "user", c_user, 0);
    rc_line(fd, "pass", c_pass, 0);
    rc_line(fd, "tz", c_tz, 0);
    close(fd);
    chmod(rcname, 0600);                // (the password is in it)
    return 1;
}

// ---- the network: a line at a time ----
int nfd = -1;
char nbuf[256];
int nn, nat;

int nbyte()
{
    if (nat == nn) {
        nn = read(nfd, nbuf, sizeof nbuf);
        nat = 0;
        if (nn <= 0) {
            nn = 0;
            return -1;
        }
    }
    return nbuf[nat++] & 255;
}

int nline(char *to, int size)           // a line without its CR LF: its length, -1 when the line is gone
{
    int n = 0, c;
    for (;;) {
        c = nbyte();
        if (c < 0)
            return n ? n : -1;
        if (c == '\n')
            break;
        if (c != '\r' && n < size - 1)
            to[n++] = c;
    }
    to[n] = 0;
    return n;
}

int nsend(const char *s)
{
    int n = strlen(s), k;
    while (n > 0) {
        k = write(nfd, s, n);
        if (k <= 0)
            return 0;
        s += k;
        n -= k;
    }
    return 1;
}

void nclose()
{
    if (nfd >= 0)
        close(nfd);
    nfd = -1;
    nn = nat = 0;
}

int dotted(const char *p, char *a)    // "a.b.c.d": 1, and its 4 bytes
{
    int i, v;
    for (i = 0; i < 4; i++) {
        if (*p < '0' || *p > '9')
            return 0;
        v = (int)atol10(p);
        if (v > 255)
            return 0;
        while (*p >= '0' && *p <= '9')
            p++;
        a[i] = v;
        if (i < 3) {
            if (*p != '.')
                return 0;
            p++;
        }
    }
    return *p == 0;
}

int nopen(const char *h, int port)      // 1, or 0 with msg saying why
{
    char a[4];
    nclose();
    if (!dotted(h, a) && resolve(h, a) < 0) {
        copyn(msg, "Unknown host (or no network): ", sizeof msg);
        addn(msg, h, sizeof msg);
        return 0;
    }
    nfd = socket(1);
    if (nfd < 0) {
        copyn(msg, "No network: no M4 Board?", sizeof msg);
        return 0;
    }
    socktimeout(nfd, 1500);             // 30 seconds without a byte: gone
    if (connect(nfd, a, port) < 0) {
        nclose();
        copyn(msg, "No connection to ", sizeof msg);
        addn(msg, h, sizeof msg);
        if (c_bridge)
            addn(msg, " (does the bridge run there?)", sizeof msg);
        return 0;
    }
    return 1;
}

// ---- base64 ----
const char *B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int b64val(int c)
{
    if (c >= 'A' && c <= 'Z')
        return c - 'A';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 26;
    if (c >= '0' && c <= '9')
        return c - '0' + 52;
    if (c == '+')
        return 62;
    if (c == '/')
        return 63;
    return -1;
}

void b64enc(const char *s, int n, char *to)     // n bytes: to gets their base64 and a 0
{
    int i, v;
    for (i = 0; i < n; i += 3) {
        v = (s[i] & 255) << 16;
        if (i + 1 < n)
            v |= (s[i + 1] & 255) << 8;
        if (i + 2 < n)
            v |= s[i + 2] & 255;
        *to++ = B64[(v >> 18) & 63];
        *to++ = B64[(v >> 12) & 63];
        *to++ = i + 1 < n ? B64[(v >> 6) & 63] : '=';
        *to++ = i + 2 < n ? B64[v & 63] : '=';
    }
    *to = 0;
}

int hexv(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    c = lower(c);
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// ---- characters: a byte in the part's character set -> UTF-8 ----
enum { CS_UTF8, CS_LATIN1, CS_GREEK };

int charset(const char *name)
{
    if (starts(name, "iso-8859-7") || starts(name, "windows-1253") || starts(name, "cp1253"))
        return CS_GREEK;
    if (starts(name, "iso-8859") || starts(name, "windows-125") || starts(name, "latin") || starts(name, "cp125"))
        return CS_LATIN1;
    return CS_UTF8;
}

int utf8(unsigned cp, char *to)         // the bytes of cp: how many
{
    if (cp < 0x80) {
        to[0] = cp;
        return 1;
    }
    if (cp < 0x800) {
        to[0] = 0xC0 | (cp >> 6);
        to[1] = 0x80 | (cp & 63);
        return 2;
    }
    to[0] = 0xE0 | (cp >> 12);
    to[1] = 0x80 | ((cp >> 6) & 63);
    to[2] = 0x80 | (cp & 63);
    return 3;
}

unsigned cs_cp(int b, int cs)           // a byte of 128 and up in that character set
{
    if (cs == CS_GREEK) {
        if (b == 0xA2)
            return 0x386;               // (windows-1253's Ά)
        if (b >= 0xB4 && b != 0xB7 && b != 0xBB && b != 0xBD)
            return 0x384 + b - 0xB4;    // ISO-8859-7: the Greek letters in Unicode's order
    }
    if (b >= 0x80 && b < 0xA0)          // windows-125x's punctuation, roughly
        return b == 0x91 || b == 0x92 ? '\'' : b == 0x93 || b == 0x94 ? '"' : b == 0x96 || b == 0x97 ? '-' : '?';
    return b;
}

// ---- the text of a message: lines in a file of /tmp, at most W columns each ----
char tname[24], rname[24];              // /tmp/mlNNt the text, /tmp/mlNNr a fetched message
enum { MAXLINES = 1000 };
unsigned t_off[MAXLINES + 1];
int nlines, tfd = -1;
char tw[256];                           // what waits to be written to the text file
int twn;
unsigned tsize;
char line[400];                         // the line being made
int ln, lcols;

void tflush()
{
    if (twn && tfd >= 0)
        write(tfd, tw, twn);
    twn = 0;
}

void tput(const char *s, int n)
{
    int k;
    while (n > 0) {
        k = sizeof tw - twn;
        if (k > n)
            k = n;
        memcpy(tw + twn, s, k);
        twn += k;
        s += k;
        n -= k;
        if (twn == sizeof tw)
            tflush();
    }
}

void emit_line(int n)                   // the first n bytes of line: a line of the text
{
    if (nlines < MAXLINES) {
        t_off[nlines++] = tsize;
        tput(line, n);
        tput("\n", 1);
        tsize += n + 1;
        t_off[nlines] = tsize;
    }
}

void sink(int c)                        // a byte of the text (UTF-8): into lines that fit the screen
{
    int i, k, cut;
    if (c == '\r')
        return;
    if (c == '\n') {
        emit_line(ln);
        ln = lcols = 0;
        return;
    }
    if (c == '\t') {
        do
            sink(' ');
        while (lcols & 7);
        return;
    }
    if (c < 32)
        return;
    if (ln < (int)sizeof line - 1)
        line[ln++] = c;
    if ((c & 0xC0) != 0x80)
        lcols++;
    if (lcols > W - 1) {                // too long: cut at the last space, or where it is
        cut = -1;
        for (i = ln - 1; i > 0; i--)
            if (line[i] == ' ') {
                cut = i;
                break;
            }
        if (cut <= 0) {
            cut = ln - 1;
            while (cut > 0 && (line[cut] & 0xC0) == 0x80)
                cut--;
        }
        emit_line(cut);
        if (line[cut] == ' ')
            cut++;
        k = 0;
        lcols = 0;
        for (i = cut; i < ln; i++) {
            line[k++] = line[i];
            if ((line[i] & 0xC0) != 0x80)
                lcols++;
        }
        ln = k;
    }
}

void sinks(const char *s)
{
    while (*s)
        sink(*s++ & 255);
}

void text_start()
{
    if (tfd >= 0)
        close(tfd);
    tfd = open(tname, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    nlines = 0;
    tsize = 0;
    t_off[0] = 0;
    twn = ln = lcols = 0;
}

void text_end()
{
    if (ln)
        emit_line(ln);
    ln = lcols = 0;
    tflush();
    if (tfd >= 0)
        close(tfd);
    tfd = -1;
}

int text_line(int k, char *to, int size)        // line k of the text: its length
{
    int fd, n = t_off[k + 1] - t_off[k] - 1;
    if (n > size - 1)
        n = size - 1;
    fd = open(tname, O_RDONLY, 0);
    if (fd < 0)
        return 0;
    lseek(fd, t_off[k]);
    n = read(fd, to, n);
    close(fd);
    if (n < 0)
        n = 0;
    to[n] = 0;
    return n;
}

// ---- HTML into text (a mail that has no plain text) ----
int h_tag, h_skip, h_space, h_ent;
char h_name[12], h_e[10];
int h_nn, h_en;

void html_start() { h_tag = h_skip = h_ent = h_nn = h_en = 0; h_space = 1; }

void html_out(int c)
{
    if (h_skip)
        return;
    if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
        if (!h_space)
            sink(' ');
        h_space = 1;
        return;
    }
    h_space = 0;
    sink(c);
}

void html_nl()
{
    sink('\n');
    h_space = 1;
}

void html_tagend()
{
    int close = h_name[0] == '/';
    char *n = h_name + close;
    if (!strcmp(n, "script") || !strcmp(n, "style") || !strcmp(n, "head") || !strcmp(n, "title"))
        h_skip = !close;
    else if (!strcmp(n, "br") || !strcmp(n, "p") || !strcmp(n, "div") || !strcmp(n, "tr") || !strcmp(n, "li")
             || !strcmp(n, "table") || !strcmp(n, "h1") || !strcmp(n, "h2") || !strcmp(n, "h3") || !strcmp(n, "hr")) {
        if (!h_skip) {
            html_nl();
            if (!close && !strcmp(n, "li"))
                sinks("* ");
        }
    }
}

void html_entity()
{
    char b[4];
    unsigned cp = 0;
    int i, n;
    h_e[h_en] = 0;
    if (h_e[0] == '#') {
        cp = h_e[1] == 'x' || h_e[1] == 'X' ? 0 : atol10(h_e + 1);
        if (h_e[1] == 'x' || h_e[1] == 'X')
            for (i = 2; hexv(h_e[i]) >= 0; i++)
                cp = cp * 16 + hexv(h_e[i]);
    } else if (!strcmp(h_e, "amp"))
        cp = '&';
    else if (!strcmp(h_e, "lt"))
        cp = '<';
    else if (!strcmp(h_e, "gt"))
        cp = '>';
    else if (!strcmp(h_e, "quot"))
        cp = '"';
    else if (!strcmp(h_e, "nbsp"))
        cp = ' ';
    else if (!strcmp(h_e, "apos") || !strcmp(h_e, "rsquo") || !strcmp(h_e, "lsquo"))
        cp = '\'';
    else if (!strcmp(h_e, "ldquo") || !strcmp(h_e, "rdquo"))
        cp = '"';
    else if (!strcmp(h_e, "ndash") || !strcmp(h_e, "mdash"))
        cp = '-';
    else if (!strcmp(h_e, "euro"))
        cp = 0x20AC;
    if (!cp || cp > 0xFFFF)
        cp = '?';
    n = utf8(cp, b);
    for (i = 0; i < n; i++)
        html_out(b[i] & 255);
}

void html_byte(int c)
{
    if (h_ent) {
        if (c == ';' || h_en == 9 || !(c == '#' || (c >= '0' && c <= '9') || (lower(c) >= 'a' && lower(c) <= 'z'))) {
            h_ent = 0;
            html_entity();
            if (c == ';')
                return;
        } else {
            h_e[h_en++] = c;
            return;
        }
    }
    if (h_tag) {
        if (c == '>') {
            h_name[h_nn] = 0;
            h_tag = 0;
            html_tagend();
        } else if (h_tag == 1) {
            if (c == ' ' || c == '\n' || c == '\t' || (c == '/' && h_nn > 0))
                h_tag = 2;              // the name is over: the rest of the tag is skipped
            else if (h_nn < 11)
                h_name[h_nn++] = lower(c);
        }
        return;
    }
    if (c == '<') {
        h_tag = 1;
        h_nn = 0;
    } else if (c == '&') {
        h_ent = 1;
        h_en = 0;
    } else
        html_out(c);
}

// ---- a part's body: transfer encoding -> character set -> (HTML) -> text ----
int p_cs, p_html;

void body_utf8(int b)                   // a byte of UTF-8
{
    if (p_html)
        html_byte(b);
    else
        sink(b);
}

void body_byte(int b)                   // a byte in the part's character set
{
    char u[4];
    int i, n;
    if (b >= 128 && p_cs != CS_UTF8) {
        n = utf8(cs_cp(b, p_cs), u);
        for (i = 0; i < n; i++)
            body_utf8(u[i] & 255);
    } else
        body_utf8(b);
}

int b64acc, b64n;

void decode_line(const char *s, int n, int enc, int nl)       // a line of the body (nl: it ended)
{
    int i, v, h1, h2;
    if (enc == 'b') {
        for (i = 0; i < n; i++) {
            v = b64val(s[i]);
            if (s[i] == '=' && b64n >= 2) {     // the end: what the padding leaves
                body_byte((b64acc >> (b64n == 2 ? 4 : 10)) & 255);
                if (b64n == 3)
                    body_byte((b64acc >> 2) & 255);
                b64n = b64acc = 0;
                continue;
            }
            if (v < 0)
                continue;
            b64acc = b64acc << 6 | v;
            if (++b64n == 4) {
                body_byte((b64acc >> 16) & 255);
                body_byte((b64acc >> 8) & 255);
                body_byte(b64acc & 255);
                b64n = b64acc = 0;
            }
        }
        return;
    }
    if (enc == 'q') {
        for (i = 0; i < n; i++) {
            if (s[i] == '=') {
                if (i == n - 1 && nl)
                    return;             // a soft line break
                h1 = i + 1 < n ? hexv(s[i + 1]) : -1;
                h2 = i + 2 < n ? hexv(s[i + 2]) : -1;
                if (h1 >= 0 && h2 >= 0) {
                    body_byte(h1 * 16 + h2);
                    i += 2;
                    continue;
                }
            }
            body_byte(s[i] & 255);
        }
    } else
        for (i = 0; i < n; i++)
            body_byte(s[i] & 255);
    if (nl)
        body_byte('\n');
}

// "=?charset?B?...?=" words of a header into UTF-8
void decode_words(const char *s, char *to, int size)
{
    int n = 0, cs, enc, v, acc, bits, i, k, last = 0;
    char u[4];
    while (*s && n < size - 4) {
        if (s[0] == '=' && s[1] == '?') {
            const char *p = s + 2, *q;
            cs = charset(p);
            while (*p && *p != '?')
                p++;
            if (p[0] == '?' && p[1] && p[2] == '?') {
                enc = lower(p[1]);
                p += 3;
                q = p;
                while (*q && !(q[0] == '?' && q[1] == '='))
                    q++;
                if (*q) {
                    if (last)           // the blanks between two encoded words go
                        while (n > 0 && to[n - 1] == ' ')
                            n--;
                    acc = bits = 0;
                    for (; p < q && n < size - 4; p++) {
                        if (enc == 'b') {
                            v = b64val(*p);
                            if (v < 0)
                                continue;
                            acc = (acc << 6 | v) & 0xFFF;
                            bits += 6;
                            if (bits < 8)
                                continue;
                            bits -= 8;
                            v = (acc >> bits) & 255;
                        } else if (*p == '_')
                            v = ' ';
                        else if (*p == '=' && hexv(p[1]) >= 0 && hexv(p[2]) >= 0) {
                            v = hexv(p[1]) * 16 + hexv(p[2]);
                            p += 2;
                        } else
                            v = *p & 255;
                        if (v >= 128 && cs != CS_UTF8) {
                            k = utf8(cs_cp(v, cs), u);
                            for (i = 0; i < k; i++)
                                to[n++] = u[i];
                        } else
                            to[n++] = v;
                    }
                    s = q + 2;
                    last = 1;
                    continue;
                }
            }
        }
        if (*s != ' ' && *s != '\t')
            last = 0;
        to[n++] = *s == '\t' ? ' ' : *s;
        s++;
    }
    to[n] = 0;
}

void who_of(const char *from, char *to, int size)       // "Name <a@b>": Name; "a@b" as it is
{
    char t[120];
    int i, n = 0;
    decode_words(from, t, sizeof t);
    i = 0;
    while (t[i] && t[i] != '<')
        i++;
    if (t[i] == '<' && i > 0) {
        for (n = 0; n < i && n < size - 1; n++)
            to[n] = t[n];
        while (n > 0 && (to[n - 1] == ' ' || to[n - 1] == '"'))
            n--;
        to[n] = 0;
        if (to[0] == '"')
            memmove(to, to + 1, n);
    } else if (t[i] == '<') {
        copyn(to, t + 1, size);
        for (i = 0; to[i]; i++)
            if (to[i] == '>')
                to[i] = 0;
    } else
        copyn(to, t, size);
}

void addr_of(const char *from, char *to, int size)      // the bare address
{
    int i = 0, n = 0;
    while (from[i] && from[i] != '<')
        i++;
    if (from[i] == '<') {
        for (i++; from[i] && from[i] != '>' && n < size - 1; i++)
            to[n++] = from[i];
        to[n] = 0;
    } else
        copyn(to, skipsp(from), size);
    for (i = strlen(to); i > 0 && (to[i - 1] == ' ' || to[i - 1] == '\n'); i--)
        to[i - 1] = 0;
}

void short_date(const char *d, char *to)        // "Tue, 15 Dec 2026 09:00:46 +0000" -> "15 Dec 09:00"
{
    char w[4][10];
    int k, n;
    for (k = 0; k < 4; k++)
        w[k][0] = 0;
    d = skipsp(d);
    if (d[0] && d[1] && d[2] && d[3] == ',')
        d += 4;
    for (k = 0; k < 4; k++) {           // the day, the month, the year, the time
        d = skipsp(d);
        n = 0;
        while (*d && *d != ' ' && n < 9)
            w[k][n++] = *d++;
        w[k][n] = 0;
        while (*d && *d != ' ')
            d++;
    }
    copyn(to, w[0], 14);
    addn(to, " ", 14);
    w[1][3] = 0;
    addn(to, w[1], 14);
    if (w[3][0]) {
        addn(to, " ", 14);
        w[3][5] = 0;
        addn(to, w[3], 14);
    }
}

// ---- a message, from a file: fd, from where, how long ----
int rfd;
unsigned rpos, rend;
char rbuf[256];
int rn, rat;

int rbyte()
{
    if (rat == rn) {
        if (rpos >= rend)
            return -1;
        int k = rend - rpos > sizeof rbuf ? sizeof rbuf : rend - rpos;
        lseek(rfd, rpos);
        rn = read(rfd, rbuf, k);
        if (rn <= 0) {
            rn = 0;
            return -1;
        }
        rpos += rn;
        rat = 0;
    }
    return rbuf[rat++] & 255;
}

unsigned rtell() { return rpos - rn + rat; }        // where the next byte is in the file

int rline(char *to, int size, int *nl)  // a line (or as much as fits): its length, -1 at the end
{
    int n = 0, c;
    *nl = 0;
    for (;;) {
        if (n == size - 1)
            break;
        if (rat == rn) {                // (the next 256 bytes of the file)
            c = rbyte();
            if (c < 0) {
                if (!n)
                    return -1;
                break;
            }
            rat--;
        }
        int k = rn - rat;               // what is there, to the end of the line at most
        if (k > size - 1 - n)
            k = size - 1 - n;
        char *e = (char *)memchr(rbuf + rat, '\n', k);
        if (e)
            k = e - (rbuf + rat);
        memcpy(to + n, rbuf + rat, k);
        n += k;
        rat += k;
        if (e) {
            rat++;
            *nl = 1;
            break;
        }
    }
    if (*nl && n && to[n - 1] == '\r')
        n--;
    to[n] = 0;
    return n;
}

void rstart(int fd, unsigned from, unsigned len)
{
    rfd = fd;
    rpos = from;
    rend = from + len;
    rn = rat = 0;
}

// the headers that count, of the message and of each part
char hd[300];                           // a header, its folded lines joined
char ct[100], cte[24], cdisp[100];      // Content-Type, -Transfer-Encoding, -Disposition
char h_from[120], h_to[120], h_subj[160], h_date[48], h_reply[120], h_msgid[100];

void param(const char *h, const char *name, char *to, int size)  // name=value or name="value"
{
    int i = findi(h, name), n = 0;
    to[0] = 0;
    if (i < 0)
        return;
    h += i + strlen(name);
    if (*h == '"') {
        h++;
        while (*h && *h != '"' && n < size - 1)
            to[n++] = *h++;
    } else
        while (*h && *h != ';' && *h != ' ' && n < size - 1)
            to[n++] = *h++;
    to[n] = 0;
}

void header_done(int top)
{
    const char *v;
    if (!hd[0])
        return;
    v = hd;
    while (*v && *v != ':')
        v++;
    if (!*v) {
        hd[0] = 0;
        return;
    }
    v = skipsp(v + 1);
    if (starts(hd, "content-type:"))
        copyn(ct, v, sizeof ct);
    else if (starts(hd, "content-transfer-encoding:"))
        copyn(cte, v, sizeof cte);
    else if (starts(hd, "content-disposition:"))
        copyn(cdisp, v, sizeof cdisp);
    else if (top) {
        if (starts(hd, "from:"))
            copyn(h_from, v, sizeof h_from);
        else if (starts(hd, "to:"))
            copyn(h_to, v, sizeof h_to);
        else if (starts(hd, "subject:"))
            copyn(h_subj, v, sizeof h_subj);
        else if (starts(hd, "date:"))
            copyn(h_date, v, sizeof h_date);
        else if (starts(hd, "reply-to:"))
            copyn(h_reply, v, sizeof h_reply);
        else if (starts(hd, "message-id:"))
            copyn(h_msgid, v, sizeof h_msgid);
    }
    hd[0] = 0;
}

void header_line(const char *l, int top)        // a line of headers: folded ones are joined
{
    if ((l[0] == ' ' || l[0] == '\t') && hd[0]) {
        addn(hd, " ", sizeof hd);
        addn(hd, skipsp(l), sizeof hd);
        return;
    }
    header_done(top);
    copyn(hd, l, sizeof hd);
}

void part_reset()
{
    ct[0] = cte[0] = cdisp[0] = hd[0] = 0;
}

// walks the message: pass 0 finds the part to show (the first text/plain, else the first text/html)
// and the attachments' names; pass 1 shows it
enum { MAXB = 4 };
char bnd[MAXB][72];
int nb;
int best, best_html, nparts;
char attach[200];

int is_boundary(const char *l, int *end)
{
    int i, n;
    if (l[0] != '-' || l[1] != '-')
        return -1;
    for (i = nb - 1; i >= 0; i--) {
        n = strlen(bnd[i]);
        if (!memcmp(l + 2, bnd[i], n)) {
            *end = l[n + 2] == '-' && l[n + 3] == '-';
            return i;
        }
    }
    return -1;
}

void part_kind(int *plain, int *html, int *multi)
{
    *multi = starts(ct, "multipart/");
    *plain = !ct[0] || starts(ct, "text/plain");
    *html = starts(ct, "text/html");
    if (findi(cdisp, "attachment") >= 0)
        *plain = *html = 0;
}

enum { S_HEAD, S_PRE, S_PHEAD, S_SHOW, S_SKIP };

void walk(int fd, unsigned from, unsigned len, int pass)
{
    char l[300], name[60];
    int n, nl, state, i, end, plain, html, multi, idx = 0, enc = 0;
    rstart(fd, from, len);
    nb = 0;
    part_reset();
    h_from[0] = h_to[0] = h_subj[0] = h_date[0] = h_reply[0] = h_msgid[0] = 0;
    if (pass == 0) {
        best = best_html = -1;
        attach[0] = 0;
    }
    state = S_HEAD;
    while ((n = rline(l, sizeof l, &nl)) >= 0) {
        if (state == S_HEAD || state == S_PHEAD) {
            if (n) {
                if (state == S_HEAD && !memcmp(l, "From ", 5))
                    continue;           // (mbox's separator line)
                header_line(l, state == S_HEAD);
                continue;
            }
            header_done(state == S_HEAD);
            part_kind(&plain, &html, &multi);
            if (multi) {
                if (nb < MAXB) {
                    param(ct, "boundary=", bnd[nb], sizeof bnd[0]);
                    if (bnd[nb][0])
                        nb++;
                }
                state = S_PRE;
                continue;
            }
            if (pass == 0) {
                if (plain && best < 0)
                    best = idx;
                if (html && best_html < 0)
                    best_html = idx;
                param(cdisp, "filename=", name, sizeof name);
                if (!name[0])
                    param(ct, "name=", name, sizeof name);
                if (name[0] && strlen(attach) + strlen(name) < sizeof attach - 4) {
                    if (attach[0])
                        addn(attach, ", ", sizeof attach);
                    addn(attach, name, sizeof attach);
                }
            }
            state = S_SKIP;
            if (pass == 1 && idx == best) {
                char csn[24];
                param(ct, "charset=", csn, sizeof csn);
                p_cs = charset(csn);
                p_html = html;
                if (html)
                    html_start();
                enc = starts(cte, "base64") ? 'b' : starts(cte, "quoted-printable") ? 'q' : 0;
                b64acc = b64n = 0;
                state = S_SHOW;
            }
            idx++;
            continue;
        }
        if (nl && (i = is_boundary(l, &end)) >= 0) {
            nb = i + 1;
            if (end) {
                nb = i;
                state = S_PRE;
            } else {
                part_reset();
                state = S_PHEAD;
            }
            continue;
        }
        if (state == S_SHOW)
            decode_line(l, n, enc, nl);
    }
    if (pass == 0) {
        if (best < 0)
            best = best_html;
        nparts = idx;
    }
}

void show_message(int fd, unsigned from, unsigned len)  // the message as text, in tname
{
    char t[200];
    walk(fd, from, len, 0);             // its headers, and which part is the text
    text_start();
    decode_words(h_from, t, sizeof t);
    sinks("From:    ");
    sinks(t);
    sink('\n');
    if (h_to[0]) {
        decode_words(h_to, t, sizeof t);
        sinks("To:      ");
        sinks(t);
        sink('\n');
    }
    sinks("Date:    ");
    sinks(h_date);
    sink('\n');
    decode_words(h_subj, t, sizeof t);
    sinks("Subject: ");
    sinks(t);
    sink('\n');
    if (attach[0]) {
        sinks("Attached: ");
        sinks(attach);
        sink('\n');
    }
    sink('\n');
    if (best < 0)
        sinks("(no text in this message)\n");
    else
        walk(fd, from, len, 1);         // the text, decoded as it comes
    text_end();
}

// ---- the list of a mailbox ----
enum { MAXMSG = 40 };
char m_from[MAXMSG][32], m_subj[MAXMSG][72], m_date[MAXMSG][14];
long m_uid[MAXMSG];                     // IMAP: the UID; local: where it starts in the file
unsigned m_len[MAXMSG];                 // local: how long it is
char m_flag[MAXMSG];                    // F_ bits
enum { F_SEEN = 1, F_DEL = 2, F_ANS = 4, F_STATUS = 8 };
int nmsg, sel, ltop;
int box;                                // 0 local, 1 IMAP
long exists;                            // IMAP: messages in the INBOX
int local_dirty;

void entry(int k, const char *from, const char *subj, const char *date)
{
    char t[160];
    who_of(from, m_from[k], sizeof m_from[0]);
    decode_words(subj, t, sizeof t);
    copyn(m_subj[k], t[0] ? t : "(no subject)", sizeof m_subj[0]);
    short_date(date, m_date[k]);
}

// local: the messages of the mbox file, the newest first
void swap_entries(int i, int j)
{
    char t[72];
    long u = m_uid[i];
    unsigned l = m_len[i];
    int f = m_flag[i];
    m_uid[i] = m_uid[j];
    m_uid[j] = u;
    m_len[i] = m_len[j];
    m_len[j] = l;
    m_flag[i] = m_flag[j];
    m_flag[j] = f;
    memcpy(t, m_from[i], sizeof m_from[0]);
    memcpy(m_from[i], m_from[j], sizeof m_from[0]);
    memcpy(m_from[j], t, sizeof m_from[0]);
    memcpy(t, m_subj[i], sizeof m_subj[0]);
    memcpy(m_subj[i], m_subj[j], sizeof m_subj[0]);
    memcpy(m_subj[j], t, sizeof m_subj[0]);
    memcpy(t, m_date[i], sizeof m_date[0]);
    memcpy(m_date[i], m_date[j], sizeof m_date[0]);
    memcpy(m_date[j], t, sizeof m_date[0]);
}

void newest_first()
{
    int i;
    for (i = 0; i < nmsg / 2; i++)
        swap_entries(i, nmsg - 1 - i);
}

// local: the messages of the mbox file (the newest MAXMSG), the newest first
int local_list(const char *path)
{
    char l[200];
    int fd = open(path, O_RDONLY, 0), n, nl, inhead = 0, k = -1, i, prevnl = 1, blank = 1;
    unsigned here;
    nmsg = 0;
    if (fd < 0)
        return 0;
    rstart(fd, 0, 65000U);
    for (;;) {
        here = rtell();
        n = rline(l, sizeof l, &nl);
        if (n < 0)
            break;
        if (prevnl && blank && !memcmp(l, "From ", 5)) {        // a separator: a new message
            if (k >= 0) {
                m_len[k] = here - (unsigned)m_uid[k];
                if (inhead) {
                    header_done(1);
                    entry(k, h_from, h_subj, h_date);
                }
            }
            if (nmsg == MAXMSG) {       // the oldest goes
                for (i = 1; i < MAXMSG; i++)
                    swap_entries(i - 1, i);
                nmsg--;
            }
            k = nmsg++;
            m_uid[k] = here;
            m_flag[k] = 0;
            h_from[0] = h_subj[0] = h_date[0] = hd[0] = 0;
            inhead = 1;
            prevnl = nl;
            blank = 0;
            continue;
        }
        if (prevnl)
            blank = n == 0;
        prevnl = nl;
        if (inhead && k >= 0) {
            if (!n) {
                header_done(1);
                inhead = 0;
                entry(k, h_from, h_subj, h_date);
            } else if (starts(l, "status:")) {
                m_flag[k] |= F_STATUS;
                if (findi(l + 7, "r") >= 0)
                    m_flag[k] |= F_SEEN;
            } else
                header_line(l, 1);
        }
    }
    if (k >= 0) {
        m_len[k] = rtell() - (unsigned)m_uid[k];
        if (inhead) {
            header_done(1);
            entry(k, h_from, h_subj, h_date);
        }
    }
    close(fd);
    newest_first();
    return 1;
}

// local: the deleted messages out, the read ones marked; the file is written again
int local_save(const char *path)
{
    char tmpn[24], b[256];
    int fd, out, i, n, k;
    if (!local_dirty)
        return 1;
    copyn(tmpn, tname, sizeof tmpn);
    addn(tmpn, "m", sizeof tmpn);
    fd = open(path, O_RDONLY, 0);
    if (fd < 0)
        return 0;
    out = open(tmpn, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (out < 0) {
        close(fd);
        return 0;
    }
    // the oldest first, as the file has them; what came after the list was read stays
    unsigned endlist = 0;
    for (i = nmsg - 1; i >= 0; i--) {
        unsigned from = (unsigned)m_uid[i], left = m_len[i];
        if (from + left > endlist)
            endlist = from + left;
        if (m_flag[i] & F_DEL)
            continue;
        lseek(fd, from);
        int first = 1;
        while (left > 0) {
            k = left > sizeof b ? sizeof b : left;
            n = read(fd, b, k);
            if (n <= 0)
                break;
            if (first && (m_flag[i] & (F_SEEN | F_STATUS)) == F_SEEN) {
                int e = 0;              // the From line, then "Status: RO"
                while (e < n && b[e] != '\n')
                    e++;
                if (e < n) {
                    write(out, b, e + 1);
                    write(out, "Status: RO\n", 11);
                    write(out, b + e + 1, n - e - 1);
                } else
                    write(out, b, n);
            } else
                write(out, b, n);
            first = 0;
            left -= n;
        }
    }
    lseek(fd, endlist);                 // (mail that came meanwhile)
    while ((n = read(fd, b, sizeof b)) > 0)
        write(out, b, n);
    close(fd);
    close(out);
    fd = open(tmpn, O_RDONLY, 0);
    out = open(path, O_WRONLY | O_TRUNC, 0);
    if (fd < 0 || out < 0) {
        if (fd >= 0)
            close(fd);
        if (out >= 0)
            close(out);
        return 0;
    }
    while ((n = read(fd, b, sizeof b)) > 0)
        write(out, b, n);
    close(fd);
    close(out);
    unlink(tmpn);
    local_dirty = 0;
    return 1;
}

// ---- IMAP ----
int itag;
char itagbuf[8];
char il[320];                           // a line of the server's
int logged;

void quote_to(char *to, const char *s, int size)        // an IMAP quoted string
{
    int n = strlen(to);
    if (n < size - 1)
        to[n++] = '"';
    for (; *s && n < size - 3; s++) {
        if (*s == '"' || *s == '\\')
            to[n++] = '\\';
        to[n++] = *s;
    }
    to[n++] = '"';
    to[n] = 0;
}

int icmd(const char *c)                 // sends "aN c"
{
    char t[24];
    itag++;
    itagbuf[0] = 'a';
    num(itagbuf + 1, itag);
    copyn(t, itagbuf, sizeof t);
    addn(t, " ", sizeof t);
    return nsend(t) && nsend(c) && nsend("\r\n");
}

int itagged()                           // is il the answer to the last command?
{
    int n = strlen(itagbuf);
    return !memcmp(il, itagbuf, n) && il[n] == ' ';
}

int iok() { return starts(il + strlen(itagbuf) + 1, "OK"); }

void untagged()                         // what an answer may carry besides
{
    if (il[0] == '*' && findi(il, " EXISTS") > 0)
        exists = atol10(il + 2);
}

int iwait()                             // the lines until the tagged one: 1 if OK
{
    for (;;) {
        if (nline(il, sizeof il) < 0) {
            copyn(msg, "The IMAP server went away", sizeof msg);
            nclose();
            logged = 0;
            return 0;
        }
        if (itagged()) {
            if (!iok()) {
                copyn(msg, "IMAP: ", sizeof msg);
                addn(msg, il + strlen(itagbuf) + 1, sizeof msg);
            }
            return iok();
        }
        untagged();
        if (il[0] && il[strlen(il) - 1] == '}') {       // a literal nobody asked for: skipped
            int i = strlen(il) - 2;
            while (i > 0 && il[i] != '{')
                i--;
            long k = atol10(il + i + 1);
            while (k-- > 0 && nbyte() >= 0)
                ;
        }
    }
}

int imap_login()
{
    char c[200], pw[64];
    if (logged && nfd >= 0)
        return 1;
    logged = 0;
    if (!srv_host(0)[0]) {
        copyn(msg, c_bridge ? "No bridge: a sets it up (or b: without it)" : "No IMAP account: a sets it up (see mail -h)", sizeof msg);
        return 0;
    }
    copyn(pw, c_pass, sizeof pw);
    if (!pw[0]) {
        if (!isatty(0) || !ask("Password: ", pw, sizeof pw))
            return 0;
    }
    status("Connecting to the IMAP server...");
    if (!nopen(srv_host(0), srv_port(0)))
        return 0;
    if (nline(il, sizeof il) < 0 || !starts(il, "* OK")) {
        copyn(msg, "Not an IMAP server: ", sizeof msg);
        addn(msg, il, sizeof msg);
        nclose();
        return 0;
    }
    copyn(c, "LOGIN ", sizeof c);
    quote_to(c, c_user, sizeof c);
    addn(c, " ", sizeof c);
    quote_to(c, pw, sizeof c);
    if (!icmd(c) || !iwait()) {
        nclose();
        return 0;
    }
    exists = 0;
    if (!icmd("SELECT INBOX") || !iwait()) {
        nclose();
        return 0;
    }
    logged = 1;
    return 1;
}

void flags_of(const char *s, int k)
{
    int i = findi(s, "FLAGS (");
    if (i < 0)
        return;
    s += i + 7;
    m_flag[k] = 0;
    for (; *s && *s != ')'; s++)
        if (starts(s, "\\Seen"))
            m_flag[k] |= F_SEEN;
        else if (starts(s, "\\Deleted"))
            m_flag[k] |= F_DEL;
        else if (starts(s, "\\Answered"))
            m_flag[k] |= F_ANS;
}

void uid_of(const char *s, int k)
{
    int i = findi(s, "UID ");
    if (i >= 0)
        m_uid[k] = atol10(s + i + 4);
}

int imap_list()                         // the newest MAXMSG of the INBOX, the newest first
{
    char c[120], h[600];
    long lo;
    int k, i, n;
    nmsg = 0;
    if (!imap_login())
        return 0;
    if (!icmd("NOOP") || !iwait())      // (EXISTS, if mail came)
        return 0;
    if (exists == 0)
        return 1;
    lo = exists > MAXMSG ? exists - MAXMSG + 1 : 1;
    status("Reading the INBOX...");
    copyn(c, "FETCH ", sizeof c);
    lnum(c + strlen(c), lo);
    addn(c, ":*", sizeof c);
    addn(c, " (UID FLAGS BODY.PEEK[HEADER.FIELDS (FROM SUBJECT DATE)])", sizeof c);
    if (!icmd(c))
        return 0;
    for (;;) {
        if (nline(il, sizeof il) < 0) {
            copyn(msg, "The IMAP server went away", sizeof msg);
            nclose();
            logged = 0;
            return 0;
        }
        if (itagged())
            break;
        untagged();
        if (il[0] != '*' || findi(il, " FETCH (") < 0)
            continue;
        if (nmsg == MAXMSG)
            continue;
        k = nmsg++;
        m_uid[k] = 0;
        m_flag[k] = 0;
        uid_of(il, k);
        flags_of(il, k);
        n = strlen(il);
        h[0] = 0;
        if (n && il[n - 1] == '}') {    // the headers, a literal
            i = n - 2;
            while (i > 0 && il[i] != '{')
                i--;
            long len = atol10(il + i + 1), j;
            int hn = 0, ch;
            for (j = 0; j < len; j++) {
                ch = nbyte();
                if (ch < 0)
                    break;
                if (hn < (int)sizeof h - 1)
                    h[hn++] = ch;
            }
            h[hn] = 0;
            nline(il, sizeof il);       // the rest of the answer: UID and FLAGS may be there too
            uid_of(il, k);
            flags_of(il, k);
        }
        h_from[0] = h_subj[0] = h_date[0] = 0;
        hd[0] = 0;
        char *p = h, *q;
        while (*p) {                    // the header lines
            q = p;
            while (*q && *q != '\n')
                q++;
            char save = *q;
            *q = 0;
            n = strlen(p);
            if (n && p[n - 1] == '\r')
                p[n - 1] = 0;
            if (*p)
                header_line(p, 1);
            *q = save;
            p = *q ? q + 1 : q;
        }
        header_done(1);
        entry(k, h_from, h_subj, h_date);
    }
    if (!iok())
        return 0;
    newest_first();
    return 1;
}

enum { FETCH_MAX = 24000 };             // the most of a message that is fetched

int imap_fetch(int k)                   // message k into rname: its length, -1 if it failed
{
    char c[80], b[128];
    int i, n, fd, got = 0;
    long len = 0, j;
    if (!imap_login())
        return -1;
    status("Fetching the message...");
    copyn(c, "UID FETCH ", sizeof c);
    lnum(c + strlen(c), m_uid[k]);
    addn(c, " (BODY.PEEK[]<0.24000>)", sizeof c);
    if (!icmd(c))
        return -1;
    fd = open(rname, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    for (;;) {
        if (nline(il, sizeof il) < 0) {
            copyn(msg, "The IMAP server went away", sizeof msg);
            nclose();
            logged = 0;
            if (fd >= 0)
                close(fd);
            return -1;
        }
        if (itagged())
            break;
        untagged();
        n = strlen(il);
        if (n && il[n - 1] == '}') {
            i = n - 2;
            while (i > 0 && il[i] != '{')
                i--;
            len = atol10(il + i + 1);
            int bn = 0, ch;
            for (j = 0; j < len; j++) {
                ch = nbyte();
                if (ch < 0)
                    break;
                b[bn++] = ch;
                if (bn == sizeof b) {
                    if (fd >= 0)
                        write(fd, b, bn);
                    got += bn;
                    bn = 0;
                }
            }
            if (bn && fd >= 0)
                write(fd, b, bn);
            got += bn;
        }
    }
    if (fd >= 0)
        close(fd);
    if (!iok())
        return -1;
    if (!(m_flag[k] & F_SEEN)) {        // read now
        copyn(c, "UID STORE ", sizeof c);
        lnum(c + strlen(c), m_uid[k]);
        addn(c, " +FLAGS (\\Seen)", sizeof c);
        if (icmd(c))
            iwait();
        m_flag[k] |= F_SEEN;
    }
    return got;
}

int imap_delete(int k)
{
    char c[80];
    if (!imap_login())
        return 0;
    copyn(c, "UID STORE ", sizeof c);
    lnum(c + strlen(c), m_uid[k]);
    addn(c, " +FLAGS (\\Deleted)", sizeof c);
    if (!icmd(c) || !iwait())
        return 0;
    return icmd("EXPUNGE") && iwait();
}

void imap_logout()
{
    if (nfd >= 0 && logged) {
        if (icmd("LOGOUT"))
            iwait();
    }
    nclose();
    logged = 0;
}

// ---- dates ----
const char *DAYS = "SunMonTueWedThuFriSat";
const char *MONTHS = "JanFebMarAprMayJunJulAugSepOctNovDec";

void two(char *p, int v)
{
    p[0] = '0' + v / 10;
    p[1] = '0' + v % 10;
    p[2] = 0;
}

int weekday(int y, int m, int d)        // 0 Sunday (Sakamoto's)
{
    int t[12];
    t[0] = 0; t[1] = 3; t[2] = 2; t[3] = 5; t[4] = 0; t[5] = 3;
    t[6] = 5; t[7] = 1; t[8] = 4; t[9] = 6; t[10] = 2; t[11] = 4;
    if (m < 3)
        y--;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

void date_now(char *rfc, char *unix)    // "Tue, 15 Dec 2026 09:00:46 +0000", "Tue Dec 15 09:00:46 2026"
{
    struct lc_time t;
    char d[8];
    int wd;
    gettime(&t);
    if (t.month < 1 || t.month > 12)
        t.month = 1;
    wd = weekday(t.year, t.month, t.day);
    rfc[0] = 0;
    memcpy(rfc, DAYS + wd * 3, 3);
    rfc[3] = 0;
    addn(rfc, ", ", 40);
    num(d, t.day);
    addn(rfc, d, 40);
    addn(rfc, " ", 40);
    memcpy(d, MONTHS + (t.month - 1) * 3, 3);
    d[3] = 0;
    addn(rfc, d, 40);
    addn(rfc, " ", 40);
    num(d, t.year);
    addn(rfc, d, 40);
    char tm[12];
    two(tm, t.hour);
    tm[2] = ':';
    two(tm + 3, t.minute);
    tm[5] = ':';
    two(tm + 6, t.second);
    addn(rfc, " ", 40);
    addn(rfc, tm, 40);
    addn(rfc, " ", 40);
    addn(rfc, c_tz, 40);
    if (unix) {
        unix[0] = 0;
        memcpy(unix, DAYS + wd * 3, 3);
        unix[3] = ' ';
        memcpy(unix + 4, MONTHS + (t.month - 1) * 3, 3);
        unix[7] = ' ';
        unix[8] = 0;
        num(d, t.day);
        addn(unix, d, 40);
        addn(unix, " ", 40);
        addn(unix, tm, 40);
        addn(unix, " ", 40);
        num(d, t.year);
        addn(unix, d, 40);
    }
}

// ---- sending ----
enum { BODYMAX = 3000 };
char ebody[BODYMAX + 1];                // the text being written
int elen;
char e_to[160], e_subj[120], e_inreply[100];

int is_local(const char *a, char *user)         // a user of this system (and which)?
{
    int i = 0;
    while (a[i] && a[i] != '@' && i < 23) {
        user[i] = a[i];
        i++;
    }
    user[i] = 0;
    if (!a[i])
        return 1;
    if (a[i] != '@')
        return 0;
    const char *d = a + i + 1;
    return !strcmp(d, host) || !strcmp(d, "lincpc") || !strcmp(d, "localhost");
}

void subject_header(char *to, const char *s, int size)  // non-ASCII: =?UTF-8?B?...?=
{
    int i, ascii = 1;
    for (i = 0; s[i]; i++)
        if (s[i] & 0x80)
            ascii = 0;
    if (ascii) {
        copyn(to, s, size);
        return;
    }
    copyn(to, "=?UTF-8?B?", size);
    char b[170];
    int n = strlen(s);
    if (n > 120)
        n = 120;
    b64enc(s, n, b);
    addn(to, b, size);
    addn(to, "?=", size);
}

// the message's headers (local and SMTP alike)
void headers(char *h, int size, const char *from, const char *rfc, const char *msgid)
{
    char s[200];
    copyn(h, "From: ", size);
    addn(h, from, size);
    addn(h, "\r\nTo: ", size);
    addn(h, e_to, size);
    addn(h, "\r\nSubject: ", size);
    subject_header(s, e_subj, sizeof s);
    addn(h, s, size);
    addn(h, "\r\nDate: ", size);
    addn(h, rfc, size);
    addn(h, "\r\nMessage-ID: ", size);
    addn(h, msgid, size);
    if (e_inreply[0]) {
        addn(h, "\r\nIn-Reply-To: ", size);
        addn(h, e_inreply, size);
    }
    addn(h, "\r\nMIME-Version: 1.0\r\nContent-Type: text/plain; charset=utf-8\r\n"
         "Content-Transfer-Encoding: 8bit\r\n\r\n", size);
}

int deliver_local(const char *user, const char *hdr, const char *unixdate, const char *from)
{
    char path[80], l[200];
    int fd, i, s, n;
    if (!passwd_line(user, 0, 0, 0)) {
        copyn(msg, "No such user here: ", sizeof msg);
        addn(msg, user, sizeof msg);
        return 0;
    }
    copyn(path, MAILDIR, sizeof path);
    addn(path, user, sizeof path);
    fd = open(path, O_WRONLY | O_APPEND, 0);
    if (fd < 0) {
        copyn(msg, "No mailbox for ", sizeof msg);
        addn(msg, user, sizeof msg);
        addn(msg, " (root: mail --setup)", sizeof msg);
        return 0;
    }
    copyn(l, "From ", sizeof l);
    addn(l, from, sizeof l);
    addn(l, " ", sizeof l);
    addn(l, unixdate, sizeof l);
    addn(l, "\n", sizeof l);
    say(fd, l);
    for (i = 0; hdr[i]; i++)            // the headers, with LF only
        if (hdr[i] != '\r')
            write(fd, hdr + i, 1);
    for (s = 0; s < elen; s = i + 1) {  // the text; ">From " where a line would look like a separator
        for (i = s; i < elen && ebody[i] != '\n'; i++)
            ;
        if (!memcmp(ebody + s, "From ", 5))
            write(fd, ">", 1);
        n = i - s;
        if (n)
            write(fd, ebody + s, n);
        write(fd, "\n", 1);
    }
    write(fd, "\n", 1);
    close(fd);
    return 1;
}

int smtp_reply()                        // the code of the server's answer (its last line's)
{
    for (;;) {
        if (nline(il, sizeof il) < 0)
            return -1;
        if (il[3] != '-')
            return (int)atol10(il);
    }
}

int smtp_say(const char *s, int want)   // a command, and its answer must be `want` (its first digit)
{
    int r;
    if (s && !nsend(s))
        return 0;
    r = smtp_reply();
    if (r / 100 != want) {
        copyn(msg, "SMTP: ", sizeof msg);
        addn(msg, r < 0 ? "the server went away" : il, sizeof msg);
        return 0;
    }
    return 1;
}

int deliver_smtp(const char *list, const char *hdr)    // the remote addresses, comma between them
{
    char c[200], a[100], b[200], pw[64];
    int i, s, n, ok;
    if (!srv_host(1)[0] || !c_from[0]) {
        copyn(msg, c_bridge && c_from[0] ? "No bridge: a sets it up (or b: without it)" : "No SMTP account (a: smtp and from)", sizeof msg);
        return 0;
    }
    copyn(pw, c_pass, sizeof pw);
    if (c_user[0] && !pw[0] && (!isatty(0) || !ask("Password: ", pw, sizeof pw)))
        return 0;
    status("Sending...");
    if (nfd >= 0 && logged)             // (one connection at a time)
        imap_logout();
    if (!nopen(srv_host(1), srv_port(1)))
        return 0;
    ok = smtp_say(0, 2);
    if (ok) {
        copyn(c, "EHLO ", sizeof c);
        addn(c, host, sizeof c);
        addn(c, "\r\n", sizeof c);
        ok = smtp_say(c, 2);
    }
    if (ok && c_user[0]) {              // AUTH PLAIN: base64 of \0user\0password
        n = 0;
        b[n++] = 0;
        for (i = 0; c_user[i] && n < 120; i++)
            b[n++] = c_user[i];
        b[n++] = 0;
        for (i = 0; pw[i] && n < 190; i++)
            b[n++] = pw[i];
        copyn(c, "AUTH PLAIN ", sizeof c);
        b64enc(b, n, c + strlen(c));
        addn(c, "\r\n", sizeof c);
        ok = smtp_say(c, 2);
    }
    if (ok) {
        addr_of(c_from, a, sizeof a);
        copyn(c, "MAIL FROM:<", sizeof c);
        addn(c, a, sizeof c);
        addn(c, ">\r\n", sizeof c);
        ok = smtp_say(c, 2);
    }
    for (s = 0; ok && list[s]; s = list[i] ? i + 1 : i) {
        for (i = s; list[i] && list[i] != ','; i++)
            ;
        n = i - s < 99 ? i - s : 99;
        memcpy(b, list + s, n);
        b[n] = 0;
        addr_of(b, a, sizeof a);
        if (!a[0])
            continue;
        copyn(c, "RCPT TO:<", sizeof c);
        addn(c, a, sizeof c);
        addn(c, ">\r\n", sizeof c);
        ok = smtp_say(c, 2);
    }
    if (ok)
        ok = smtp_say("DATA\r\n", 3);
    if (ok)
        ok = nsend(hdr);
    for (s = 0; ok && s < elen; s = i + 1) {    // the text: CR LF, and a dot doubled at a line's start
        for (i = s; i < elen && ebody[i] != '\n'; i++)
            ;
        if (ebody[s] == '.')
            nsend(".");
        n = i - s;
        if (n) {
            int k = write(nfd, ebody + s, n);
            if (k != n)
                ok = 0;
        }
        nsend("\r\n");
    }
    if (ok)
        ok = smtp_say(".\r\n", 2);
    if (ok)
        smtp_say("QUIT\r\n", 2);
    nclose();
    return ok;
}

int send_mail()                         // e_to, e_subj, ebody: to everyone. 1 if all went
{
    char rfc[40], unixd[40], from[100], localfrom[60], hdr[600], remote[160], msgid[80], user[24], one[100];
    int i, s, n, ok = 1, nloc = 0;
    date_now(rfc, unixd);
    copyn(localfrom, me, sizeof localfrom);
    addn(localfrom, "@", sizeof localfrom);
    addn(localfrom, host, sizeof localfrom);
    copyn(msgid, "<", sizeof msgid);
    lnum(msgid + 1, jiffies());
    addn(msgid, ".", sizeof msgid);
    num(msgid + strlen(msgid), getpid());
    addn(msgid, "@", sizeof msgid);
    addn(msgid, host, sizeof msgid);
    addn(msgid, ">", sizeof msgid);
    remote[0] = 0;
    for (s = 0; e_to[s]; s = e_to[i] ? i + 1 : i) {
        for (i = s; e_to[i] && e_to[i] != ','; i++)
            ;
        n = i - s < 99 ? i - s : 99;
        memcpy(one, e_to + s, n);
        one[n] = 0;
        addr_of(one, one, sizeof one);
        if (!one[0])
            continue;
        if (!strchr(one, '@') && !passwd_line(one, 0, 0, 0)) {  // (no user here: a contact, if it is one alone)
            char a[60];
            if (pe_mail(people(), one, 0, a, sizeof a)) {
                if (pe_mail(people(), one, 1, msg, sizeof msg)) {
                    copyn(msg, "More than one contact: ", sizeof msg);
                    addn(msg, one, sizeof msg);
                    ok = 0;
                    continue;
                }
                copyn(one, a, sizeof one);
            }
        }
        if (is_local(one, user)) {
            headers(hdr, sizeof hdr, localfrom, rfc, msgid);
            if (deliver_local(user, hdr, unixd, localfrom))
                nloc++;
            else
                ok = 0;
        } else {
            if (remote[0])
                addn(remote, ",", sizeof remote);
            addn(remote, one, sizeof remote);
        }
    }
    if (ok && remote[0]) {
        copyn(from, c_from[0] ? c_from : localfrom, sizeof from);
        headers(hdr, sizeof hdr, from, rfc, msgid);
        ok = deliver_smtp(remote, hdr);
    }
    if (ok && !nloc && !remote[0]) {
        copyn(msg, "To whom?", sizeof msg);
        ok = 0;
    }
    return ok;
}

// ---- the editor of a new message ----
int e_cur, e_top;                       // where the cursor is (a byte), the first row shown
enum { EROWS = 40 };
int r_start[EROWS + 1], r_len[EROWS + 1];       // what the screen shows: each row's start and length

int e_row_end(int s)                    // where the row that starts at s ends (W - 1 columns at most)
{
    int i = s, cols = 0, sp = -1;
    while (i < elen && ebody[i] != '\n') {
        if ((ebody[i] & 0xC0) != 0x80) {
            if (cols == W - 1)
                break;
            cols++;
        }
        if (ebody[i] == ' ')
            sp = i;
        i++;
    }
    if (i < elen && ebody[i] != '\n' && sp > s)
        return sp + 1;                  // (a word does not get cut)
    return i;
}

int e_next(int s)                       // the start of the row after the one at s, or -1
{
    int e = e_row_end(s);
    if (e < elen && ebody[e] == '\n')
        return e + 1;
    if (e < elen)
        return e;
    return -1;
}

int e_rowof(int pos, int *col)          // the row (from the start of the text) the byte is in
{
    int s = 0, row = 0, n, i;
    for (;;) {
        n = e_next(s);
        if (n < 0 || n > pos || (n == pos && pos == elen && ebody[pos - 1] != '\n'))
            break;
        s = n;
        row++;
    }
    *col = 0;
    for (i = s; i < pos; i++)
        if ((ebody[i] & 0xC0) != 0x80)
            (*col)++;
    return row;
}

int e_rowstart(int row)
{
    int s = 0, n;
    while (row-- > 0) {
        n = e_next(s);
        if (n < 0)
            return -1;
        s = n;
    }
    return s;
}

int e_at(int row, int col)              // the byte at that column of that row
{
    int s = e_rowstart(row), e, c = 0;
    if (s < 0)
        return elen;
    e = e_row_end(s);
    while (s < e && c < col) {
        s++;
        while (s < e && (ebody[s] & 0xC0) == 0x80)
            s++;
        c++;
    }
    return s;
}

void e_draw(int all)
{
    int r, s, e, n, k, rows = H - 1;
    char t[200];
    if (all) {
        at(0, 0);
        inverse(1);
        copyn(t, "To: ", sizeof t);
        addn(t, e_to, sizeof t);
        addn(t, "   Subject: ", sizeof t);
        addn(t, e_subj, sizeof t);
        n = outw(t, W - 1);
        for (; n < W - 1; n++)
            outc(' ');
        inverse(0);
    }
    s = e_rowstart(e_top);
    for (r = 0; r < rows && r < EROWS; r++) {
        if (s >= 0) {
            e = e_row_end(s);
            if (all || r_start[r] != s || r_len[r] != e - s) {
                at(r + 1, 0);
                for (k = s; k < e; k++)
                    if (ebody[k] != '\n')
                        outc(ebody[k]);
                eol();
            }
            r_start[r] = s;
            r_len[r] = e - s;
            s = e_next(s);
        } else {
            if (all || r_start[r] != -1) {
                at(r + 1, 0);
                eol();
            }
            r_start[r] = -1;
            r_len[r] = 0;
        }
    }
}

void e_insert(int c)
{
    if (elen >= BODYMAX)
        return;
    memmove(ebody + e_cur + 1, ebody + e_cur, elen - e_cur);
    ebody[e_cur++] = c;
    elen++;
}

void e_forget(int from)                 // the rows from this one on are drawn again
{
    int r;
    for (r = from < 0 ? 0 : from; r < EROWS; r++)
        r_start[r] = -2;
}

int edit()                              // 1: send it, 0: given up
{
    int k, row, col, prow = 0, i, shown = 0, fast = 0;
    e_top = 0;
    e_forget(0);
    out("\033[2J");
    e_draw(1);
    for (;;) {
        if (fast) {                     // a character added at the end of a row: it is on the screen
            col++;
            fast = 0;
        } else {
            row = e_rowof(e_cur, &col);
            if (row < e_top) {
                e_top = row;
                e_forget(0);
            } else if (row >= e_top + H - 1) {
                e_top = row - (H - 2);
                e_forget(0);
            }
            e_draw(0);
            if (!shown) {
                status("CTRL+X sends    ESC gives up    (the cursor keys move)");
                shown = 1;
            }
            at(row - e_top + 1, col);
            out("\033[?25h");
        }
        k = key();
        prow = row - e_top;
        if (k < 0)
            return 0;
        if (k >= 32 && k < 128 && k != 127 && elen < BODYMAX && col < W - 3
            && (e_cur == elen || ebody[e_cur] == '\n') && prow < EROWS) {
            e_insert(k);                // typing at the end of a line: only the character is drawn
            r_len[prow]++;
            outc(k);
            fast = 1;
            continue;
        }
        out("\033[?25l");
        if (k == 24)                    // CTRL+X
            return 1;
        if (k == 27 || k == K_ESC) {
            if (!elen || yes("Throw this message away? (y/n)"))
                return 0;
            shown = 0;
            continue;
        }
        if (k == K_LEFT) {
            if (e_cur > 0) {
                e_cur--;
                while (e_cur > 0 && (ebody[e_cur] & 0xC0) == 0x80)
                    e_cur--;
            }
        } else if (k == K_RIGHT) {
            if (e_cur < elen) {
                e_cur++;
                while (e_cur < elen && (ebody[e_cur] & 0xC0) == 0x80)
                    e_cur++;
            }
        } else if (k == K_UP) {
            if (row > 0)
                e_cur = e_at(row - 1, col);
        } else if (k == K_DOWN) {
            if (e_rowstart(row + 1) >= 0)
                e_cur = e_at(row + 1, col);
        } else if (k == K_HOME)
            e_cur = e_at(row, 0);
        else if (k == K_END)
            e_cur = e_at(row, W);
        else if (k == 127 || k == 8) {  // the character before the cursor goes
            if (e_cur > 0) {
                i = e_cur - 1;
                while (i > 0 && (ebody[i] & 0xC0) == 0x80)
                    i--;
                memmove(ebody + i, ebody + e_cur, elen - e_cur);
                elen -= e_cur - i;
                e_cur = i;
                e_forget(prow - 1);
            }
        } else if (k == K_DEL) {        // the one under it
            if (e_cur < elen) {
                i = e_cur + 1;
                while (i < elen && (ebody[i] & 0xC0) == 0x80)
                    i++;
                memmove(ebody + e_cur, ebody + i, elen - i);
                elen -= i - e_cur;
                e_forget(prow - 1);
            }
        } else if (k == 13 || k == 10) {
            e_insert('\n');
            e_forget(prow);
        } else if (k >= 32 && k < 256 && k != 127) {
            e_insert(k);
            e_forget(prow - 1);         // (a word may move to the row before or after)
        }
    }
}

// ---- the screens ----
int box_count(int unread)
{
    int i, n = 0;
    for (i = 0; i < nmsg; i++)
        if (!(m_flag[i] & F_DEL) && (!unread || !(m_flag[i] & F_SEEN)))
            n++;
    return n;
}

void list_row(int r)                    // row r of the screen: message ltop + r - 1
{
    int k = ltop + r - 1, n, w;
    char d[8];
    at(r, 0);
    if (k >= nmsg) {
        eol();
        return;
    }
    if (k == sel)
        inverse(1);
    outc(m_flag[k] & F_DEL ? 'D' : m_flag[k] & F_SEEN ? ' ' : 'N');
    outc(m_flag[k] & F_ANS ? 'r' : ' ');
    num(d, k + 1);
    for (n = strlen(d); n < 3; n++)
        outc(' ');
    out(d);
    outc(' ');
    w = outw(m_from[k], 20);
    for (; w < 21; w++)
        outc(' ');
    n = W - 1 - 6 - 21 - 13;
    w = outw(m_subj[k], n);
    for (; w < n; w++)
        outc(' ');
    outc(' ');
    w = outw(m_date[k], 12);
    for (; w < 12; w++)
        outc(' ');
    if (k == sel)
        inverse(0);
    eol();
}

void list_draw()
{
    char t[120], d[8];
    int r;
    at(0, 0);
    inverse(1);
    copyn(t, box ? " IMAP INBOX" : " Local mail", sizeof t);
    addn(t, box ? " (" : " of ", sizeof t);
    if (!box)
        addn(t, me, sizeof t);
    else
        addn(t, c_user, sizeof t);
    if (!box)
        addn(t, " (", sizeof t);
    num(d, box_count(0));
    addn(t, d, sizeof t);
    addn(t, ", new ", sizeof t);
    num(d, box_count(1));
    addn(t, d, sizeof t);
    addn(t, ")   TAB: ", sizeof t);
    addn(t, box ? "local mail" : "IMAP", sizeof t);
    addn(t, c_bridge ? "   b: bridge on" : "   b: bridge off", sizeof t);
    int n = outw(t, W - 1);
    for (; n < W - 1; n++)
        outc(' ');
    inverse(0);
    for (r = 1; r < H; r++)
        list_row(r);
    if (!nmsg) {
        at(2, 2);
        out(box && !srv_host(0)[0] ? "No IMAP account yet: a sets it up." : "No mail.");
    }
}

int load_box()
{
    int ok;
    if (box == 0) {
        ok = local_list(mbox);
        if (!ok) {
            nmsg = 0;
            copyn(msg, "No mailbox ", sizeof msg);
            addn(msg, mbox, sizeof msg);
            addn(msg, " (root: mail --setup)", sizeof msg);
        }
    } else
        ok = imap_list();
    if (sel >= nmsg)
        sel = nmsg - 1;
    if (sel < 0)
        sel = 0;
    ltop = 0;
    return ok;
}

int open_message(int k)                 // the text of message k, in tname: 1 if it is there
{
    int fd, n;
    if (k < 0 || k >= nmsg)
        return 0;
    if (box == 0) {
        fd = open(mbox, O_RDONLY, 0);
        if (fd < 0)
            return 0;
        status("Reading...");
        show_message(fd, (unsigned)m_uid[k], m_len[k]);
        close(fd);
        if (!(m_flag[k] & F_SEEN)) {
            m_flag[k] |= F_SEEN;
            local_dirty = 1;
        }
        return 1;
    }
    n = imap_fetch(k);
    if (n < 0)
        return 0;
    fd = open(rname, O_RDONLY, 0);
    if (fd < 0)
        return 0;
    status("Reading...");
    show_message(fd, 0, n);
    close(fd);
    if (n >= FETCH_MAX)
        copyn(msg, "(Only the first 24K of this message)", sizeof msg);
    return 1;
}

int delete_message(int k)
{
    if (box == 0) {
        m_flag[k] |= F_DEL;
        local_dirty = 1;
        return 1;
    }
    if (!imap_delete(k))
        return 0;
    m_flag[k] |= F_DEL;
    return 1;
}

void reply_text()                       // the message read last, quoted, into the new one
{
    char b[200], w[120], t[200];
    int k, n, j;
    elen = 0;
    e_insert('\n');
    e_insert('\n');
    decode_words(h_from, t, sizeof t);
    who_of(h_from, w, sizeof w);
    copyn(b, "On ", sizeof b);
    addn(b, h_date, sizeof b);
    addn(b, ", ", sizeof b);
    addn(b, w, sizeof b);
    addn(b, " wrote:\n", sizeof b);
    for (j = 0; b[j]; j++)
        e_insert(b[j]);
    for (k = 0; k < nlines && elen < BODYMAX - 200; k++) {
        n = text_line(k, b, sizeof b);
        if (k < 6 && (starts(b, "From:") || starts(b, "To:") || starts(b, "Date:") || starts(b, "Subject:")
                      || starts(b, "Attached:")))
            continue;
        if (k < 7 && !n)
            continue;
        e_insert('>');
        e_insert(' ');
        for (j = 0; j < n; j++)
            e_insert(b[j]);
        e_insert('\n');
    }
    e_cur = 0;
}

void compose(int reply)
{
    char t[160];
    if (reply) {
        addr_of(h_reply[0] ? h_reply : h_from, e_to, sizeof e_to);
        decode_words(h_subj, t, sizeof t);
        copyn(e_subj, starts(t, "re:") ? "" : "Re: ", sizeof e_subj);
        addn(e_subj, t, sizeof e_subj);
        copyn(e_inreply, h_msgid, sizeof e_inreply);
        reply_text();
    } else {
        e_to[0] = e_subj[0] = e_inreply[0] = 0;
        elen = e_cur = 0;
    }
    if (!ask("To: ", e_to, sizeof e_to) || !e_to[0])
        return;
    if (!ask("Subject: ", e_subj, sizeof e_subj))
        return;
    if (!edit())
        return;
    if (send_mail())
        copyn(msg, "Sent.", sizeof msg);
}

void reader(int k)                      // a message on the screen
{
    int top = 0, kk, r;
    char b[200];
    out("\033[2J");
    for (;;) {
        for (r = 0; r < H; r++) {
            at(r, 0);
            if (top + r < nlines) {
                text_line(top + r, b, sizeof b);
                outw(b, W);
            }
            eol();
        }
        if (msg[0]) {
            status(msg);
            msg[0] = 0;
        } else {
            char s[80], d[8];
            copyn(s, "SPACE/- a screen  r reply  d delete  q back   ", sizeof s);
            num(d, nlines ? (top + H > nlines ? nlines : top + H) * 100L / nlines : 100);
            addn(s, d, sizeof s);
            addn(s, "%", sizeof s);
            status(s);
        }
        kk = key();
        if (kk < 0 || kk == 'q' || kk == 'Q' || kk == 27 || kk == K_ESC || kk == K_LEFT || kk == 3)
            return;
        if (kk == ' ' || kk == K_PGDN) {
            if (top + H < nlines)
                top += H - 1;
        } else if (kk == '-' || kk == K_PGUP) {
            top -= H - 1;
            if (top < 0)
                top = 0;
        } else if (kk == K_DOWN || kk == 13) {
            if (top + H < nlines)
                top++;
        } else if (kk == K_UP) {
            if (top > 0)
                top--;
        } else if (kk == K_HOME)
            top = 0;
        else if (kk == K_END)
            top = nlines > H ? nlines - H : 0;
        else if (kk == 'r' || kk == 'R') {
            compose(1);
            if (!strcmp(msg, "Sent.") && box == 1)
                m_flag[k] |= F_ANS;
            out("\033[2J");
        } else if (kk == 'd' || kk == 'D') {
            if (delete_message(k))
                return;
        }
    }
}

void known_bridge()                     // the PC that the command "bridge" has set: "http://HOST:PORT", "mail 1143 1025"
{
    char b[128], *p, *q = c_via;
    int fd = open("/etc/bridge", O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, b, 127);
    if (fd >= 0)
        close(fd);
    b[n > 0 ? n : 0] = 0;
    if (n < 8)
        return;
    for (p = b + 7; *p > ' ' && *p != ':' && *p != '/' && q < c_via + 39; p++)
        *q++ = *p;
    *q = 0;
    while (*p && *p != '\n')
        p++;
    if (*p && p[1] == 'm') {
        c_viport = (int)atol10(p + 6);
        for (p += 6; *p > ' '; p++)
            ;
        c_vsport = (int)atol10(p + 1);
    }
}

void account()                          // the IMAP / SMTP account, asked and written to ~/.mailrc
{
    char d[8];
    if (!c_via[0])
        known_bridge();
    if (!ask("Your address (Name <me@example.com>): ", c_from, sizeof c_from))
        return;
    copyn(d, c_bridge || !c_imap[0] ? "y" : "n", sizeof d);
    if (!ask("Through the bridge on a PC (y), or straight to a server without TLS (n)? ", d, 2))
        return;
    c_bridge = d[0] != 'n' && d[0] != 'N';
    if (c_bridge) {
        if (!ask("The bridge's PC (its address): ", c_via, sizeof c_via))
            return;
        num(d, c_viport ? c_viport : 1143);
        if (!ask("Its IMAP port: ", d, sizeof d))
            return;
        c_viport = (int)atol10(d);
        num(d, c_vsport ? c_vsport : 1025);
        if (!ask("Its SMTP port: ", d, sizeof d))
            return;
        c_vsport = (int)atol10(d);
    } else {
        if (!ask("IMAP server (plain IMAP, no TLS): ", c_imap, sizeof c_imap))
            return;
        num(d, c_iport ? c_iport : 143);
        if (!ask("IMAP port: ", d, sizeof d))
            return;
        c_iport = (int)atol10(d);
        if (!c_smtp[0])
            copyn(c_smtp, c_imap, sizeof c_smtp);
        if (!ask("SMTP server: ", c_smtp, sizeof c_smtp))
            return;
        num(d, c_sport ? c_sport : 25);
        if (!ask("SMTP port: ", d, sizeof d))
            return;
        c_sport = (int)atol10(d);
    }
    if (!c_user[0])
        addr_of(c_from, c_user, sizeof c_user);
    if (!ask("User name: ", c_user, sizeof c_user))
        return;
    if (!ask("Password (empty: asked each time): ", c_pass, sizeof c_pass))
        return;
    imap_logout();
    copyn(msg, save_rc() ? "Saved in ~/.mailrc (only you can read it)" : "Cannot write ~/.mailrc", sizeof msg);
}

void ui()
{
    int k, last = -1;
    out("\033[0m\033[2J\033[?25l");
    load_box();
    for (;;) {
        if (sel < ltop)
            ltop = sel;
        if (sel >= ltop + H - 1)
            ltop = sel - (H - 2);
        list_draw();
        if (msg[0]) {
            status(msg);
            msg[0] = 0;
        } else
            status("RETURN read  c new  r reply  d del  TAB box  g get  a account  b bridge  q quit");
        k = key();
        if (k < 0 || k == 'q' || k == 'Q' || k == 3)
            break;
        if (k == K_DOWN && sel < nmsg - 1)
            sel++;
        else if (k == K_UP && sel > 0)
            sel--;
        else if (k == K_PGDN) {
            sel += H - 2;
            if (sel >= nmsg)
                sel = nmsg - 1;
        } else if (k == K_PGUP) {
            sel -= H - 2;
            if (sel < 0)
                sel = 0;
        } else if (k == 13 || k == 10 || k == K_RIGHT) {
            if (nmsg && !(m_flag[sel] & F_DEL) && open_message(sel)) {
                last = sel;
                reader(sel);
                out("\033[2J");
            }
        } else if (k == 'c' || k == 'C' || k == 'm') {
            compose(0);
            out("\033[2J");
        } else if (k == 'r' || k == 'R') {
            if (nmsg && open_message(sel)) {
                compose(1);
                out("\033[2J");
            }
        } else if (k == 'd' || k == 'D' || k == K_DEL) {
            if (nmsg && !(m_flag[sel] & F_DEL)) {
                delete_message(sel);
                if (sel < nmsg - 1)
                    sel++;
            }
        } else if (k == 'u' && box == 0 && nmsg) {
            m_flag[sel] &= ~F_DEL;      // (local: not deleted after all)
        } else if (k == 9) {
            if (box == 0)
                local_save(mbox);
            box = !box;
            sel = 0;
            load_box();
        } else if (k == 'g' || k == 'G') {
            if (box == 0)
                local_save(mbox);
            load_box();
        } else if (k == 'a' || k == 'A') {
            account();
            out("\033[2J");
        } else if (k == 'b' || k == 'B') {
            imap_logout();              // (a connection to the other one is no use now)
            c_bridge = !c_bridge;
            copyn(msg, c_bridge ? "Through the bridge: " : "Without the bridge, plain IMAP and SMTP: ", sizeof msg);
            addn(msg, srv_host(0)[0] ? srv_host(0) : "not set yet, a sets it up", sizeof msg);
            if (!save_rc())
                addn(msg, " (cannot write ~/.mailrc)", sizeof msg);
            if (box == 1)
                load_box();
        }
    }
    (void)last;
    if (box == 0 || local_dirty)
        local_save(mbox);
    imap_logout();
    out("\033[0m\033[2J\033[H\033[?25h");
    oflush();
}

// ---- without the screen ----
int tabs;                               // -T: the list for a program (deskmail): TABs between

void print_list()
{
    int k;
    char d[8];
    for (k = 0; k < nmsg; k++) {
        if (tabs) {                     // N or space, r or space, TAB from TAB subject TAB date
            say(1, m_flag[k] & F_SEEN ? " " : "N");
            say(1, m_flag[k] & F_ANS ? "r\t" : " \t");
            say(1, m_from[k]);
            say(1, "\t");
            say(1, m_subj[k]);
            say(1, "\t");
            say(1, m_date[k]);
            say(1, "\n");
            continue;
        }
        say(1, m_flag[k] & F_SEEN ? "  " : "N ");
        num(d, k + 1);
        say(1, d);
        say(1, "  ");
        say(1, m_from[k]);
        say(1, "  ");
        say(1, m_subj[k]);
        say(1, "  ");
        say(1, m_date[k]);
        say(1, "\n");
    }
}

void print_text()
{
    char b[200];
    int k, n;
    for (k = 0; k < nlines; k++) {
        n = text_line(k, b, sizeof b);
        write(1, b, n);
        write(1, "\n", 1);
    }
}

void print_reply()                      // mail -r: a reply to the message opened, for a program to
{                                       // edit: To, Subject, an empty line, the text quoted
    char b[200], w[120], t[160];
    int k, n;
    addr_of(h_reply[0] ? h_reply : h_from, w, sizeof w);
    say(1, "To: ");
    say(1, w);
    decode_words(h_subj, t, sizeof t);
    say(1, starts(t, "re:") ? "\nSubject: " : "\nSubject: Re: ");
    say(1, t);
    who_of(h_from, w, sizeof w);
    say(1, "\n\nOn ");
    say(1, h_date);
    say(1, ", ");
    say(1, w);
    say(1, " wrote:\n");
    for (k = 0; k < nlines; k++) {
        n = text_line(k, b, sizeof b);
        if (k < 6 && (starts(b, "From:") || starts(b, "To:") || starts(b, "Date:") || starts(b, "Subject:")
                      || starts(b, "Attached:")))
            continue;
        if (k < 7 && !n)
            continue;
        say(1, "> ");
        write(1, b, n);
        say(1, "\n");
    }
}

int read_stdin()                        // the text of mail -s: what comes on standard input
{
    int n;
    elen = 0;
    while (elen < BODYMAX && (n = read(0, ebody + elen, BODYMAX - elen)) > 0)
        elen += n;
    while (elen > 0 && ebody[elen - 1] == '\n')
        elen--;
    if (elen > 0 && ebody[elen - 1] == 4)
        elen--;
    return elen;
}

int setup()                             // root: /var/mail, and a mailbox for every user
{
    char buf[64], f[64], who[24], path[80], c;
    int fd, n, i, at = 0, len = 0, made = 0;
    unsigned uid = 0, gid = 0;
    if (geteuid() != 0) {
        say(2, "mail: --setup is root's (sudo mail --setup)\n");
        return 1;
    }
    copyn(path, MAILDIR, sizeof path);
    path[strlen(path) - 1] = 0;
    mkdir(path, 01777);
    chmod(path, 01777);                 // (anyone writes there; each removes only what is his)
    fd = open("/etc/passwd", O_RDONLY, 0);
    if (fd < 0)
        return 1;
    who[0] = 0;
    while ((n = read(fd, buf, 64)) > 0)
        for (i = 0; i < n; i++) {
            c = buf[i];
            if (c == ':' || c == '\n') {
                f[len] = 0;
                if (at == 0)
                    copyn(who, f, sizeof who);
                if (at == 2)
                    uid = atol10(f);
                if (at == 3)
                    gid = atol10(f);
                if (c == '\n' && who[0]) {
                    copyn(path, MAILDIR, sizeof path);
                    addn(path, who, sizeof path);
                    int m = open(path, O_RDONLY, 0);
                    if (m >= 0)
                        close(m);
                    else {
                        m = open(path, O_WRONLY | O_CREAT, 0622);
                        if (m >= 0) {
                            close(m);
                            made++;
                        }
                    }
                    chown(path, uid, gid);
                    chmod(path, 0622);  // the owner reads it, anyone adds to it
                    who[0] = 0;
                }
                if (c == '\n')
                    at = 0;
                else
                    at++;
                len = 0;
            } else if (len < 63)
                f[len++] = c;
        }
    close(fd);
    return 0;
}

void usage()
{
    say(1, "mail - email: between the users of this system, and over IMAP and SMTP\n"
        "  mail                     the mailboxes, full screen (TAB: local / IMAP)\n"
        "  mail -s SUBJECT TO ...   sends standard input (TO: a user, or an address with @)\n"
        "  mail -H [-i]             the list of the local mailbox (-i: the IMAP INBOX)\n"
        "  mail -p N [-i]           message N of that list, as text (-w COLS: so wide)\n"
        "  mail -d N [-i]           deletes message N;  mail -r N [-i]: a reply to it, quoted\n"
        "  mail -T [-i]             the list with TABs: flags, from, subject, date (for programs)\n"
        "  mail --setup             (root) /var/mail and a mailbox for every user\n"
        "  mail -c FILE  -f MBOX    another account file, another local mailbox\n"
        "TO may be the beginning of a contact's name (~/.contacts); TAB after it in To: writes the address.\n"
        "The account is in ~/.mailrc (the key a writes it): from, bridge on|off, via HOST IMAPPORT\n"
        "SMTPPORT (the bridge), imap HOST PORT, smtp HOST PORT (bridge off), user, pass, tz. The M4\n"
        "has no TLS: LinCPC Bridge on a PC has it (man bridge).\n");
}

int once(int argc, char **argv)
{
    char info[64], d[8];
    int a, tty, imap = 0, list = 0, pr = 0, sending = 0, del = 0, rep = 0, wide = 79;
    stackguard();
    whoami();
    copyn(tname, "/tmp/ml", sizeof tname);
    num(d, getpid());
    addn(tname, d, sizeof tname);
    copyn(rname, tname, sizeof rname);
    addn(tname, "t", sizeof tname);
    addn(rname, "r", sizeof rname);
    e_to[0] = e_subj[0] = 0;
    for (a = 1; a < argc; a++) {
        if (!strcmp(argv[a], "-h") || !strcmp(argv[a], "--help")) {
            usage();
            return 0;
        } else if (!strcmp(argv[a], "--setup"))
            return setup();
        else if (!strcmp(argv[a], "-c") && a + 1 < argc)
            copyn(rcname, argv[++a], sizeof rcname);
        else if (!strcmp(argv[a], "-f") && a + 1 < argc)
            copyn(mbox, argv[++a], sizeof mbox);
        else if (!strcmp(argv[a], "-i"))
            imap = 1;
        else if (!strcmp(argv[a], "-H"))
            list = 1;
        else if (!strcmp(argv[a], "-p") && a + 1 < argc)
            pr = (int)atol10(argv[++a]);
        else if (!strcmp(argv[a], "-d") && a + 1 < argc)
            del = (int)atol10(argv[++a]);
        else if (!strcmp(argv[a], "-r") && a + 1 < argc)
            rep = (int)atol10(argv[++a]);
        else if (!strcmp(argv[a], "-w") && a + 1 < argc) {
            wide = (int)atol10(argv[++a]);
            if (wide < 20 || wide > 79)
                wide = 79;
        } else if (!strcmp(argv[a], "-T"))
            list = tabs = 1;
        else if (!strcmp(argv[a], "-s") && a + 1 < argc) {
            copyn(e_subj, argv[++a], sizeof e_subj);
            sending = 1;
        } else if (argv[a][0] == '-') {
            say(2, "mail: what is ");
            say(2, argv[a]);
            say(2, "? (mail -h)\n");
            return 2;
        } else {
            if (e_to[0])
                addn(e_to, ",", sizeof e_to);
            addn(e_to, argv[a], sizeof e_to);
            sending = 1;
        }
    }
    load_rc();
    quiet = sending || list || pr || del || rep;
    if (sending) {
        if (!e_to[0]) {
            say(2, "mail: to whom?\n");
            return 2;
        }
        read_stdin();
        if (!send_mail()) {
            say(2, "mail: ");
            say(2, msg);
            say(2, "\n");
            return 1;
        }
        return 0;
    }
    if (list || pr || del || rep) {
        int which = pr ? pr : del ? del : rep;
        W = wide;
        box = imap;
        if (!load_box() || which > nmsg) {
            say(2, "mail: ");
            say(2, which > nmsg && !msg[0] ? "no such message" : msg);
            say(2, "\n");
            imap_logout();
            return 1;
        }
        if (list)
            print_list();
        if (pr) {
            if (!open_message(pr - 1)) {
                say(2, "mail: ");
                say(2, msg);
                say(2, "\n");
                imap_logout();
                return 1;
            }
            print_text();
            if (box == 0)
                local_save(mbox);
        }
        if (rep) {
            if (!open_message(rep - 1)) {
                say(2, "mail: ");
                say(2, msg);
                say(2, "\n");
                imap_logout();
                return 1;
            }
            print_reply();
        }
        if (del) {
            if (!delete_message(del - 1) || (box == 0 && !local_save(mbox))) {
                say(2, "mail: ");
                say(2, msg[0] ? msg : "cannot delete it");
                say(2, "\n");
                imap_logout();
                return 1;
            }
        }
        imap_logout();
        unlink(tname);
        unlink(rname);
        return 0;
    }
    if (!isatty(0)) {                   // (the screen wants keys)
        say(2, "mail: not a terminal: mail -s, -H or -p (mail -h)\n");
        return 2;
    }
    tty = ioctl(1, TIOCGTTY, 0);
    if (tty >= 0 && sysinfo(SI_TERM, tty, info) >= 0 && info[2] > 4) {
        W = info[1] > 80 ? 80 : info[1];
        H = info[2] - 1;
    }
    ttymode(0, RAW);
    ui();
    ttymode(0, COOKED);
    unlink(tname);
    unlink(rname);
    return 0;
}

// ---- mail --serve: one mail for many commands (plan item 145) ----
// Mail's window on the desktop starts mail for everything it does, and loading mail was 2 of
// the 5 seconds a message took. So it starts `mail --serve` once and writes it a line for each
// thing: where the output goes, where the input comes from, where what mail says of a failure
// goes ("-": nowhere), and the arguments, with a TAB between them. mail does that as if it had
// been started with those arguments (rerun: the program from its start, its data as new, not
// loaded again) and answers with one digit, how it ended. The lines come on descriptor 3, the
// answers go to 4; when the lines end, mail ends.
char sv[200], sv2[160];

void serve_next(int st)
{
    char c = 0;
    int n = 0, f, at = 0;
    if (st >= 0) {                      // the one before: its files closed, then how it ended
        oflush();
        close(0);
        close(1);
        close(2);
        c = '0' + (st > 9 ? 9 : st);
        write(4, &c, 1);
        c = 0;
    }
    while (read(3, &c, 1) == 1 && c != '\n')
        if (n < (int)sizeof sv - 1)
            sv[n++] = c;
    if (c != '\n')
        exit(0);                        // the window is gone
    sv[n] = 0;
    for (f = 0; f < 3; f++) {           // output, input, errors: descriptors 1, 0, 2
        int to = f == 0 ? 1 : f == 1 ? 0 : 2, e = at, fd;
        while (sv[e] && sv[e] != '\t')
            e++;
        if (sv[e])
            sv[e++] = 0;
        if (sv[at] != '-' || sv[at + 1]) {
            fd = f == 1 ? open(sv + at, O_RDONLY, 0) : open(sv + at, O_WRONLY | O_CREAT | O_TRUNC, 0600);
            if (fd >= 0 && fd != to) {
                dup2(fd, to);
                close(fd);
            }
        }
        at = e;
    }
    copyn(sv2, "--served ", sizeof sv2);
    addn(sv2, sv + at, sizeof sv2);
    rerun(sv2);
}

int main(int argc, char **argv)
{
    int served = argc > 1 && !strcmp(argv[1], "--served"), r;
    if (argc > 1 && !strcmp(argv[1], "--serve")) {
        dup2(0, 3);
        dup2(1, 4);
        close(0);
        close(1);
        serve_next(-1);
    }
    if (served) {
        argv[1] = argv[0];
        argv++;
        argc--;
    }
    r = once(argc, argv);
    if (served)
        serve_next(r);
    return r;
}
