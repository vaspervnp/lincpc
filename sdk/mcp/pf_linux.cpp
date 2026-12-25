// pf_linux.cpp - mcpd on the PC, for its tests: the protocol and the pictures as they are, a screen out of a file
// (-S: 1 byte what is shown, 1 drawn, 1 mode, 17 inks, 16000 bytes, line by line; then text, 80 x 24 bytes), and
// what is typed, pressed and moved written to another (-L).
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <poll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static const char *g_screen = "", *g_log = "/dev/null", *g_tools = "build/mcp/tools.json";
static unsigned char g_s[20 + 16000 + 1920];
static int g_seen;

int pf_start() { signal(SIGPIPE, SIG_IGN); return 0; }
int pf_install() { return 0; }
int pf_option(char **argv, int *i, int argc)
{
    if (*i + 1 >= argc)
        return -1;
    if (!strcmp(argv[*i], "-S")) g_screen = argv[++*i];
    else if (!strcmp(argv[*i], "-L")) g_log = argv[++*i];
    else if (!strcmp(argv[*i], "-T")) g_tools = argv[++*i];
    else if (!strcmp(argv[*i], "-K")) strncpy(g_token, argv[++*i], 79);
    else return -1;
    return 0;
}
static void note(const char *what, int a, int b, int c)
{
    FILE *f = fopen(g_log, "a");
    fprintf(f, "%s %d %d %d\n", what, a, b, c);
    fclose(f);
}

int pf_listen(int port, int patient)
{
    struct sockaddr_in a;
    int s = socket(AF_INET, SOCK_STREAM, 0), on = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr *)&a, sizeof a) < 0 || listen(s, 8) < 0)
        return -1;
    return s;
}
int pf_take(int l)
{
    struct pollfd p = {l, POLLIN, 0};
    return poll(&p, 1, 0) < 1 ? -1 : accept(l, 0, 0);
}
int pf_recv(int c, char *buf, int n) { return read(c, buf, n); }
int pf_send(int c, const char *buf, int n) { return write(c, buf, n) == n ? n : -1; }
void pf_hangup(int c) { close(c); }
void pf_nap(int n) { usleep(n * 1000); }
void pf_sleep(int ms) { usleep(ms * 100); watch(); }
int pf_load(const char *path, char *buf, int n)
{
    int f = open(path, O_RDONLY), k;
    if (f < 0)
        return -1;
    k = read(f, buf, n);
    close(f);
    return k;
}
int pf_save(const char *path, const char *text) { return -1; }
u16 pf_noise() { return rand(); }
int tools_read(char *b, int n, int at)
{
    int f = open(g_tools, O_RDONLY), k;
    k = pread(f, b, n, at);
    close(f);
    return k;
}

static void load()
{
    memset(g_s, 0, sizeof g_s);
    pf_load(g_screen, (char *)g_s, sizeof g_s);
}
void pf_screen(Screen *s)
{
    load();
    s->shown = g_s[0];
    s->drawn = g_s[1];
    s->mode = g_s[2];
    memcpy(s->ink, g_s + 3, 17);
}
void pf_line(int y, char *to) { memcpy(to, g_s + 20 + y * 80, 80); }
int pf_text(int tty, int *x, int *y) { load(); *x = 3; *y = 4; return tty < 4 ? 0 : -1; }
void pf_row(int row, u16 *to)
{
    for (int i = 0; i < 80; i++)
        to[i] = g_s[16020 + row * 80 + i] >= 128 ? 0x380 + (g_s[16020 + row * 80 + i] & 127) : g_s[16020 + row * 80 + i];
}
int pf_type(int c) { note("type", c, 0, 0); return 0; }
void pf_typed() {}
void pf_settle(int most) {}
void pf_key(const char *down, int key, int mods)
{
    int bits = 0;
    for (int i = 0; i < 80; i++)
        bits += down[i >> 3] >> (i & 7) & 1;
    note("key", key, mods, bits);
}
int pf_keyseen() { return g_seen += 2; }
int pf_pointer(int *x, int *y) { load(); *x = *y = 0; return g_s[1] ? 1 : 0; }
int pf_mouse(int dx, int dy, int buttons) { note("mouse", dx, dy, buttons); return 0; }
int pf_released() { return 0; }
