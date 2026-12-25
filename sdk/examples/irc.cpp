// irc.cpp - an IRC client for LinCPC (plan item 181)
//
//      irc [-n nick] [-p port] [-v] [-w] [server [#channel]]
//
//      on the PC:   tools/lcc.py sdk/examples/irc.cpp -o IRC --pages 8
//
// Over the M4 Board's network, to a server's plain port (6667: no TLS here). Without a server it
// asks for one, for a nick and for a channel, so that it can be started with nothing (from the
// desktop's start menu, in a Terminal window: sdk/examples/irc.app, which says -w: at its end it
// waits for a key, since the window closes with it and what it said last would not be read).
//
// It is a line at a time, as the terminal is: what comes from the server is written where the
// cursor is and the screen scrolls, and the line being typed is under it, taken away and written
// again around each line that comes. So it works on a console, in a Terminal window of the
// desktop and over telnet or ssh alike. A line typed goes to the channel (or the person) named
// in the prompt; one that starts with / is a command:
//
//      /join #channel [key]    /part [text]        /msg nick text      /me text
//      /query nick             /nick name          /names              /topic [text]
//      /whois nick             /raw line           /quit [text]        /help
//
// What a server sends is not trusted: its control characters (colours, bold, ESC) are dropped
// before a line is shown. -v shows the server's numbered lines that are otherwise passed over
// (its welcome, its message of the day).
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>

enum { RAW = 0, NDELAY = 16, LINE = 512, INMAX = 400, NPAR = 16 };

int W = 80;                             // the terminal's columns
int g_fd = -1;                          // the socket
char g_nick[32], g_target[64], g_host[64];
int g_port = 6667, g_reg, g_verbose, g_wait;
char g_join[64];                        // the channel to join once the server has said welcome
char g_net[1024];                       // what came and is not a whole line yet
int g_nlen;
char g_in[INMAX + 1];                   // the line being typed
int g_ilen;
char g_out[256];                        // to the terminal, written in pieces
int g_olen;
char g_msg[LINE + 96];                  // a line to show, being made
char g_line[LINE + 4], g_ctcp[LINE];    // a line to the server, and a text between its \001 marks
char *g_prefix, *g_cmd, *g_par[NPAR];   // a line of the server's, in its parts
int g_np;

// ---- the terminal ----
void oflush()
{
    if (g_olen)
        write(1, g_out, g_olen);
    g_olen = 0;
}

void outc(int c)
{
    if (g_olen == 256)
        oflush();
    g_out[g_olen++] = c;
}

void outs(const char *s)
{
    while (*s)
        outc(*s++);
}

int cols(const char *s, int n)          // the columns of n bytes of text (UTF-8: a character's
{                                       // later bytes take none)
    int c = 0;
    for (int i = 0; i < n; i++)
        if ((s[i] & 0xC0) != 0x80)
            c++;
    return c;
}

void prompt()                           // the line being typed, under what was shown: its end, if
{                                       // it is longer than the terminal is wide
    int room = W - 4 - (int)strlen(g_target), from = 0;
    if (room < 10)
        room = 10;
    while (cols(g_in + from, g_ilen - from) > room)
        from++;
    while (from < g_ilen && (g_in[from] & 0xC0) == 0x80)
        from++;
    outs("\r\033[K[");
    outs(g_target);
    outs("] ");
    for (int i = from; i < g_ilen; i++)
        outc(g_in[i]);
    oflush();
}

void num2(int v)
{
    outc('0' + v / 10 % 10);
    outc('0' + v % 10);
}

