// kex.cpp - the versions, the key exchange curve25519-sha256 (RFC 8731) signed with the host
// key ssh-ed25519, and the keys of aes128-gcm@openssh.com (RFC 4253, 7.2).
//
// Two scalar multiplications are minutes each on a CPC and do not depend on the client, so they
// are made before one calls (prepare): the ephemeral key pair, and the nonce of the signature
// with its point R (ed25519.h). On the path of a login is the one that cannot be prepared,
// X25519 of the client's key (about 2.5 minutes), then hashes and a little arithmetic.
#include "sshd.h"

unsigned char g_sid[32];
unsigned char g_pool[32];
long g_rcount;
unsigned char g_ha[32], g_hpub[32];     // the host key: its scalar a, its public point A
unsigned char g_eph[32], g_qs[32];      // the ephemeral key and its public half
unsigned char g_nr[32], g_npt[32];       // the signature's nonce r and R = rB
int g_ready;                            // all four are there and unused
int g_kexes;                            // key exchanges so far on this connection
char g_vc[256];                         // the client's version (V_C)
unsigned char *g_is;                    // our KEXINIT (I_S)
int g_isn;

// randomness: a pool of 32 bytes, stirred with what the platform can find, and taken out
// through SHA-256 so that what comes out tells nothing of the pool
void rnd_bytes(unsigned char *p, int n)
{
    struct sha256 s;
    unsigned char b[32], c[4];
    int k;
    while (n > 0) {
        pf_stir(g_pool);
        put32(c, g_rcount);
        g_rcount++;
        sha256_init(&s);
        sha256_add(&s, g_pool, 32);
        sha256_add(&s, c, 4);
        sha256_add(&s, (unsigned char *)"out", 3);
        sha256_done(&s, b);
        sha256_init(&s);                // and the pool goes on, one way
        sha256_add(&s, g_pool, 32);
        sha256_add(&s, c, 4);
        sha256_done(&s, g_pool);
        k = n < 32 ? n : 32;
        memcpy(p, b, k);
        p += k;
        n -= k;
    }
}

int key_blob(unsigned char *b, unsigned char *pub)      // string "ssh-ed25519", string A: 51 bytes
{
    put32(b, 11);
    memcpy(b + 4, "ssh-ed25519", 11);
    put32(b + 15, 32);
    memcpy(b + 19, pub, 32);
    return 51;
}

// the host key file: the 32-byte secret seed, then the public key (64 bytes, root's alone)
int host_key(const char *path)
{
    unsigned char k[64], h[64], pre[32], blob[51];
    char fp[48];
    struct sha256 s;
    if (pf_load(path, k, 64) == 64) {
        ed_hash(h, 0, 0, k, 32);        // a from the seed, as ed25519_key has it
        h[0] = h[0] & 248;
        h[31] = (h[31] & 127) | 64;
        memcpy(g_ha, h, 32);
        memcpy(g_hpub, k + 32, 32);
    } else {
        say("no host key: making one (on a CPC about 3.5 minutes, once)");
        rnd_bytes(k, 32);
        ed25519_key(g_ha, pre, g_hpub, k);
        memcpy(k + 32, g_hpub, 32);
        if (pf_save(path, k, 64) < 0) {
            say2("cannot write the host key ", path);
            return -1;
        }
    }
    memset(k, 0, 32);
    memset(h, 0, 64);
    sha256_init(&s);
    sha256_add(&s, blob, key_blob(blob, g_hpub));
    sha256_done(&s, h);
    strcpy(fp, "host key ED25519 SHA256:");
    b64(fp + strlen(fp), h, 32);
    say(fp);
    return 0;
}

void prepare()
{
    unsigned char rnd[64];
    long t;
    if (g_ready)
        return;
    say("preparing the next key exchange (on a CPC about 6 minutes)");
    t = pf_ticks();
    rnd_bytes(g_eph, 32);
    x25519(g_qs, g_eph, x25519_base);
    rnd_bytes(rnd, 64);
    ed25519_nonce(g_nr, g_npt, rnd);
    memset(rnd, 0, 64);
    g_ready = 1;
    if (g_debug) {
        printf("sshd: prepared in %ld s\n", (pf_ticks() - t) / 50);
    }
}

