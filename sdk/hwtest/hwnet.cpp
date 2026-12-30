// hwnet.cpp - the network through the M4 Board: a name, a connection out, and one in from a PC
#define HW_RATE
#define HW_ASK
#define HW_KEY
#include "hw.h"

const char *g_host = "lincpc.revive8bit.com";
char g_buf[256];

void addr(const char *a)                // (on the screen only: the report is for others too)
{
    char t[8];
    int i;
    for (i = 0; i < 4; i++) {
        scr(itoa(a[i] & 255, t));
        if (i < 3)
            scr(".");
    }
}

int main(int argc, char **argv)
{
    char ip[4], c[1];
    int fd, n, i, r;
    long t, got = 0;
    const char *p;
    begin(argc, argv, "network", "the M4 Board's wireless network");
    netinfo(g_buf);
    if (!(g_buf[0] & 1)) {
        say("  no M4 Board\n");
        done(HW_SKIP);
    }
    if (!(g_buf[0] & 2) || !(g_buf[1] | g_buf[2] | g_buf[3] | g_buf[4])) {
        say("  the board is not on a network (its own configuration page sets that up)\n");
        done(HW_SKIP);
    }
    scr("  this machine is ");
    addr(g_buf + 1);
    scr("\n");
    t = jiffies();
    r = resolve(g_host, ip);
    if (r < 0)
        badno("the address of lincpc.revive8bit.com");
    else {
        say("  a name found in ");
        tenths((jiffies() - t) / 5);
        say(" s\n");
        fd = socket(SOCK_STREAM);
        if (fd < 0)
            badno("a socket");
        else {
            socktimeout(fd, 1000);
            t = jiffies();
            if (connect(fd, ip, 80) < 0)
                badno("a connection to port 80");
            else {
                say("  connected in ");
                tenths((jiffies() - t) / 5);
                say(" s\n");
                p = "GET /repo/0.9.0/INDEX HTTP/1.0\r\nHost: lincpc.revive8bit.com\r\nUser-Agent: LinCPC\r\n\r\n";
                t = jiffies();
                if (write(fd, p, strlen(p)) < 0)
                    badno("sending");
                n = read(fd, g_buf, 250);
                if (n < 12 || memcmp(g_buf, "HTTP/1.", 7))
                    bad("no answer of a web server");
                else {
                    g_buf[12] = 0;
                    say("  the server answers ");
                    say(g_buf + 9);
                }
                while (n > 0) {
                    got += n;
                    n = read(fd, g_buf, 250);
                }
                if (n < 0)
                    badno("receiving");
                say(", ");
                num((unsigned)got);
                say(" bytes, ");
                num(rate(got, jiffies() - t));
                say(" a second\n");
            }
            close(fd);
        }
    }
    // the other way: a PC's browser connects to the CPC
    netinfo(g_buf);
    fd = socket(SOCK_STREAM);
    if (fd < 0 || bind(fd, 8080) < 0 || listen(fd) < 0)
        badno("waiting on port 8080");
    else {
        scr("\n  On a PC or a phone of the same network open  http://");
        addr(g_buf + 1);
        scr(":8080\n  (SPACE when you have none; two minutes) ");
        socktimeout(fd, 25);
        r = -1;
        i = 0;
        for (n = 0; n < 240 && r < 0 && i != ' '; n++) {
            r = accept(fd);
            i = key(0);
        }
        scr("\n");
        if (r < 0) {
            say("  a connection from outside: none came\n");
            close(fd);
            done(h_bad ? HW_BAD : HW_MUTE);
        }
        socktimeout(fd, 100);
        i = 0;                          // the request's head, up to its empty line
        for (n = 0; n < 2000 && i < 2; n++) {
            if (read(fd, c, 1) != 1)
                break;
            if (c[0] == '\n')
                i++;
            else if (c[0] != '\r')
                i = 0;
        }
        p = "HTTP/1.0 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
            "<h1>LinCPC answers</h1><p>This page comes from the Amstrad.</p>";
        if (i < 2 || write(fd, p, strlen(p)) < 0)
            bad("a connection came in, but not a request");
        msleep(500);
        close(fd);
        i = yes("Does the browser show \"LinCPC answers\"?");
        if (i == 0)
            bad("the answer did not arrive");
        else if (i < 0)
            done(HW_MUTE);
    }
    done(HW_OK);
    return 0;
}