// A line shown: the line being typed is taken away, the text written with the time in front,
// folded at the terminal's width by its words (what goes on is six columns in), and the line
// being typed put back.
void say(const char *t)
{
    struct lc_time now;
    int col = 6;
    outs("\r\033[K");
    if (gettime(&now) >= 0) {
        num2(now.hour);
        outc(':');
        num2(now.minute);
        outc(' ');
    } else
        outs("      ");
    while (*t) {
        int n = 0;                      // a word, and the spaces before it
        while (t[n] == ' ')
            n++;
        while (t[n] && t[n] != ' ')
            n++;
        int w = cols(t, n);
        if (col + w > W - 1 && col > 6 && w <= W - 7) { // (a word a row cannot hold goes on where it is)
            outs("\r\n      ");
            col = 6;
            while (*t == ' ') {         // (a line does not start with the space)
                t++;
                n--;
            }
            w = cols(t, n);
        }
        while (n > 0) {                 // (a word longer than a line: cut where the line ends)
            if (col >= W - 1 && (*t & 0xC0) != 0x80) {  // (never inside a character)
                outs("\r\n      ");
                col = 6;
            }
            if ((*t & 0xC0) != 0x80)
                col++;
            outc(*t++);
            n--;
        }
    }
    outs("\r\n");
    prompt();
}

void msg0() { g_msg[0] = 0; }

void msg(const char *s)                 // more of the line being made (what does not fit is left out)
{
    int n = strlen(g_msg), k = strlen(s);
    if (k > LINE + 95 - n)
        k = LINE + 95 - n;
    memcpy(g_msg + n, s, k);
    g_msg[n + k] = 0;
}

void note(const char *a, const char *b, const char *c)  // "-- a b c"
{
    msg0();
    msg("-- ");
    msg(a);
    msg(b);
    msg(c);
    say(g_msg);
}

// ---- the server ----
void sendl(const char *a, const char *b, const char *c, const char *d)  // a line to it: the parts, CR LF
{                                       // (510 bytes at most, as the protocol has it; no line end in them)
    char *l = g_line;
    const char *p[4];
    int n = 0;
    p[0] = a;
    p[1] = b;
    p[2] = c;
    p[3] = d;
    for (int i = 0; i < 4; i++)
        for (const char *s = p[i]; *s && n < LINE - 2; s++)
            if (*s != '\r' && *s != '\n')
                l[n++] = *s;
    l[n++] = '\r';
    l[n++] = '\n';
    if (g_fd >= 0)
        write(g_fd, l, n);
}

void ctcp(const char *how, const char *to, const char *text)    // "\001text\001", as a message or a notice
{
    char *t = g_ctcp;
    int n = strlen(text);
    if (n > LINE - 100)
        n = LINE - 100;
    t[0] = 1;
    memcpy(t + 1, text, n);
    t[n + 1] = 1;
    t[n + 2] = 0;
    sendl(how, to, " :", t);
}

int dotted(const char *h, char *a)      // "a.b.c.d": its four bytes
{
    for (int i = 0; i < 4; i++) {
        if (*h < '0' || *h > '9')
            return 0;
        a[i] = atoi(h);
        while (*h >= '0' && *h <= '9')
            h++;
        if (i < 3 && *h++ != '.')
            return 0;
    }
    return !*h;
}

int dial()                              // the connection, and who we are: 0, or -1 (it said why)
{
    char a[4];
    outs("Connecting to ");
    outs(g_host);
    outs(" ...\r\n");
    oflush();
    if (!dotted(g_host, a) && resolve(g_host, a) < 0) {
        outs("irc: no such host (or no network: ifconfig)\r\n");
        return -1;
    }
    g_fd = socket(SOCK_STREAM);
    if (g_fd < 0) {
        outs("irc: no network (an M4 Board, and ifconfig says it is up?)\r\n");
        return -1;
    }
    socktimeout(g_fd, 1500);
    if (connect(g_fd, a, g_port) < 0) {
        outs("irc: the server does not answer on that port\r\n");
        close(g_fd);
        g_fd = -1;
        return -1;
    }
    sendl("NICK ", g_nick, "", "");
    sendl("USER ", g_nick, " 0 * :LinCPC on an Amstrad CPC", "");
    return 0;
}

