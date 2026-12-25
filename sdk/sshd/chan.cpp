// chan.cpp - the connection protocol (RFC 4254): one channel "session", its terminal and its
// shell. The shell is a login of the user's on a remote terminal of LinCPC's, as telnetd gives
// one: getty on the terminal, which runs login -f with the uid (pf_shell). What the client types
// is typed into the terminal; what programs write there comes back, with CR LF for LF. The
// terminal speaks the ANSI sequences of the consoles and counts as 80x24.
#include "sshd.h"

long g_peer;                            // the client's number for the channel
int g_chan;                             // 1 open, 2 we closed it too
long g_swin;                            // what we may still send on it
long g_spkt;                            // its largest packet, as the client said
extern long g_tcry, g_tsend, g_tfill, g_nout;
long g_tterm, g_tnap, g_bout;           // (sshd -d: the terminal's reads, the naps; bytes of output)
long g_rwin;                            // what the client may still send
int g_shell;                            // 1 while the shell runs
int g_esc;                              // where a key is in ESC [ 3 ~ (Delete)
int g_end;                              // the connection is over

void ch_reply(int ok)
{
    out_begin(ok ? M_CHANNEL_SUCCESS : M_CHANNEL_FAILURE);
    out_u32(g_peer);
    pkt_send();
}

void ch_close()
{
    if (g_shell) {
        pf_shell_end();
        g_shell = 0;
    }
    if (g_chan == 1) {
        out_begin(M_CHANNEL_CLOSE);
        out_u32(g_peer);
        pkt_send();
        g_chan = 2;
    }
}

void ch_type(unsigned char *p, int n)   // keys from the client into the terminal
{
    int i, c;
    for (i = 0; i < n; i++) {
        c = p[i];
        if (c == 27)
            g_esc = 1;
        else if (g_esc == 1 && c == '[')
            g_esc = 2;
        else if (g_esc == 2 && c == '3')
            g_esc = 3;
        else if (g_esc == 3 && c == '~') {
            g_esc = 0;                  // (the consoles' Delete is ESC [ 3, without the ~)
            continue;
        } else
            g_esc = 0;
        pf_shell_in(c);
    }
    g_rwin -= n;
    if (g_rwin < WINDOW / 2) {
        out_begin(M_CHANNEL_WINDOW_ADJUST);
        out_u32(g_peer);
        out_u32(WINDOW - g_rwin);
        pkt_send();
        g_rwin = WINDOW;
    }
}

void ch_request(int uid)
{
    unsigned char *t;
    int n, want, ok = 0;
    in_u32();
    t = in_str(&n);
    want = in_byte();
    if (!t)
        return;
    if (n == 7 && memcmp(t, "pty-req", 7) == 0)
        ok = 1;
    else if (n == 5 && memcmp(t, "shell", 5) == 0 && g_chan == 1 && !g_shell) {
        if (pf_shell(uid) == 0) {
            g_shell = 1;
            ok = 1;
        } else
            say("no terminal for the shell");
    }
    if (want)
        ch_reply(ok);                   // (window-change, env, exec, ...: no)
}

void ch_open()
{
    unsigned char *t;
    int n;
    long peer, win, pkt;
    t = in_str(&n);
    peer = in_u32();
    win = in_u32();
    pkt = in_u32();
    if (!t || n != 7 || memcmp(t, "session", 7) || g_chan) {
        out_begin(M_CHANNEL_OPEN_FAILURE);
        out_u32(peer);
        out_u32(g_chan ? 1 : 3);        // ADMINISTRATIVELY_PROHIBITED, UNKNOWN_CHANNEL_TYPE
        out_cstr(g_chan ? "one session at a time" : "only sessions");
        out_cstr("");
        pkt_send();
        return;
    }
    g_peer = peer;
    g_swin = win;
    g_spkt = pkt;
    g_rwin = WINDOW;
    g_chan = 1;
    out_begin(M_CHANNEL_OPEN_CONFIRMATION);
    out_u32(peer);
    out_u32(0);
    out_u32(WINDOW);
    out_u32(MAXPKT);
    pkt_send();
}

void handle(int uid)
{
    unsigned char *p;
    int n, m = g_in[0];
    g_at = 1;
    if (m == M_CHANNEL_DATA) {
        in_u32();
        p = in_str(&n);
        if (p && g_shell)
            ch_type(p, n);
    } else if (m == M_CHANNEL_WINDOW_ADJUST) {
        in_u32();
        g_swin += in_u32();
    } else if (m == M_CHANNEL_REQUEST)
        ch_request(uid);
    else if (m == M_CHANNEL_OPEN)
        ch_open();
    else if (m == M_CHANNEL_CLOSE) {
        if (g_debug)
            say("the client has closed the channel");
        ch_close();
        g_end = 1;
    } else if (m == M_CHANNEL_EOF)
        ;
    else if (m == M_GLOBAL_REQUEST) {
        in_str(&n);
        if (in_byte()) {
            out_begin(M_REQUEST_FAILURE);
            pkt_send();
        }
    } else if (m == M_DISCONNECT)
        g_end = 1;
    else if (m == M_KEXINIT) {
        disconnect(3, "no second key exchange");
        g_end = 1;
    } else {
        out_begin(M_UNIMPLEMENTED);
        out_u32(g_rxd.seq - 1);
        pkt_send();
    }
}