int version()
{
    int i, lines = 0;
    unsigned char *p;
    char v[32];
    strcpy(v, SSHD_VERSION);
    strcat(v, "\r\n");
    if (pf_send(g_sock, (unsigned char *)v, strlen(v)) < 0)
        return -1;
    for (;;) {
        for (i = 0; i < g_rxn && g_rx[i] != '\n'; i++)
            ;
        if (i < g_rxn) {                // a line: the version, or text before it (RFC 4253, 4.2)
            p = g_rx;
            if (i > 0 && p[i - 1] == '\r')
                p[i - 1] = 0;
            p[i] = 0;
            if (memcmp(p, "SSH-", 4) == 0) {
                if (memcmp(p, "SSH-2.0-", 8) && memcmp(p, "SSH-1.99-", 9)) {
                    say("a client of another protocol version");
                    return -1;
                }
                if (i > 250)
                    return -1;
                strcpy(g_vc, (char *)p);
                g_rxn -= i + 1;
                memmove(g_rx, g_rx + i + 1, g_rxn);
                say2("client ", g_vc);
                return 0;
            }
            g_rxn -= i + 1;
            memmove(g_rx, g_rx + i + 1, g_rxn);
            if (++lines > 20)
                return -1;
            continue;
        }
        if (g_rxn > 300)
            return -1;
        i = pkt_fill();
        if (i < 0)
            return -1;
        if (i == 0)
            pf_nap();
    }
}

void h_str(struct sha256 *s, unsigned char *p, int n)  // a string into the exchange hash
{
    unsigned char b[4];
    put32(b, n);
    sha256_add(s, b, 4);
    sha256_add(s, p, n);
}

void h_mpint(struct sha256 *s, unsigned char *k)        // the shared secret, as an mpint (RFC 8731:
{                                                       // its 32 bytes as a number, high byte first)
    unsigned char b[5];
    int i = 0, n;
    while (i < 32 && !k[i])
        i++;
    n = 32 - i;
    if (n && (k[i] & 128)) {            // a 0 in front, or it would be negative
        put32(b, n + 1);
        b[4] = 0;
        sha256_add(s, b, 5);
    } else {
        put32(b, n);
        sha256_add(s, b, 4);
    }
    sha256_add(s, k + i, n);
}

// a key of RFC 4253, 7.2: SHA-256(K, H, letter, session id); 16 or 12 of its bytes are used
void derive(unsigned char *out, unsigned char *k, unsigned char *h, int letter)
{
    struct sha256 s;
    unsigned char c[1];
    c[0] = letter;
    sha256_init(&s);
    h_mpint(&s, k);
    sha256_add(&s, h, 32);
    sha256_add(&s, c, 1);
    sha256_add(&s, g_sid, 32);
    sha256_done(&s, out);
}

int fail(const char *why)
{
    disconnect(3, why);                 // SSH_DISCONNECT_KEY_EXCHANGE_FAILED
    return -1;
}