void clean(char *t)                     // a text of the server's: without its colours, its bold and
{                                       // any other control character (ESC among them)
    char *o = t;
    while (*t) {
        int c = *t++ & 255;
        if (c == 3) {                   // a colour: up to two digits, a comma and two more
            for (int k = 0; k < 2 && *t >= '0' && *t <= '9'; k++)
                t++;
            if (*t == ',' && t[1] >= '0' && t[1] <= '9') {
                t++;
                for (int k = 0; k < 2 && *t >= '0' && *t <= '9'; k++)
                    t++;
            }
        } else if (c >= 32 && c != 127)
            *o++ = c;
    }
    *o = 0;
}

void parse(char *l)                     // ":prefix COMMAND parameter ... :the last one"
{
    g_np = 0;
    g_prefix = (char *)"";
    if (*l == ':') {
        g_prefix = l + 1;
        l = strchr(l, ' ');
        if (!l) {
            g_cmd = (char *)"";
            return;
        }
        *l++ = 0;
    }
    while (*l == ' ')
        l++;
    g_cmd = l;
    l = strchr(l, ' ');
    while (l && g_np < NPAR) {
        *l++ = 0;
        while (*l == ' ')
            l++;
        if (!*l)
            break;
        if (*l == ':') {
            g_par[g_np++] = l + 1;
            break;
        }
        g_par[g_np++] = l;
        l = strchr(l, ' ');
    }
    char *e = strchr(g_prefix, '!');    // (who: the nick alone)
    if (e)
        *e = 0;
}

const char *par(int k) { return k < g_np ? g_par[k] : ""; }
const char *last() { return g_np ? g_par[g_np - 1] : ""; }

int same(const char *a, const char *b)  // two names, whatever their letters' case
{
    for (;; a++, b++) {
        int x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y)
            return 0;
        if (!x)
            return 1;
    }
}

int chan(const char *t) { return *t == '#' || *t == '&' || *t == '+' || *t == '!'; }

