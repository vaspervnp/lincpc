// pkt.cpp - the binary packet protocol (RFC 4253, 6), and aes128-gcm@openssh.com once the
// keys are there (RFC 5647, 7.3, as OpenSSH has it): the packet's length stays in clear and is
// the GCM's additional data, the rest (padding length, payload, padding: whole blocks) is
// encrypted, and a 16-byte tag follows. The IV is 4 fixed bytes and a count of 64 bits, one up
// for every packet; a packet's key stream starts at counter 2 of it, the tag's mask is counter 1.
#include "sshd.h"

int g_sock = -1;
struct Dir g_rxd, g_txd;
unsigned char *g_rx, *g_tx;
int g_rxn;
int g_pend;                             // the bytes of the last packet, still at the front of g_rx

long g_tcry, g_tsend, g_tfill;          // (sshd -d: fiftieths spent sealing, sending, reading)
long g_nout;                            // packets sent

void consume()                          // the packet that g_in shows is done with
{
    if (g_pend) {
        g_rxn -= g_pend;
        memmove(g_rx, g_rx + g_pend, g_rxn);
        g_pend = 0;
    }
}

unsigned char *page_of(int n)           // n bytes at the start of a page (a GHASH table)
{
    unsigned char *p = (unsigned char *)malloc(n + 255);
    if (!p)
        return 0;
    return (unsigned char *)(((unsigned)p + 255) & ~255);
}

int pkt_init()
{
    aes_init();
    g_rx = (unsigned char *)malloc(RXMAX + 40);
    g_tx = (unsigned char *)malloc(TXMAX + 40);
    // what the server sends (a screen at a time) by the fast table; what the client sends (keys)
    // by the small one: 9K less memory
    g_txd.g8 = 1;
    g_txd.gt = page_of(4640);
    g_rxd.gt = (unsigned char *)malloc(304);
    if (!g_rx || !g_tx || !g_rxd.gt || !g_txd.gt) {
        printf("sshd: memory: rx %d tx %d gt %d %d\n", g_rx != 0, g_tx != 0, g_rxd.gt != 0, g_txd.gt != 0);
        return -1;
    }
    g_out = g_tx + 5;
    return 0;
}

void dir_keys(struct Dir *d, unsigned char *key, unsigned char *iv)
{
    unsigned char h[16];
    aes128_key(d->rk, key);
    memcpy(d->iv, iv, 12);
    memset(h, 0, 16);
    aes128_block(d->rk, h, h);          // H = E(K, 0)
    if (d->g8)
        ghash_table8(d->gt, h);
    else
        ghash_table(d->gt, h);
    d->on = 1;
    d->seq = 0;                         // strict key exchange: the count starts again
}

void gmul(struct Dir *d, unsigned char *x)
{
    if (d->g8)
        ghash_mul8(x, d->gt);
    else
        ghash_mul4(x, d->gt);
}

void gcm_ctr(struct Dir *d, unsigned char *p, int n)    // p ^= the key stream (n: whole blocks)
{
    unsigned char cb[16];
    memcpy(cb, d->iv, 12);
    put32(cb + 12, 2);
    aes128_ctr(d->rk, cb, p, n);        // (block after block in the library: plan item 211)
}

// x = the tag of the packet: GHASH of the 4 bytes of its length and of c (n bytes, whole
// blocks), masked with E(K, IV || 1)
void gcm_tag(struct Dir *d, unsigned char *aad, unsigned char *c, int n, unsigned char *x)
{
    unsigned char cb[16];
    long bits = (long)n * 8;
    int i, k;
    memset(x, 0, 16);
    for (k = 0; k < 4; k++)
        x[k] = aad[k];
    gmul(d, x);
    if (d->g8)
        ghash8_blocks(x, c, n, d->gt);
    else
        for (i = 0; i < n; i += 16) {
            for (k = 0; k < 16; k++)
                x[k] = x[k] ^ c[i + k];
            gmul(d, x);
        }
    x[7] = x[7] ^ 32;                   // the lengths in bits: 32 of additional data, n * 8
    x[13] = x[13] ^ (unsigned char)(bits >> 16);
    x[14] = x[14] ^ (unsigned char)(bits >> 8);
    x[15] = x[15] ^ (unsigned char)bits;
    gmul(d, x);
    memcpy(cb, d->iv, 12);
    put32(cb + 12, 1);
    aes128_ctr(d->rk, cb, x, 16);       // x ^= E(K, IV || 1)
}

