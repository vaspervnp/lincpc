// sshd.cpp - an SSH server for LinCPC (plan item 23, ssh.md)
//
//      sshd [-p port] [-1] [-d]        (root) wait for SSH clients on the port (22); one at a time
//              -1      serve one client, then end (the tests)
//              -d      say more: how long the cryptography took
//      sshd --install                  a line for it in /etc/svctab (cpk runs this): then
//                                      service sshd start, and in /etc/rc for every boot
//
// The host key is /etc/ssh/hostkey, made at the first start (about 2 minutes
// on a CPC), with its fingerprint in the log, as `ssh` shows it the first time. Before each
// client sshd prepares what the key exchange can have ready (about 3.5 minutes on a CPC); a
// login then takes about 1.5 minutes, nearly all of it one X25519 that cannot be prepared.
// Randomness: /etc/ssh/random_seed, carried over resets, stirred with the timing of the
// machine (pf_stir).
//
//      on the PC:   tools/lcc.py sdk/sshd/sshd.cpp -o SSHD -I sdk/crypto --pages 48
//      for Linux:   make sshd-pc (g++ -m32: the tests against OpenSSH, in seconds)
#include "sshd.h"
#ifdef __LINCPC__
#include "pf_lincpc.cpp"
#else
#include "pf_linux.cpp"
#endif
#include "wire.cpp"
#include "pkt.cpp"
#include "kex.cpp"
#include "auth.cpp"
#include "chan.cpp"

int g_debug;
const char *g_key = "/etc/ssh/hostkey";
const char *g_seed = "/etc/ssh/random_seed";

void say(const char *what)
{
    printf("sshd: %s\n", what);
    pf_flush();
}

void say2(const char *what, const char *more)
{
    printf("sshd: %s%s\n", what, more);
    pf_flush();
}

void seed_load()                        // last time's randomness into the pool
{
    unsigned char b[32];
    int i;
    if (pf_load(g_seed, b, 32) == 32)
        for (i = 0; i < 32; i++)
            g_pool[i] = g_pool[i] ^ b[i];
    pf_stir(g_pool);
}

void seed_save()                        // and the next time's, never the pool itself
{
    unsigned char b[32];
    rnd_bytes(b, 32);
    pf_save(g_seed, b, 32);
}

int main(int argc, char **argv)
{
    int port = 22, once = 0, i, l, uid;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-p") && i + 1 < argc)
            port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-1"))
            once = 1;
        else if (!strcmp(argv[i], "-d"))
            g_debug = 1;
        else if (!strcmp(argv[i], "--install"))
            return pf_install() < 0 ? 1 : 0;
        else if (pf_option(argv, &i, argc) < 0) {
            printf("usage: sshd [-p port] [-1] [-d]\n");
            return 1;
        }
    }
    if (pkt_init() < 0) {
        say("not enough memory");
        return 1;
    }
    seed_load();
    if (host_key(g_key) < 0)
        return 1;
    for (;;) {
        prepare();
        seed_save();
        l = pf_listen(port);
        if (l < 0) {
            say("cannot listen on that port (is the network up?)");
            return 1;
        }
        say("waiting for a client");
        g_sock = pf_accept(l);
        if (g_sock >= 0) {
            g_rxn = 0;
            g_rxd.on = g_txd.on = 0;
            g_rxd.seq = g_txd.seq = 0;
            g_kexes = 0;
            if (version() == 0 && kex() == 0) {
                uid = auth();
                if (uid >= 0)
                    session(uid);
            }
            pf_hangup(g_sock);
            g_sock = -1;
            say("the client has gone");
        }
        if (once)
            return 0;
    }
}