void server_line(char *l)
{
    parse(l);
    const char *who = g_prefix, *c = g_cmd;
    int ctcp_in = g_np && g_par[g_np - 1][0] == 1;      // "\001ACTION ...\001": /me, a question
    for (int i = 0; i < g_np; i++)
        clean(g_par[i]);
    if (*g_prefix)                      // (none: a text of the program's own, not to be written to)
        clean(g_prefix);
    if (!strcmp(c, "PING")) {
        sendl("PONG :", last(), "", "");
        return;
    }
    if (!strcmp(c, "PRIVMSG") || !strcmp(c, "NOTICE")) {
        const char *to = par(0);
        char *t = (char *)last();
        int notice = c[0] == 'N';
        msg0();
        if (ctcp_in && !memcmp(t, "ACTION ", 7)) {      // /me
            msg("* ");
            msg(who);
            msg(" ");
            msg(t + 7);
        } else if (ctcp_in) {                           // a question to the program: who we are; no
            if (!strcmp(t, "VERSION") && !notice)       // other is answered, or shown
                ctcp("NOTICE ", who, "VERSION LinCPC irc 1.1, on an Amstrad CPC");
            return;
        } else {
            msg(notice ? "-" : chan(to) ? "<" : "*");
            msg(who);
            if (chan(to) && !same(to, g_target)) {      // (a channel that is not the one in the prompt)
                msg(":");
                msg(to);
            }
            msg(notice ? "- " : chan(to) ? "> " : "* ");
            msg(t);
        }
        say(g_msg);
        return;
    }
    if (!strcmp(c, "JOIN")) {
        if (same(who, g_nick)) {
            strcpy(g_target, par(0));
            note("You are in ", par(0), "");
        } else
            note(who, " is in ", par(0));
        return;
    }
    if (!strcmp(c, "PART")) {
        if (same(who, g_nick) && same(par(0), g_target))
            g_target[0] = 0;            // (before the line is shown: the prompt under it says where to)
        note(who, " left ", par(0));
        return;
    }
    if (!strcmp(c, "QUIT")) {
        note(who, " has gone: ", last());
        return;
    }
    if (!strcmp(c, "KICK")) {
        msg0();
        msg("-- ");
        msg(who);
        msg(" put ");
        msg(par(1));
        msg(" out of ");
        msg(par(0));
        msg(": ");
        msg(last());
        if (same(par(1), g_nick) && same(par(0), g_target))
            g_target[0] = 0;
        say(g_msg);
        return;
    }
    if (!strcmp(c, "NICK")) {
        if (same(who, g_nick)) {
            strcpy(g_nick, last());
            note("You are ", g_nick, " now");
        } else
            note(who, " is ", last());
        return;
    }
    if (!strcmp(c, "TOPIC")) {
        msg0();
        msg("-- ");
        msg(who);
        msg(" set the topic of ");
        msg(par(0));
        msg(": ");
        msg(last());
        say(g_msg);
        return;
    }
    if (!strcmp(c, "MODE")) {
        if (chan(par(0))) {
            msg0();
            msg("-- ");
            msg(who);
            msg(" set");
            for (int i = 1; i < g_np; i++) {
                msg(" ");
                msg(par(i));
            }
            msg(" in ");
            msg(par(0));
            say(g_msg);
        }
        return;
    }
    if (!strcmp(c, "ERROR")) {
        note("The server: ", last(), "");
        return;
    }
    int n = atoi(c);
    if (n == 1) {                       // welcome: we are who it says we are
        g_reg = 1;
        if (par(0)[0])
            strcpy(g_nick, par(0));
        note("Connected to ", g_host, "");
        if (g_join[0])
            sendl("JOIN ", g_join, "", "");
        else
            say("-- /join #channel takes you to one; /help for the rest");
    } else if (n == 433 && !g_reg) {    // the nick is taken: the same with a _ more
        if (strlen(g_nick) < 30)
            strcat(g_nick, "_");
        sendl("NICK ", g_nick, "", "");
    } else if (n == 332) {
        msg0();
        msg("-- Topic of ");
        msg(par(1));
        msg(": ");
        msg(last());
        say(g_msg);
    } else if (n == 353) {
        msg0();
        msg("-- In ");
        msg(par(2));
        msg(": ");
        msg(last());
        say(g_msg);
    } else if (n >= 400 || g_verbose || n == 301 || (n >= 311 && n <= 319)) {
        msg0();                         // a refusal, an answer to /whois, or all of it with -v: as it is
        msg("-- ");
        for (int i = 1; i < g_np; i++) {
            msg(par(i));
            msg(" ");
        }
        say(g_msg);
    }
}

void pump()                             // what has come: its whole lines
{
    int n = read(g_fd, g_net + g_nlen, 1023 - g_nlen);
    if (n <= 0)
        return;
    g_nlen += n;
    g_net[g_nlen] = 0;
    char *l = g_net, *e;
    while ((e = strchr(l, '\n')) != 0) {
        *e = 0;
        if (e > l && e[-1] == '\r')
            e[-1] = 0;
        server_line(l);
        l = e + 1;
    }
    g_nlen = g_net + g_nlen - l;
    memmove(g_net, l, g_nlen);
    if (g_nlen >= 1000)                 // (a line longer than any the protocol has: dropped)
        g_nlen = 0;
}

// ---- what is typed ----
char *word(char *s)                     // s ends at its first space; what is after it comes back
{
    char *e = strchr(s, ' ');
    if (!e)
        return s + strlen(s);
    *e++ = 0;
    while (*e == ' ')
        e++;
    return e;
}