void iv_next(struct Dir *d)
{
    int i;
    for (i = 11; i >= 4; i--)
        if (++d->iv[i])
            break;
}

int pkt_fill()
{
    int n;
    long t = pf_ticks();
    consume();
    n = pf_recv(g_sock, g_rx + g_rxn, RXMAX + 36 - g_rxn);
    g_tfill += pf_ticks() - t;
    if (n > 0)
        g_rxn += n;
    return n < 0 ? -1 : n > 0;
}

int pkt_get()
{
    long len;
    int need, pad;
    unsigned char x[16];
    consume();
    if (g_rxn < 4)
        return 0;
    len = get32(g_rx);
    if (g_rxd.on) {
        if (len < 16 || len > RXMAX || (len & 15))
            return -1;
        need = (int)len + 20;
    } else {
        if (len < 12 || len > RXMAX || ((len + 4) & 7))
            return -1;
        need = (int)len + 4;
    }
    if (g_rxn < need)
        return 0;
    if (g_rxd.on) {
        gcm_tag(&g_rxd, g_rx, g_rx + 4, (int)len, x);
        if (memcmp(x, g_rx + 4 + (int)len, 16)) {
            say("a packet whose tag is wrong");
            return -1;
        }
        gcm_ctr(&g_rxd, g_rx + 4, (int)len);
        iv_next(&g_rxd);
    }
    pad = g_rx[4];
    if (pad < 4 || pad > len - 1)
        return -1;
    g_inn = (int)len - 1 - pad;
    g_in = g_rx + 5;
    g_at = 0;
    g_bad = 0;
    g_rxd.seq++;
    g_pend = need;
    return 1;
}

int pkt_wait()
{
    int r, m;
    for (;;) {
        r = pkt_get();
        if (r < 0)
            return -1;
        if (r > 0) {
            m = g_in[0];
            if (g_inn > 0 && m != M_IGNORE && m != M_DEBUG && m != M_UNIMPLEMENTED)
                return 1;
            continue;
        }
        r = pkt_fill();
        if (r < 0)
            return -1;
        if (r == 0)
            pf_nap();
    }
}

extern int g_end;                       // (chan.cpp) the connection is over

int pkt_send()
{
    int n = g_on, pad, len;
    long t = pf_ticks();
    if (g_txd.on)
        pad = 16 - (1 + n) % 16;
    else
        pad = 8 - (5 + n) % 8;
    if (pad < 4)
        pad += g_txd.on ? 16 : 8;
    len = 1 + n + pad;
    put32(g_tx, len);
    g_tx[4] = pad;
    memset(g_tx + 5 + n, 0, pad);       // (the padding is encrypted: it need not be random)
    if (g_txd.on) {
        gcm_ctr(&g_txd, g_tx + 4, len);
        gcm_tag(&g_txd, g_tx, g_tx + 4, len, g_tx + 4 + len);
        iv_next(&g_txd);
        len += 16;
    }
    g_txd.seq++;
    g_nout++;
    g_tcry += pf_ticks() - t;
    t = pf_ticks();
    n = pf_send(g_sock, g_tx, 4 + len);
    g_tsend += pf_ticks() - t;
    if (n < 0) {
        // the packet is not all out, and its sequence number and nonce are spent: what came
        // after it would reach the client with a wrong tag; the connection ends here
        if (!g_end)
            say("the client cannot be written to: the connection ends");
        g_end = 1;
        return -1;
    }
    return 0;
}

void disconnect(int reason, const char *why)
{
    out_begin(M_DISCONNECT);
    out_u32(reason);
    out_cstr(why);
    out_cstr("");
    pkt_send();
    say2("disconnect: ", why);
}
