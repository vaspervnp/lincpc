/* pwcheck.h - a user's password against /etc/shadow, and the user's line of /etc/passwd
   (plan item 185: the desktop's login at boot)

   The hash is LinCPC's "$S$" (src/u1/crypt.asm; tools/mkpasswd.py is its reference; the same
   functions are in sdk/sshd/auth.cpp, whose program stays as it is): Speck64/128 in a
   Davies-Meyer chain over the password's blocks of 16 bytes, from the salt and "LinC", 32 times
   over. A locked account has "!" in front of its hash, which is then no "$S$". */
#ifndef DESK_PWCHECK_H
#define DESK_PWCHECK_H
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

/* h (8 bytes, the salt and "LinC" at first) = the hash of the password.
   The cipher's words are kept as bytes (the low one first, on a Z80 as on a PC) at fixed
   places: its rotations, by 8 and by 3, are then moves of bytes and a shift of three; as shifts
   of a long they go bit by bit, 32 of them a rotation, and a password is 3456 rotations. With
   that, and nothing called inside the rounds, a check takes half the time. */
unsigned char pw_bx[4], pw_by[4], pw_bk[4], pw_bl[12];

void pw_hash(unsigned char *h, const char *pass)
{
    unsigned char d[32], *lj, t;
    int n = strlen(pass), nb, s, b, i, j;
    if (n > 31)
        n = 31;
    memset(d, 0, 32);
    memcpy(d, pass, n);
    d[n] = 128;
    nb = n + 1 > 16 ? 2 : 1;
    for (s = 0; s < 32; s++)
        for (b = 0; b < nb; b++) {
            memcpy(pw_bk, d + 16 * b, 4);       /* the block is the cipher's key: k, l0, l1, l2 */
            memcpy(pw_bl, d + 16 * b + 4, 12);
            memcpy(pw_by, h, 4);
            memcpy(pw_bx, h + 4, 4);
            j = 0;
            for (i = 0; i < 27; i++) {          /* Speck64/128 (j: i mod 3) */
                t = pw_bx[0];                   /* x = (ror8(x) + y) ^ k */
                pw_bx[0] = pw_bx[1];
                pw_bx[1] = pw_bx[2];
                pw_bx[2] = pw_bx[3];
                pw_bx[3] = t;
                *(unsigned long *)pw_bx = (*(unsigned long *)pw_bx + *(unsigned long *)pw_by) ^ *(unsigned long *)pw_bk;
                t = pw_by[3] >> 5;              /* y = rol3(y) ^ x */
                *(unsigned long *)pw_by = *(unsigned long *)pw_by << 3;
                pw_by[0] = pw_by[0] | t;
                *(unsigned long *)pw_by = *(unsigned long *)pw_by ^ *(unsigned long *)pw_bx;
                lj = pw_bl + 4 * j;             /* l[j] = (k + ror8(l[j])) ^ i */
                t = lj[0];
                lj[0] = lj[1];
                lj[1] = lj[2];
                lj[2] = lj[3];
                lj[3] = t;
                *(unsigned long *)lj = (*(unsigned long *)pw_bk + *(unsigned long *)lj) ^ (unsigned long)i;
                t = pw_bk[3] >> 5;              /* k = rol3(k) ^ l[j] */
                *(unsigned long *)pw_bk = *(unsigned long *)pw_bk << 3;
                pw_bk[0] = pw_bk[0] | t;
                *(unsigned long *)pw_bk = *(unsigned long *)pw_bk ^ *(unsigned long *)lj;
                if (++j == 3)
                    j = 0;
            }
            for (i = 0; i < 4; i++) {           /* Davies-Meyer: what came out xor what went in */
                h[i] = h[i] ^ pw_by[i];
                h[4 + i] = h[4 + i] ^ pw_bx[i];
            }
        }
    memset(d, 0, 32);
    memset(pw_bk, 0, 4);
    memset(pw_bl, 0, 12);
}