int typed_line()                        // the line typed: 1 when it was /quit
{
    char *l = g_in;
    g_in[g_ilen] = 0;
    g_ilen = 0;
    if (!*l)
        return 0;
    if (l[0] != '/' || l[1] == '/') {   // a text, to where the prompt says (//: one that starts with /)
        if (l[0] == '/')
            l++;
        if (!g_target[0]) {
            say("-- Nowhere to say it: /join #channel, or /msg nick text");
            return 0;
        }
        sendl("PRIVMSG ", g_target, " :", l);
        msg0();
        msg("<");
        msg(g_nick);
        msg("> ");
        msg(l);
        say(g_msg);
        return 0;
    }
    char *a = word(l + 1), *c = l + 1;
    if (same(c, "join") || same(c, "j")) {
        if (*a)
            sendl("JOIN ", a, "", "");
        else
            say("-- /join #channel");
    } else if (same(c, "part") || same(c, "leave")) {
        if (g_target[0] && chan(g_target))
            sendl("PART ", g_target, *a ? " :" : "", a);
        else
            say("-- You are in no channel");
    } else if (same(c, "msg") || same(c, "m")) {
        char *t = word(a);
        if (*a && *t) {
            sendl("PRIVMSG ", a, " :", t);
            msg0();
            msg("*to ");
            msg(a);
            msg("* ");
            msg(t);
            say(g_msg);
        } else
            say("-- /msg nick text");
    } else if (same(c, "query") || same(c, "q")) {
        word(a);
        if (*a) {
            strcpy(g_target, a);
            note("What you type goes to ", a, " now");
        } else
            say("-- /query nick");
    } else if (same(c, "me")) {
        if (!g_target[0])
            say("-- Nowhere to say it: /join #channel, or /query nick");
        else if (*a) {
            char act[INMAX + 8];
            strcpy(act, "ACTION ");
            strcat(act, a);
            ctcp("PRIVMSG ", g_target, act);
            msg0();
            msg("* ");
            msg(g_nick);
            msg(" ");
            msg(a);
            say(g_msg);
        }
    } else if (same(c, "nick")) {
        word(a);
        if (*a)
            sendl("NICK ", a, "", "");
    } else if (same(c, "names")) {
        sendl("NAMES ", *a ? a : g_target, "", "");
    } else if (same(c, "topic")) {
        if (*a)
            sendl("TOPIC ", g_target, " :", a);
        else
            sendl("TOPIC ", g_target, "", "");
    } else if (same(c, "whois")) {
        sendl("WHOIS ", a, "", "");
    } else if (same(c, "raw") || same(c, "quote")) {
        sendl(a, "", "", "");
    } else if (same(c, "quit") || same(c, "bye") || same(c, "exit")) {
        sendl("QUIT :", *a ? a : "LinCPC irc", "", "");
        return 1;
    } else if (same(c, "help") || same(c, "?")) {
        say("-- /join #channel   /part   /msg nick text   /query nick   /me text");
        say("-- /nick name   /names   /topic [text]   /whois nick   /raw line   /quit");
        say("-- A line without / goes to the channel or the person in the prompt");
    } else
        note("No such command: /", c, " (/help)");
    return 0;
}

int g_esc;                              // in a key's ESC sequence (the cursor keys: passed over)

int key(int c)                          // a key: 1 when the line it ended was /quit
{
    if (g_esc) {                        // ESC [ ... a letter, ESC O and one more
        if (g_esc == 1)
            g_esc = c == '[' || c == 'O' ? 2 : 0;
        else if (c >= 0x40 && c <= 0x7E)
            g_esc = 0;
        return 0;
    }
    if (c == 27) {
        g_esc = 1;
        return 0;
    }
    if (c == 13 || c == 10) {
        int q = typed_line();
        if (!q)
            prompt();
        return q;
    }
    if (c == 127 || c == 8) {           // DEL: the last character (all its bytes)
        while (g_ilen && (g_in[g_ilen - 1] & 0xC0) == 0x80)
            g_ilen--;
        if (g_ilen)
            g_ilen--;
        prompt();
    } else if (c == 21) {               // CTRL+U: the whole line
        g_ilen = 0;
        prompt();
    } else if (c >= 32 && g_ilen < INMAX) {
        g_in[g_ilen++] = c;
        if (cols(g_in, g_ilen) < W - 5 - (int)strlen(g_target)) {
            outc(c);
            oflush();
        } else
            prompt();
    }
    return 0;
}