// The terminal's output to the client: 1 some, 0 none. A packet takes up to OUTMAX bytes of it
// (plan item 211): a terminal holds 128, so after each 128 the writer has its turn (pf_yield)
// and may write more; LF goes out as CR LF, straight into the packet.
int ch_output()
{
    unsigned char b[128];
    int n = 0, i, got = 0, at, max = OUTMAX;
    long t;
    if (g_swin < 2 * max)
        max = (int)(g_swin / 2);
    if (g_spkt < 2 * max)
        max = (int)(g_spkt / 2);
    if (max <= 0)
        return 0;
    out_begin(M_CHANNEL_DATA);
    out_u32(g_peer);
    at = g_on;
    out_u32(0);                         // (the length, once it is known)
    while (got < max) {
        t = pf_ticks();
        n = pf_shell_out(b, max - got < 128 ? max - got : 128);
        g_tterm += pf_ticks() - t;
        if (n <= 0)
            break;
        for (i = 0; i < n; i++) {
            if (b[i] == '\n')
                g_out[g_on++] = '\r';
            g_out[g_on++] = b[i];
        }
        got += n;
        if (n < 128)
            break;
        t = pf_ticks();
        pf_yield();
        g_tterm += pf_ticks() - t;
    }
    g_bout += got;
    if (got) {
        put32(g_out + at, g_on - at - 4);
        g_swin -= g_on - at - 4;
        if (pkt_send() < 0)
            return -1;
    }
    if (n < 0) {                        // the shell has ended: its status, end of file, close
        if (g_debug)
            say("the shell has ended");
        g_shell = 0;
        pf_shell_end();
        out_begin(M_CHANNEL_REQUEST);
        out_u32(g_peer);
        out_cstr("exit-status");
        out_byte(0);
        out_u32(0);
        pkt_send();
        out_begin(M_CHANNEL_EOF);
        out_u32(g_peer);
        pkt_send();
        ch_close();
        return 1;
    }
    return got > 0;
}


void say_t(const char *what, long t)    // "what 1.24 s"
{
    printf(" %s %ld.%ld%ld s", what, t / 50, t % 50 / 5, t % 50 % 5 * 2);
}

void session(int uid)
{
    int r, busy, out = 0, skip = 0;
    long t0 = pf_ticks(), t, closed = 0;
    g_chan = 0;
    g_shell = 0;
    g_esc = 0;
    g_end = 0;
    while (!g_end) {
        busy = 0;
        r = pkt_get();
        if (r < 0) {
            if (g_debug)
                say("session: a packet that is not right");
            break;
        }
        if (r > 0) {
            busy = 1;
            if (g_inn > 0)
                handle(uid);
        } else if (!out || ++skip >= 4) {
            skip = 0;                   // (while output goes out, the socket every 4th packet)
            r = pkt_fill();
            if (r < 0) {
                if (g_debug)
                    say("session: the socket is closed");
                break;
            }
            busy = r;
        }
        out = 0;
        if (g_shell) {
            r = ch_output();
            if (r < 0)
                break;
            out = r;
            busy = busy | r;
        }
        if (!busy) {
            t = pf_ticks();
            pf_nap();
            g_tnap += pf_ticks() - t;
        }
        if (g_chan == 2) {              // we have closed the channel: its close from the client, or 5 s
            if (!closed)                // (a close that never came, nor the end of the connection, kept
                closed = pf_ticks();    // sshd -1 waiting for minutes in 1984: plan item 211)
            else if (pf_ticks() - closed > 250) {
                if (g_debug)
                    say("session: the client has not closed the channel; that is all");
                break;
            }
        }
    }
    if (g_shell) {
        pf_shell_end();
        g_shell = 0;
    }
    if (g_debug) {                      // where the session's time went
        printf("sshd: session: %ld bytes out in %ld packets,", g_bout, g_nout);
        say_t("in all", pf_ticks() - t0);
        say_t("sealing", g_tcry);
        say_t("sending", g_tsend);
        say_t("reading the client", g_tfill);
        say_t("the terminal", g_tterm);
        say_t("naps", g_tnap);
        printf("\n");
        pf_flush();
    }
}