int pw_hex(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

int pw_check(const char *field, const char *pass)       /* "$S$salt$hash" against pass: 1 or 0 */
{
    unsigned char h[8], want[8];
    int i, a, b;
    if (memcmp(field, "$S$", 3) || field[11] != '$')
        return 0;
    for (i = 0; i < 4; i++) {
        a = pw_hex(field[3 + 2 * i]);
        b = pw_hex(field[4 + 2 * i]);
        if (a < 0 || b < 0)
            return 0;
        h[i] = a * 16 + b;
    }
    memcpy(h + 4, "LinC", 4);
    for (i = 0; i < 8; i++) {
        a = pw_hex(field[12 + 2 * i]);
        b = pw_hex(field[13 + 2 * i]);
        if (a < 0 || b < 0)
            return 0;
        want[i] = a * 16 + b;
    }
    pw_hash(h, pass);
    return memcmp(h, want, 8) == 0;
}

#ifndef PW_FILE                          /* (a program with a buffer of that size to lend says where it is) */
char pw_file[1024];                     /* a file of /etc (what is past 1023 bytes of it is not seen) */
#else
#define pw_file PW_FILE
#endif

/* The line of `path` whose field `key` (0, 1 ...) is `value`, into `line` (the fields ended by
   0s, `at` where each of the first seven starts): 1, or 0 when there is none. */
int pw_line(const char *path, int key, const char *value, char *line, int size, char **at)
{
    int fd = open(path, O_RDONLY, 0), len, i = 0, j, k, n;
    if (fd < 0)
        return 0;
    len = read(fd, pw_file, 1023);
    close(fd);
    if (len < 0)
        len = 0;
    pw_file[len] = 0;
    while (i < len) {
        for (j = i; j < len && pw_file[j] != '\n'; j++)
            ;
        if (j - i < size) {
            memcpy(line, pw_file + i, j - i);
            line[j - i] = 0;
            n = 0;
            at[0] = line;
            for (k = 0; line[k]; k++)
                if (line[k] == ':' && n < 6) {
                    line[k] = 0;
                    at[++n] = line + k + 1;
                } else if (line[k] == '\r')
                    line[k] = 0;
            while (n < 6)
                at[++n] = line + k;     /* (fields it has not: empty) */
            if (!strcmp(at[key], value)) {
                memset(pw_file, 0, 1024);
                return 1;
            }
        }
        i = j + 1;
    }
    memset(pw_file, 0, 1024);
    return 0;
}

/* the user's number when the name and the password are right, -1 when not */
int pw_user(const char *user, const char *pass)
{
    char line[128], *f[7];
    int ok;
    if (!user[0] || !pw_line("/etc/shadow", 0, user, line, sizeof line, f))
        return -1;
    ok = pw_check(f[1], pass);
    memset(line, 0, sizeof line);
    if (!ok || !pw_line("/etc/passwd", 0, user, line, sizeof line, f))
        return -1;
    return atoi(f[2]);
}

/* the number that /etc/login.defs gives a key ("KEY number"), or dflt */
int pw_def(const char *key, int dflt)
{
    int fd = open("/etc/login.defs", O_RDONLY, 0), len, i = 0, k = strlen(key);
    if (fd < 0)
        return dflt;
    len = read(fd, pw_file, 1023);
    close(fd);
    if (len < 0)
        len = 0;
    pw_file[len] = 0;
    while (i + k < len) {
        if (!memcmp(pw_file + i, key, k) && (pw_file[i + k] == ' ' || pw_file[i + k] == 9)) {
            i += k;
            while (pw_file[i] == ' ' || pw_file[i] == 9)
                i++;
            return atoi(pw_file + i);
        }
        while (pw_file[i] && pw_file[i] != '\n')
            i++;
        if (pw_file[i])
            i++;
    }
    return dflt;
}

int pw_cum[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};

/* today in days since 1/1/2000, as the account tools count them (pol_today of src/u1/account.asm) */
int pw_today()
{
    struct lc_time t;
    int y, d;
    if (gettime(&t) < 0)
        return 0;
    y = t.year - 2000;
    d = y * 365 + (y + 3) / 4 + pw_cum[(t.month & 255) - 1] + (t.day & 255) - 1;
    if (!(y & 3) && (t.month & 255) >= 3)
        d++;                            /* past February of a leap year */
    return d;
}

/* 1: the user's password is past its days and must be changed before a session. The third
   field of the shadow record is "failed logins,day it was set" (no day: not known, and good);
   passwd -e makes the day 0; PASS_MAX_DAYS of /etc/login.defs says how long one lasts (0: for
   ever). login asks for the new one then; a program that cannot sends the user there. */
int pw_expired(const char *user)
{
    char line[128], *f[7], *p;
    int day, max;
    if (!pw_line("/etc/shadow", 0, user, line, sizeof line, f))
        return 0;
    p = strchr(f[2], ',');
    if (!p || p[1] < '0' || p[1] > '9')
        return 0;
    day = atoi(p + 1);
    if (!day)
        return 1;
    max = pw_def("PASS_MAX_DAYS", 0);
    return max > 0 && day + max < pw_today();
}

/* 1: a user that is there and whose account is not locked */
int pw_open(const char *user)
{
    char line[128], *f[7];
    return pw_line("/etc/shadow", 0, user, line, sizeof line, f) && f[1][0] != '!';
}

#endif