void ask(const char *what, char *to, int max)   // a line asked for, before there is a server: what
{                                               // is there stays when nothing is typed
    char l[80];
    outs(what);
    if (to[0]) {
        outs(" (");
        outs(to);
        outc(')');
    }
    outs(": ");
    oflush();
    int n = read(0, l, 79);
    if (n <= 0)
        return;
    l[n] = 0;
    char *e = strchr(l, '\n');
    if (e)
        *e = 0;
    e = strchr(l, '\r');
    if (e)
        *e = 0;
    if (l[0] && (int)strlen(l) < max)
        strcpy(to, l);
}

int bye(int st)                         // the end: with -w, after a key
{
    char c;
    if (g_wait) {
        outs("-- Press a key");
        oflush();
        ttymode(0, RAW);
        read(0, &c, 1);
        outs("\r\n");
    }
    oflush();
    ttymode(0, COOKED);
    return st;
}

int main(int argc, char **argv)
{
    char b[64];
    int i = 1;
    strcpy(g_nick, "cpc");
    b[0] = '0' + getpid() / 10 % 10;
    b[1] = '0' + getpid() % 10;
    b[2] = 0;
    strcat(g_nick, b);
    for (; i < argc && argv[i][0] == '-'; i++) {
        if (!strcmp(argv[i], "-n") && i + 1 < argc && strlen(argv[i + 1]) < 31)
            strcpy(g_nick, argv[++i]);
        else if (!strcmp(argv[i], "-p") && i + 1 < argc)
            g_port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-v"))
            g_verbose = 1;
        else if (!strcmp(argv[i], "-w"))
            g_wait = 1;
        else {
            printf("usage: irc [-n nick] [-p port] [-v] [-w] [server [#channel]]\n"
                   "       an IRC client; /help in it lists its commands\n");
            return !strcmp(argv[i], "-h") || !strcmp(argv[i], "--help") ? 0 : 2;
        }
    }
    if (i < argc && strlen(argv[i]) < 63)
        strcpy(g_host, argv[i++]);
    if (i < argc && strlen(argv[i]) < 63)
        strcpy(g_join, argv[i]);
    if (!g_host[0]) {                   // nothing said: asked for, a line each
        strcpy(g_host, "irc.libera.chat");
        ask("Server", g_host, 63);
        ask("Nick", g_nick, 31);
        ask("Channel, with its # (none: just RETURN)", g_join, 63);
    }
    int tty = ioctl(1, TIOCGTTY, 0);
    if (tty >= 0 && sysinfo(SI_TERM, tty, b) >= 0 && (b[1] & 255) >= 20)
        W = b[1] & 255;                 // (40 on a console in Mode 0 or a narrow Terminal window)
    if (dial() < 0)
        return bye(1);
    ttymode(0, NDELAY);
    prompt();
    int quit = 0, idle = 0;
    while (!quit) {
        int did = 0;
        char c;
        if (sockavail(g_fd) > 0) {
            pump();
            did = 1;
        } else if (++idle >= 25) {      // (every half second: is the server still there?)
            idle = 0;
            if (ioctl(g_fd, 0, 0) == 3) {
                say("-- The server closed the connection");
                break;
            }
        }
        while (!quit && read(0, &c, 1) > 0) {
            quit = key(c & 255);
            did = 1;
        }
        if (!did)
            msleep(20);
    }
    oflush();
    msleep(200);                        // (the last line on its way)
    close(g_fd);
    outs("\r\n");
    return bye(0);
}
