// auth.cpp - the user's login (RFC 4252): by password, against /etc/shadow, as login does it.
// The hash is LinCPC's "$S$" (src/u1/crypt.asm; tools/mkpasswd.py is its reference): Speck64/128
// in a Davies-Meyer chain over the password's blocks of 16 bytes, from the salt and "LinC", 32
// times over. A locked account has "!" in front of its hash, which is then no "$S$".
#include "sshd.h"

const char *g_shadow = "/etc/shadow";
const char *g_passwd = "/etc/passwd";

unsigned long rol32(unsigned long v, int n)
{
    return (v << n) | (v >> (32 - n));
}

unsigned long le32(unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

void put_le32(unsigned char *p, unsigned long v)
{
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

// h (8 bytes, the salt and "LinC" at first) = the hash of the password
void pw_hash(unsigned char *h, const char *pass)
{
    unsigned char d[32];
    unsigned long x, y, k, l[3], nl;
    int n = strlen(pass), nb, s, b, i;
    if (n > 31)
        n = 31;
    memset(d, 0, 32);
    memcpy(d, pass, n);
    d[n] = 128;
    nb = n + 1 > 16 ? 2 : 1;
    for (s = 0; s < 32; s++)
        for (b = 0; b < nb; b++) {
            k = le32(d + 16 * b);
            l[0] = le32(d + 16 * b + 4);
            l[1] = le32(d + 16 * b + 8);
            l[2] = le32(d + 16 * b + 12);
            y = le32(h);
            x = le32(h + 4);
            for (i = 0; i < 27; i++) {  // Speck64/128
                x = (rol32(x, 24) + y) ^ k;
                y = rol32(y, 3) ^ x;
                nl = (k + rol32(l[i % 3], 24)) ^ (unsigned long)i;
                k = rol32(k, 3) ^ nl;
                l[i % 3] = nl;
            }
            put_le32(h, le32(h) ^ y);   // Davies-Meyer: what came out xor what went in
            put_le32(h + 4, le32(h + 4) ^ x);
        }
    memset(d, 0, 32);
}

int hexval(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

int pw_check(const char *field, const char *pass)       // "$S$salt$hash" against pass: 1 or 0
{
    unsigned char h[8], want[8];
    int i, a, b;
    if (memcmp(field, "$S$", 3) || field[11] != '$')
        return 0;
    for (i = 0; i < 4; i++) {
        a = hexval(field[3 + 2 * i]);
        b = hexval(field[4 + 2 * i]);
        if (a < 0 || b < 0)
            return 0;
        h[i] = a * 16 + b;
    }
    memcpy(h + 4, "LinC", 4);
    for (i = 0; i < 8; i++) {
        a = hexval(field[12 + 2 * i]);
        b = hexval(field[13 + 2 * i]);
        if (a < 0 || b < 0)
            return 0;
        want[i] = a * 16 + b;
    }
    pw_hash(h, pass);
    return memcmp(h, want, 8) == 0;
}

// field n (0, 1, ...) of the line of path that begins "user:"; 0 when there is none
char g_file[1024];

char *field_of(const char *path, const char *user, int n, char *to, int size)
{
    int len = pf_load(path, (unsigned char *)g_file, 1023), u = strlen(user), i = 0, j, k;
    if (len < 0)
        return 0;
    g_file[len] = 0;
    while (i < len) {
        for (j = i; j < len && g_file[j] != '\n'; j++)
            ;
        if (j - i > u && memcmp(g_file + i, user, u) == 0 && g_file[i + u] == ':') {
            k = i;
            while (n && k < j) {
                if (g_file[k] == ':')
                    n--;
                k++;
            }
            if (n)
                return 0;
            for (n = 0; k < j && g_file[k] != ':' && g_file[k] != '\r' && n < size - 1; k++)
                to[n++] = g_file[k];
            to[n] = 0;
            return to;
        }
        i = j + 1;
    }
    return 0;
}

int pf_user(const char *user, const char *pass)
{
    char f[40];
    int ok;
    if (!user[0] || !field_of(g_shadow, user, 1, f, 40))
        return -1;
    ok = pw_check(f, pass);
    memset(g_file, 0, 1024);
    if (!ok || !field_of(g_passwd, user, 2, f, 40))
        return -1;
    return atoi(f);
}

int auth()
{
    unsigned char *p;
    char user[32], pass[64];
    int n, tries = 0, uid, i;
    if (pkt_wait() < 0)
        return -1;
    g_at = 1;
    if (g_in[0] != M_SERVICE_REQUEST || !in_is("ssh-userauth")) {
        disconnect(7, "ssh-userauth expected");         // SERVICE_NOT_AVAILABLE
        return -1;
    }
    out_begin(M_SERVICE_ACCEPT);
    out_cstr("ssh-userauth");
    if (pkt_send() < 0)
        return -1;
    for (;;) {
        if (pkt_wait() < 0)
            return -1;
        if (g_in[0] == M_DISCONNECT)
            return -1;
        if (g_in[0] != M_USERAUTH_REQUEST) {
            out_begin(M_UNIMPLEMENTED);
            out_u32(g_rxd.seq - 1);
            pkt_send();
            continue;
        }
        g_at = 1;
        p = in_str(&n);
        if (!p || n > 31) {
            disconnect(2, "a user name too long");      // PROTOCOL_ERROR
            return -1;
        }
        memcpy(user, p, n);
        user[n] = 0;
        if (in_is("ssh-connection") && in_is("password")) {
            in_byte();
            p = in_str(&n);
            if (p && n < 64) {
                memcpy(pass, p, n);
                pass[n] = 0;
                for (i = 0; i < n; i++)
                    p[i] = 0;
                uid = pf_user(user, pass);
                memset(pass, 0, 64);
                if (uid >= 0) {
                    out_begin(M_USERAUTH_SUCCESS);
                    if (pkt_send() < 0)
                        return -1;
                    say2("logged in: ", user);
                    return uid;
                }
            }
            say2("wrong password for ", user);
            for (i = 0; i < 100; i++)   // two seconds for each wrong one
                pf_nap();
            if (++tries >= 5) {
                disconnect(14, "too many wrong passwords");     // NO_MORE_AUTH_METHODS_AVAILABLE
                return -1;
            }
        }
        out_begin(M_USERAUTH_FAILURE);  // ("none", "publickey", ...: only a password will do)
        out_cstr("password");
        out_byte(0);
        if (pkt_send() < 0)
            return -1;
    }
}
