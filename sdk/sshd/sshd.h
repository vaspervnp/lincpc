// sshd.h - an SSH server for LinCPC (plan item 23, ssh.md): what all the parts share.
//
// The same source builds for LinCPC (tools/lcc.py, a program in several parts) and for Linux
// (g++ -m32 -funsigned-char, so that a long has 32 bits as on the CPC), where it is tested
// against OpenSSH in seconds instead of minutes: it keeps to the C++ both know, an int may have
// 16 bits, and what touches the system is behind the pf_ functions (pf_lincpc.cpp, pf_linux.cpp).
//
// What it speaks (RFC 4253, 4252, 4254), the least that OpenSSH and Bitvise take:
//      key exchange    curve25519-sha256 (RFC 8731), with strict key exchange (Terrapin)
//      host key        ssh-ed25519 (RFC 8032)
//      cipher          aes128-gcm@openssh.com (RFC 5647 as OpenSSH has it): no MAC of its own
//      login           password, against /etc/shadow (the $S$ hash of login)
//      channel         one session with a terminal: the shell of a login, as telnetd gives it
#ifndef SSHD_H
#define SSHD_H
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef __LINCPC__
#define FE_MUL_ASM                      // the field, the hashes and AES in the C library's assembly
#define SHA_ASM
#define AES_ASM
#endif
#include "x25519.h"
#include "sha256.h"
#include "sha512.h"
#include "aes.h"
#include "ed25519.h"

#define SSHD_VERSION "SSH-2.0-LinCPC_sshd_0.1"

enum {
    RXMAX = 4096,                       // the longest packet taken from a client (its KEXINIT is ~1.6K)
    TXMAX = 1100,                       // the longest sent: channel data comes in pieces of OUTMAX
    OUTMAX = 512,                       // terminal output in one packet
    WINDOW = 4096,                      // what the client may send us before we say more
    MAXPKT = 1024                       // the channel's largest packet, as we announce it
};

// message numbers
enum {
    M_DISCONNECT = 1, M_IGNORE = 2, M_UNIMPLEMENTED = 3, M_DEBUG = 4, M_SERVICE_REQUEST = 5,
    M_SERVICE_ACCEPT = 6, M_KEXINIT = 20, M_NEWKEYS = 21, M_KEX_ECDH_INIT = 30, M_KEX_ECDH_REPLY = 31,
    M_USERAUTH_REQUEST = 50, M_USERAUTH_FAILURE = 51, M_USERAUTH_SUCCESS = 52, M_USERAUTH_BANNER = 53,
    M_GLOBAL_REQUEST = 80, M_REQUEST_FAILURE = 82, M_CHANNEL_OPEN = 90, M_CHANNEL_OPEN_CONFIRMATION = 91,
    M_CHANNEL_OPEN_FAILURE = 92, M_CHANNEL_WINDOW_ADJUST = 93, M_CHANNEL_DATA = 94, M_CHANNEL_EOF = 96,
    M_CHANNEL_CLOSE = 97, M_CHANNEL_REQUEST = 98, M_CHANNEL_SUCCESS = 99, M_CHANNEL_FAILURE = 100
};

// one direction of the transport: AES-128-GCM once NEWKEYS has passed
struct Dir {
    int on;                             // encrypted
    long seq;                           // packets since NEWKEYS (strict key exchange starts at 0)
    unsigned char rk[176];              // AES round keys
    unsigned char iv[12];               // 4 fixed bytes, then the 64-bit count of packets
    int g8;                             // gt is GHASH's table of 8 bits, else of 4 (ghash_table)
    unsigned char *gt;                  // the table of H: 4640 bytes at the start of a page, or 304
};

// ---- the platform (pf_lincpc.cpp, pf_linux.cpp) ----
int pf_option(char **argv, int *i, int argc);   // an option of the platform's: 0 taken, -1 not known
void pf_flush();                        // what was printed, out now
int pf_install();                       // sshd in /etc/svctab (the package's install): 0, or -1
int pf_listen(int port);                // a socket that waits for a client, or -1
int pf_accept(int l);                   // the client's connection (waits), or -1
int pf_recv(int c, unsigned char *buf, int n);  // what has come, at once: bytes, 0 none, -1 gone
int pf_send(int c, unsigned char *buf, int n);  // all of it: 0, or -1
void pf_hangup(int c);
void pf_nap();                          // a moment (20 ms), when nothing is to be done
void pf_yield();                        // the other programs' turn, and back at once
long pf_ticks();                        // fiftieths of a second, for the log
void pf_stir(unsigned char *pool);      // what is unpredictable here, into the 32-byte pool
int pf_shell(int uid);                  // a terminal session of that user: 0, or -1
int pf_shell_out(unsigned char *buf, int n);    // its output, at once: bytes, 0 none, -1 ended
void pf_shell_in(int c);                // a key typed into it
void pf_shell_end();                    // hang it up
int pf_load(const char *path, unsigned char *buf, int n);       // a whole file: bytes read, or -1
int pf_save(const char *path, unsigned char *buf, int n);       // root's alone (0600): 0, or -1

// ---- the parts ----
extern int g_debug;
void say(const char *what);             // the log: a line
void say2(const char *what, const char *more);

// wire.cpp: the encodings of RFC 4251
void put32(unsigned char *p, long v);
long get32(unsigned char *p);
extern unsigned char *g_out;            // the payload being built (in g_tx, after the header)
extern int g_on;                        // its length so far
void out_begin(int msg);
void out_byte(int b);
void out_u32(long v);
void out_bytes(const unsigned char *p, int n);
void out_str(const unsigned char *p, int n);
void out_cstr(const char *s);
extern unsigned char *g_in;             // the payload of the packet that came (in g_rx, until the next)
extern int g_inn, g_at, g_bad;          // its length, where reading is, past its end
int in_byte();
long in_u32();
unsigned char *in_str(int *n);          // a string: where it is, its length; 0 past the end
int in_is(const char *s);               // the next string is s (and is taken)
int list_has(unsigned char *list, int n, const char *name);     // a name in a name-list
void b64(char *to, unsigned char *p, int n);

// pkt.cpp: the binary packet protocol, plain and in AES-GCM
extern int g_sock;
extern struct Dir g_rxd, g_txd;
extern unsigned char *g_rx, *g_tx;
extern int g_rxn;
int pkt_init();                         // the buffers: 0, or -1
int pkt_fill();                         // more of what came: 1 some, 0 none, -1 the client is gone
int pkt_get();                          // a whole packet into g_in: 1, 0 not yet, -1 bad (or gone)
int pkt_wait();                         // the same, waiting for it: 1, or -1
int pkt_send();                         // g_out as a packet: 0, or -1
void dir_keys(struct Dir *d, unsigned char *key, unsigned char *iv);
void disconnect(int reason, const char *why);

// kex.cpp: versions, the key exchange, the host key
extern unsigned char g_sid[32];         // the session identifier: the first exchange hash
extern unsigned char g_pool[32];        // randomness
void rnd_bytes(unsigned char *p, int n);
int host_key(const char *path);         // load it, or make it (minutes on a CPC): 0, or -1
void prepare();                         // the ephemeral key and the signature's nonce, ahead
int version();                          // both versions: 0, or -1
int kex();                              // the whole key exchange: 0, or -1

// auth.cpp, chan.cpp
int pf_user(const char *user, const char *pass);        // the uid of a right password, or -1
int auth();                             // the user logged in: their uid, or -1
void session(int uid);                  // the connection protocol, until the client goes
#endif