int kex()
{
    struct sha256 hs;
    unsigned char cookie[16], k[32], h[32], sig[64], blob[51], key[32], iv[32];
    unsigned char *kl, *hk, *ec, *es, *cc, *cs, *q;
    int kn, hn, ecn, esn, ccn, csn, qn, i, strict, follows, guessed;
    long t, seq;
    // ours first: what we take, and kex-strict-s (Terrapin, CVE-2023-48795)
    out_begin(M_KEXINIT);
    rnd_bytes(cookie, 16);
    out_bytes(cookie, 16);
    out_cstr("curve25519-sha256,curve25519-sha256@libssh.org,kex-strict-s-v00@openssh.com");
    out_cstr("ssh-ed25519");
    out_cstr("aes128-gcm@openssh.com");
    out_cstr("aes128-gcm@openssh.com");
    out_cstr("hmac-sha2-256");          // (GCM needs none; the lists must not be empty)
    out_cstr("hmac-sha2-256");
    out_cstr("none");
    out_cstr("none");
    out_cstr("");
    out_cstr("");
    out_byte(0);
    out_u32(0);
    if (!g_is)
        g_is = (unsigned char *)malloc(300);
    if (!g_is)
        return -1;
    g_isn = g_on;
    memcpy(g_is, g_out, g_on);
    if (pkt_send() < 0)
        return -1;
    if (pkt_wait() < 0)
        return -1;
    if (g_in[0] != M_KEXINIT)
        return fail("KEXINIT expected");
    g_at = 17;
    kl = in_str(&kn);
    hk = in_str(&hn);
    ec = in_str(&ecn);
    es = in_str(&esn);
    in_str(&i);
    in_str(&i);
    cc = in_str(&ccn);
    cs = in_str(&csn);
    in_str(&i);
    in_str(&i);
    follows = in_byte();
    if (g_bad)
        return fail("a KEXINIT that cannot be read");
    if (!list_has(kl, kn, "curve25519-sha256") && !list_has(kl, kn, "curve25519-sha256@libssh.org"))
        return fail("no key exchange in common (curve25519-sha256)");
    if (!list_has(hk, hn, "ssh-ed25519"))
        return fail("no host key type in common (ssh-ed25519)");
    if (!list_has(ec, ecn, "aes128-gcm@openssh.com") || !list_has(es, esn, "aes128-gcm@openssh.com"))
        return fail("no cipher in common (aes128-gcm@openssh.com)");
    if (!list_has(cc, ccn, "none") || !list_has(cs, csn, "none"))
        return fail("no compression in common (none)");
    strict = list_has(kl, kn, "kex-strict-c-v00@openssh.com");
    // a guess of the client's that is not ours: the packet it sent on that guess is not for us
    guessed = kn >= 17 && (memcmp(kl, "curve25519-sha256", 17) == 0) && hn >= 11 && memcmp(hk, "ssh-ed25519", 11) == 0;
    sha256_init(&hs);
    h_str(&hs, (unsigned char *)g_vc, strlen(g_vc));
    h_str(&hs, (unsigned char *)SSHD_VERSION, strlen(SSHD_VERSION));
    h_str(&hs, g_in, g_inn);
    h_str(&hs, g_is, g_isn);
    for (;;) {
        if (pkt_wait() < 0)
            return -1;
        if (follows && !guessed) {
            follows = 0;
            continue;
        }
        break;
    }
    if (g_in[0] != M_KEX_ECDH_INIT)
        return fail("KEX_ECDH_INIT expected");
    g_at = 1;
    q = in_str(&qn);
    if (!q || qn != 32)
        return fail("the client's key is not 32 bytes");
    say("key exchange: X25519 (on a CPC about 2.5 minutes)");
    t = pf_ticks();
    x25519(k, g_eph, q);
    for (i = 0; i < 32 && !k[i]; i++)
        ;
    if (i == 32)
        return fail("a shared secret of 0");
    h_str(&hs, blob, key_blob(blob, g_hpub));
    h_str(&hs, q, 32);
    h_str(&hs, g_qs, 32);
    h_mpint(&hs, k);
    sha256_done(&hs, h);
    if (!g_kexes)
        memcpy(g_sid, h, 32);
    g_kexes++;
    ed25519_finish(sig, g_npt, g_nr, h, 32, g_ha, g_hpub);
    g_ready = 0;                        // the ephemeral key and the nonce are spent
    memset(g_eph, 0, 32);
    memset(g_nr, 0, 32);
    out_begin(M_KEX_ECDH_REPLY);
    out_str(blob, 51);
    out_str(g_qs, 32);
    out_u32(83);                        // the signature: string "ssh-ed25519", string R || S
    out_cstr("ssh-ed25519");
    out_str(sig, 64);
    if (pkt_send() < 0)
        return -1;
    out_begin(M_NEWKEYS);
    if (pkt_send() < 0)
        return -1;
    if (g_debug)
        printf("sshd: key exchange %ld s%s\n", (pf_ticks() - t) / 50, strict ? ", strict" : "");
    seq = g_txd.seq;
    derive(iv, k, h, 'B');              // server to client: IV B, key D
    derive(key, k, h, 'D');
    dir_keys(&g_txd, key, iv);
    if (!strict)
        g_txd.seq = seq;
    if (pkt_wait() < 0)
        return -1;
    if (g_in[0] != M_NEWKEYS)
        return fail("NEWKEYS expected");
    seq = g_rxd.seq;
    derive(iv, k, h, 'A');              // client to server: IV A, key C
    derive(key, k, h, 'C');
    dir_keys(&g_rxd, key, iv);
    if (!strict)
        g_rxd.seq = seq;
    memset(k, 0, 32);
    memset(key, 0, 32);
    return 0;
}
