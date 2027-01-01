// maps.cpp - Maps: OpenStreetMap in a window of the desktop (plan item 225)
//
//      deskmaps
//
//      on the PC:   tools/lcc.py sdk/desk/maps.cpp -o DESKMAPS -I build/desk --pages 41
//
// OpenStreetMap answers over https alone, and the M4 Board has no TLS. LinCPC Bridge, a program on a PC of the
// network, asks it, draws the map in the bytes of this screen's mode and hands out any rectangle of it
// (docs/MAPS.md, bridge/LinCPC.Bridge/Map; where the PC is: ../bridge/bridge.h). So what is left here is what a map is under the hand: it is dragged, moved with the cursor keys, made larger
// and smaller, and places are found by their names.
//
// The picture is one of <deskdraw.h>'s, as large as the screen (80 bytes by 200 lines); the window shows a part
// of it, so there is map around what is seen, and a short drag needs no network. When the map has moved, what
// of the picture is still good is moved in it and only the rest is asked for, what is seen first. An event that
// comes meanwhile goes before the next request.
//
// Places are counted at zoom 19, the nearest: columns of four pixels (the world has 2^25) and lines (2^27); at
// zoom z that is so many shifted by 19 - z. No sine is taken but for the degrees at the bottom.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <math.h>
#define DESK_SIZE
#define DESK_SELECT
#define DESK_DRAW
#include <desk.h>
#include <deskdraw.h>
#include <gfx.h>
#include <http.h>
#define U_BUF 512
#include "util.h"
#include "../bridge/bridge.h"
#define PX_BITS
#define PX_MAP
#define PX_TILES 3
#include "pix.h"

enum { WIDE = 80, HIGH = 200, ZLAST = 19, TOP = 15, BOTTOM = 10, PIECE = 20 };
long g_x = 18175317, g_y = 53237344;    // the middle of the window, at zoom 19: the Mediterranean
int g_z = 2;
long c_x, c_y;                          // the picture's first column and line, at zoom g_z
int c_l, c_t, c_r, c_b;                 // what of the picture is the map (c_r = 0: nothing yet)
int g_vw, g_vh;                         // the window shows so many bytes and lines of it
int g_ww, g_wh;                         // the window's columns; its lines under the title
int g_failed;                           // the last request: nothing more is asked until something is done
int g_pin;                              // a place was found: it has a mark, at p_x, p_y
long p_x, p_y;

int g_win, g_where, g_say, g_wide, g_find, g_in, g_out, g_help;
int g_hold;                             // the button is down on the map: where it went down, and the map then
int h_x, h_y, h_moved;
long h_gx, h_gy;
struct DeskEvent g_e, g_next;           // the event at hand; one that came while the map was fetched
int g_has;

struct http g_h;
char g_site[64], g_url[164], g_row[PIECE * WIDE];

// pens 4 to 15 of Mode 0, as bridge/LinCPC.Bridge/Map/MapSheet.cs has them (Inks)
const char g_inks[12] = {GFX_BRIGHT_WHITE, GFX_PASTEL_BLUE, GFX_PASTEL_GREEN, GFX_SEA_GREEN, GFX_WHITE, GFX_BRIGHT_RED,
                         GFX_BRIGHT_YELLOW, GFX_BRIGHT_BLUE, GFX_RED, GFX_BLACK, GFX_BLACK, GFX_BLACK};
const char g_edge[10] = {0x3C, 0x7E, 0xFF, 0xFF, 0xFF, 0x7E, 0x7E, 0x3C, 0x18, 0x18};       // the mark, and what is in it
const char g_core[10] = {0x00, 0x3C, 0x66, 0x66, 0x7E, 0x3C, 0x3C, 0x18, 0x00, 0x00};

void say(const char *s)
{
    char t[33];
    int n = strlen(s);
    if (n > 32)
        n = 32;
    memcpy(t, s, n);
    t[n] = 0;
    ctl_text(g_win, g_say, t);
}

void credit()                           // whose the map is: seen whenever there is nothing else to say
{
    say("(c) OpenStreetMap contributors");
}

char *number(char *to, long n)          // n in figures; what is behind it
{
    char t[12];
    int i = 0;
    if (n < 0) {
        *to++ = '-';
        n = -n;
    }
    do {
        t[i++] = '0' + (int)(n % 10);
        n /= 10;
    } while (n);
    while (i)
        *to++ = t[--i];
    *to = 0;
    return to;
}

// ---- where it is ---------------------------------------------------------------------------------
char *degrees(char *to, float v, char plus, char minus)
{
    char side = plus;
    if (v < 0) {
        v = -v;
        side = minus;
    }
    long n = (long)(v * 10000.0f + 0.5f);
    to = number(to, n / 10000);
    n %= 10000;
    if (g_z > 5) {
        *to++ = '.';
        int digits = g_z > 12 && px_mode ? 4 : 2;          // (no room in Mode 0)
        int v4 = (int)n;
        for (int k = 1000; digits; digits--, k /= 10)
            *to++ = '0' + v4 / k % 10;
    }
    *to++ = side;
    *to = 0;
    return to;
}

void where()                            // the middle in degrees, the zoom, how wide the land in the window is
{
    char t[40], *q;
    float up = 3.1415927f * (1.0f - (float)(g_y >> 3) / 8388608.0f), e = exp(up), back = 1.0f / e;
    q = degrees(t, atan((e - back) / 2.0f) * 57.29578f, 'N', 'S');
    *q++ = ' ';
    q = degrees(q, (float)(g_x >> 2) * 360.0f / 8388608.0f - 180.0f, 'E', 'W');
    ctl_text(g_win, g_where, t);
    if (g_ww < 60) {
        ctl_text(g_win, g_wide, "");
        return;
    }
    float m = 156543.0f * 2.0f / (e + back) * (float)(g_vw * 4);
    for (int k = 0; k < g_z; k++)
        m = m / 2.0f;
    int km = m > 3000.0f;
    long n = (long)(km ? m / 1000.0f : m);
    q = number(t, n);
    strcpy(q, km ? " km across, " : " m across, ");
    strcat(t, "zoom ");
    u_num(t, g_z);
    while (strlen(t) < 28)
        strcat(t, " ");
    ctl_text(g_win, g_wide, t);
}

// ---- the picture ---------------------------------------------------------------------------------
int even(int bytes)                     // (a column of Mode 0 is two bytes)
{
    return px_mode ? bytes : bytes & -2;
}

long first_x() { return (g_x >> (ZLAST - g_z)) - even(g_vw >> 1); }     // the window's first column and line
long first_y() { return (g_y >> (ZLAST - g_z)) - (g_vh >> 1); }

void view()                             // the window shows its part of the picture
{
    int at = (int)(first_x() - c_x);
    if (!px_mode)
        at &= -2;
    canvas_view(g_win, px_ctl, 1, TOP, at, (int)(first_y() - c_y), px_mode ? g_vw : g_vw >> 1, g_vh);
}

void show(int l, int t, int r, int b)   // bytes and lines of the picture: on to the screen
{
    if (!px_mode) {
        l >>= 1;
        r = r + 1 >> 1;
    }
    canvas_show(g_win, px_ctl, l, t, r - l, b - t);
}

void blank(int l, int t, int r, int b)
{
    int s = px_mode == 2 ? 3 : px_mode == 1 ? 2 : 1;
    if (l < r && t < b)
        pix_rect(l << s, t, (r << s) - 1, b - 1, 0);
}

void mark()                             // the place that was found
{
    if (!g_pin)
        return;
    long x = (p_x >> (ZLAST - g_z)) - c_x, y = (p_y >> (ZLAST - g_z)) - c_y;
    if (x < 1 || x > WIDE - 2 || y < 10 || y > HIGH)
        return;
    int s = px_mode == 2 ? 3 : px_mode == 1 ? 2 : 1, px = (int)x << s;
    pix_bits(px - 4, (int)y - 10, g_edge, 10, 1, 1, 1, 1);
    pix_bits(px - 4, (int)y - 10, g_core, 10, 1, 1, 1, 2);
}

int pending()                           // has something happened meanwhile?
{
    if (!g_has && pix_event(&g_next, 0) > 0)
        g_has = 1;
    return g_has || px_quit;
}

// The bridge asks OpenStreetMap one thing in a second, as they came, and tells who is not next (503) how long it may
// be. That is shown, and asked again after three seconds or when something else happened: the place is kept.
int nobody()                            // no bridge is set: 1, and it is said
{
    if (!g_site[0])
        say("No bridge is set: man bridge");
    return !g_site[0];
}

void queued()
{
    if (http_line(&g_h, g_row, 33) > 0)
        say(g_row);
    http_close(&g_h);
    if (!g_has && pix_event(&g_next, 150) > 0)
        g_has = 1;
}

// The request /api/map/mode/zoom/column/line/WxH into the picture at l, t: 0, or -1 (said at the bottom), 2 when it
// is in the queue. The whole of it (r - l is WIDE and nothing is there yet) comes from line `first` on and then what
// is above that, in one connection, since to make one takes as long as 5K; it is left (1) when something else happens.
int fetch(int l, int t, int r, int b, int first)
{
    int w = r - l, n, got = 0, y = first, end = b, whole = !c_r;
    char *q;
    if (nobody())
        return -1;
    strcpy(g_url, g_site);
    q = g_url + strlen(g_url);
    strcpy(q, "/api/map/");
    q = number(q + 9, px_mode);
    *q++ = '/';
    q = number(q, g_z);
    *q++ = '/';
    q = number(q, c_x + l);
    *q++ = '/';
    q = number(q, c_y + t);
    *q++ = '/';
    q = number(q, w);
    *q++ = 'x';
    q = number(q, b - t);
    if (first > t) {
        strcpy(q, "?first=");
        number(q + 7, first - t);
    }
    n = http_open(&g_h, g_url);
    if (n == 503) {
        queued();
        return 2;
    }
    if (n != 200) {
        if (n == 404)
            say("The bridge gives no maps (404)");
        else if (n > 0 && http_line(&g_h, g_row, 33) > 0)
            say(g_row);
        else
            say(http_error(n));
        http_close(&g_h);
        return -1;
    }
    int all = w * PIECE;
    for (;;) {
        if (y == end) {
            if (end == first || first == t)
                break;
            y = t;                      // what is above
            end = first;
        }
        if (got < w) {
            n = http_read(&g_h, g_row + got, all - got);
            if (n <= 0) {
                http_close(&g_h);
                say("The network stopped half way");
                return -1;
            }
            got += n;
        }
        n = got / w;                    // whole lines
        if (n > end - y)
            n = end - y;
        if (n) {
            desk_call(px_b + PX_ROWS, (int)px_st, y | n << 8, l, (int)g_row, w);
            show(l, y, r, y + n);
            y += n;
            got -= n * w;
            if (got)
                memcpy(g_row, g_row + n * w, got);
        }
        if (whole) {
            if (end == b) {
                c_l = 0;
                c_r = WIDE;
                c_t = first;
                c_b = y;
            }
            if (pending()) {
                http_close(&g_h);
                return 1;
            }
        }
    }
    http_close(&g_h);
    if (whole)
        c_t = t;
    return 0;
}

void place()                            // the picture around the window, with what of it is still good
{
    long x = first_x() - even(WIDE - g_vw >> 1), y = first_y() - (HIGH - g_vh >> 1);
    if (!px_mode && x & 1)
        x--;
    long dx = c_x - x, dy = c_y - y;    // so far its bytes go right, its lines down
    c_x = x;
    c_y = y;
    if (!c_r || dx <= -WIDE || dx >= WIDE || dy <= -HIGH || dy >= HIGH) {
        c_r = 0;
        return;
    }
    int h = (int)dx, v = (int)dy, w = WIDE - (h < 0 ? -h : h), n = HIGH - (v < 0 ? -v : v);
    int from = (v < 0 ? -v * WIDE : 0) + (h < 0 ? -h : 0), to = (v > 0 ? v * WIDE : 0) + (h > 0 ? h : 0);
    if (from != to) {
        int last = from < to ? (n - 1) * WIDE + w - 1 : 0;
        desk_call(px_b + PX_MOVE, (int)px_st, from + last, to + last, w | n << 8, 0);
    }
    c_l = c_l + h < 0 ? 0 : c_l + h;
    c_r = c_r + h > WIDE ? WIDE : c_r + h;
    c_t = c_t + v < 0 ? 0 : c_t + v;
    c_b = c_b + v > HIGH ? HIGH : c_b + v;
    if (c_l >= c_r || c_t >= c_b) {
        c_r = 0;
        return;
    }
    blank(0, 0, WIDE, c_t);             // what comes from the network is empty until then
    blank(0, c_b, WIDE, HIGH);
    blank(0, c_t, c_l, c_b);
    blank(c_r, c_t, WIDE, c_b);
}

void fill()                             // what is missing in the picture, a side at a time, what is seen first
{
    int ok = 0, busy = 0;
    while (!g_failed && !pending()) {
        int t = (int)(first_y() - c_y);
        if (c_r && !c_l && !c_t && c_r == WIDE && c_b == HIGH)
            break;
        if (!busy) {
            desk_busy(1);
            say("The map is coming...");
            busy = 1;
        }
        if (!c_r)
            ok = fetch(0, 0, WIDE, HIGH, t);
        else if (c_l) {
            ok = fetch(0, c_t, c_l, c_b, c_t);
            if (!ok)
                c_l = 0;
        } else if (c_r < WIDE) {
            ok = fetch(c_r, c_t, WIDE, c_b, c_t);
            if (!ok)
                c_r = WIDE;
        } else if (c_t && (c_t > t || c_b == HIGH)) {
            ok = fetch(0, 0, WIDE, c_t, 0);
            if (!ok)
                c_t = 0;
        } else {
            ok = fetch(0, c_b, WIDE, HIGH, c_b);
            if (!ok)
                c_b = HIGH;
        }
        if (ok < 0)
            g_failed = 1;
        else if (g_pin && ok != 2) {
            mark();
            pix_show();
        }
    }
    if (busy) {
        desk_busy(0);
        if (!g_failed)
            credit();
    }
}

void settle()                           // the map stands somewhere: the picture follows
{
    long l = first_x() - c_x, t = first_y() - c_y;
    int sx = WIDE - g_vw >> 2, sy = HIGH - g_vh >> 2;      // (half of the way to its edge)
    if (!c_r || l < sx || l > WIDE - g_vw - sx || t < sy || t > HIGH - g_vh - sy) {
        place();
        view();
    }
    where();
    fill();
}

// ---- moving --------------------------------------------------------------------------------------
void go(long x, long y)                 // the middle there
{
    if (y < 0)
        y = 0;
    if (y > 134217727)
        y = 134217727;
    g_x = x;
    g_y = y;
    g_failed = 0;
}

void step(int bytes, int lines)         // so far on the screen; at once, if the picture has it
{
    go(g_x + ((long)bytes << (ZLAST - g_z)), g_y + ((long)lines << (ZLAST - g_z)));
    long l = first_x() - c_x, t = first_y() - c_y;
    if (c_r && l >= 0 && l <= WIDE - g_vw && t >= 0 && t <= HIGH - g_vh)
        view();
}

void zoom(int by)
{
    int z = g_z + by;
    if (z < 1 || z > ZLAST)
        return;
    g_z = z;
    c_r = 0;
    g_failed = 0;
    g_x &= 33554431;                    // (once around the world and further: back)
}

void point(int x, int line)             // the middle where the pointer is
{
    step(even((x >> 2) - (g_vw >> 1)), line - (g_vh >> 1));
}

void drag()                             // the map under the hand, as far as the picture goes
{
    int x = canvas_x(&g_e), y = g_e.key, dx = h_x - x, dy = h_y - y;
    if (!h_moved && dx < 3 && dx > -3 && dy < 3 && dy > -3)
        return;
    h_moved = 1;
    dx = dx < 0 ? -even(-dx >> 2) : even(dx >> 2);
    go(h_gx + ((long)dx << (ZLAST - g_z)), h_gy + ((long)dy << (ZLAST - g_z)));
    long l = first_x() - c_x, t = first_y() - c_y;
    int shift = 0;
    if (l < 0) {
        g_x -= l << (ZLAST - g_z);
        shift = 1;
    } else if (l > WIDE - g_vw) {
        g_x -= l - (WIDE - g_vw) << (ZLAST - g_z);
        shift = 1;
    }
    if (t < 0) {
        g_y -= t << (ZLAST - g_z);
        shift = 1;
    } else if (t > HIGH - g_vh) {
        g_y -= t - (HIGH - g_vh) << (ZLAST - g_z);
        shift = 1;
    }
    view();
    if (shift && g_e.kind == EV_UP)     // let go beyond the picture's edge: all of the way
        go(h_gx + ((long)dx << (ZLAST - g_z)), h_gy + ((long)dy << (ZLAST - g_z)));
}

// ---- finding -------------------------------------------------------------------------------------
int other(int w)                        // an event of window w into g_e: 0 when it is closed or the desktop ends
{
    for (;;) {
        if (pix_event(&g_e, -1) <= 0)
            return 0;
        if (g_e.win == w)
            return g_e.kind != EV_CLOSE;
        if (g_e.kind == EV_CLOSE) {
            px_quit = 1;
            return 0;
        }
        if (g_e.kind != EV_MODE && g_e.kind != EV_STORE)
            win_show(w);
    }
}

enum { FOUND = 8, NAME = 100 };
struct Found { long x, y; int z; char name[NAME]; };
Found g_f[FOUND];

char *field(char **s)                   // the next of a line's fields, parted by tabs
{
    char *f = *s, *q = f;
    while (*q && *q != '\t')
        q++;
    if (*q)
        *q++ = 0;
    *s = q;
    return f;
}

int ask(const char *words)              // the bridge for places of that name: how many, -1 (said, or left)
{
    char *q;
    int n;
    if (nobody())
        return -1;
    strcpy(g_url, g_site);
    strcat(g_url, "/api/map/find?z=");
    q = number(g_url + strlen(g_url), g_z);
    strcpy(q, "&x=");
    q = number(q + 3, g_x & 33554431);
    strcpy(q, "&y=");
    q = number(q + 3, g_y);
    strcpy(q, "&q=");
    q += 3;
    for (; *words && q < g_url + strlen(g_site) + 96; words++)
        if ((*words >= '0' && *words <= '9') || (*words >= 'a' && *words <= 'z') || (*words >= 'A' && *words <= 'Z'))
            *q++ = *words;
        else {
            *q++ = '%';
            *q++ = "0123456789ABCDEF"[*words >> 4 & 15];
            *q++ = "0123456789ABCDEF"[*words & 15];
        }
    *q = 0;
    while ((n = http_open(&g_h, g_url)) == 503) {
        queued();
        if (g_has || px_quit) {         // (a key, a click: something else is wanted)
            credit();
            return -1;
        }
    }
    if (n != 200) {
        if (n > 0 && n != 404 && http_line(&g_h, g_row, 33) > 0)
            say(g_row);
        else
            say(n == 404 ? "The bridge gives no maps (404)" : http_error(n));
        http_close(&g_h);
        return -1;
    }
    n = 0;
    while (n < FOUND && http_line(&g_h, g_row, 400) > 0 && strcmp(g_row, "end")) {
        Found *f = &g_f[n];
        char *s = g_row;
        f->x = atol(field(&s));
        f->y = atol(field(&s));
        f->z = atoi(field(&s));
        field(&s);                      // (what it is: city, road)
        int k = strlen(s);
        if (k > NAME - 1) {
            k = NAME - 1;
            while (k && (s[k] & 0xC0) == 0x80)
                k--;
        }
        memcpy(f->name, s, k);
        f->name[k] = 0;
        if (f->z < 1 || f->z > ZLAST)
            f->z = 14;
        n++;
    }
    http_close(&g_h);
    return n;
}

void row(int w, int grid, int r, const char *s, int chars)      // UTF-8 into a row, so many letters of it
{
    char t[57];
    int x = 0;
    while (*s && x < chars) {
        int n = 0, c = 0;
        while (s[n] && x + c < chars) {
            int k = n + 1;
            while ((s[k] & 0xC0) == 0x80)
                k++;
            if (k > 56)
                break;
            n = k;
            c++;
        }
        memcpy(t, s, n);
        t[n] = 0;
        grid_put(w, grid, r, x, t);
        x += c;
        s += n;
    }
}

int choose(int n)                       // one of the places found: its number, -1
{
    int cols = px_mode ? 62 : 38;
    int w = win_new("Which one?", 2, 40, cols + 2, 18 + 7 * n), at = 0, r;
    if (w < 0)
        return 0;
    desk_nctl[w] = 0;
    int grid = ctl_sgrid(w, 1, 4, cols, n);
    grid_cursor(w, grid, -1, 0);
    for (int k = 0; k < n; k++)
        row(w, grid, k, g_f[k].name, cols);
    grid_mark(w, grid, 0);
    win_show(w);
    while ((r = other(w))) {
        if (g_e.kind == EV_GRID && g_e.key < n) {
            at = g_e.key;
            break;
        }
        if (g_e.kind != EV_KEY)
            continue;
        if (g_e.key == '\n' || g_e.key == '\r')
            break;
        if (g_e.key == 27 && g_e.text[1] == '[') {
            if (g_e.text[2] == 'A' && at)
                at--;
            if (g_e.text[2] == 'B' && at < n - 1)
                at++;
            grid_mark(w, grid, at);
        }
    }
    if (!px_quit)
        win_close(w);
    return r ? at : -1;
}

void find()
{
    char words[60];
    int w = win_new("Find a place", 14, 50, 38, 45), r, n;
    if (w < 0)
        return;
    desk_nctl[w] = 0;
    ctl_label(w, 2, 5, "A town, a street, a sight:");
    ctl_field(w, 2, 16, 34, "");
    ctl_label(w, 2, 33, "RETURN: find it");
    win_show(w);
    do
        r = other(w);
    while (r && g_e.kind != EV_ENTER);
    if (r)
        strcpy(words, g_e.text);
    if (px_quit)
        return;
    win_close(w);
    if (!r || !words[0])
        return;
    desk_busy(1);
    say("Looking for it...");
    n = ask(words);
    desk_busy(0);
    if (n < 0)
        return;
    if (!n) {
        say("Nothing of that name was found");
        return;
    }
    credit();
    r = n > 1 ? choose(n) : 0;
    if (r < 0)
        return;
    g_z = g_f[r].z;
    p_x = g_f[r].x;
    p_y = g_f[r].y;
    g_pin = 1;
    c_r = 0;
    go(p_x, p_y);
}

void about()
{
    const char *l[9];
    l[0] = "The map is OpenStreetMap's:";
    l[1] = "made by its contributors, free";
    l[2] = "for all under the ODbL. See";
    l[3] = "openstreetmap.org/copyright";
    l[4] = "A fault on it can be reported:";
    l[5] = "openstreetmap.org/fixthemap";
    l[6] = "Drag it, or the cursor keys; + -";
    l[7] = "zoom; a click: the middle there;";
    l[8] = "right button: nearer; F: find";
    int w = win_new("Maps", 14, 30, 38, 108), k;
    if (w < 0)
        return;
    desk_nctl[w] = 0;
    for (k = 0; k < 9; k++)
        ctl_label(w, 2, 4 + 9 * k + (k > 3 ? 3 : 0) + (k > 5 ? 3 : 0), l[k]);
    k = ctl_button(w, 15, 94, 8, "OK");
    win_show(w);
    while (other(w))
        if (g_e.kind == EV_CLICK || g_e.kind == EV_KEY)
            break;
    if (!px_quit)
        win_close(w);
}

// ---- the window ----------------------------------------------------------------------------------
void layout()
{
    g_vw = g_ww - 2;
    if (!px_mode)
        g_vw += g_vw;
    if (g_vw > WIDE)
        g_vw = WIDE;
    g_vh = g_wh - TOP - BOTTOM - 1;
    if (g_vh > HIGH)
        g_vh = HIGH;
    if (g_vh < 8)
        g_vh = 8;
    ctl_place(g_win, g_say, 1, g_wh - BOTTOM + 1, 0, 0);
    ctl_place(g_win, g_wide, g_ww < 60 ? g_ww - 2 : g_ww - 29, g_wh - BOTTOM + 1, 0, 0);
}

int picture(int mode)                   // in this mode: 0, or -1: no memory for it
{
    if (pix_open(g_win, mode, mode ? WIDE : WIDE / 2, HIGH, g_inks) < 0)
        return -1;
    pix_ink(0, 0);
    pix_ink(1, 1);
    pix_ink(2, mode == 2 ? 0 : 2);
    c_r = 0;
    layout();
    c_x = first_x() - even(WIDE - g_vw >> 1);
    if (!mode && c_x & 1)
        c_x--;
    c_y = first_y() - (HIGH - g_vh >> 1);
    blank(0, 0, WIDE, HIGH);
    px_x0 = 32767;                      // (it is shown by view)
    px_x1 = -1;
    view();
    return 0;
}

char *home(const char *name)
{
    char p[64];
    u_home(p);
    if (p[1])
        strcat(p, "/");
    strcat(p, name);
    return strcpy(u_buf, p);
}

void load()                             // the bridge's address; where the map was the last time
{
    char t[64];
    int fd, n;
    br_site(g_site);
    fd = open(home(".maps"), O_RDONLY, 0);
    n = fd < 0 ? 0 : read(fd, t, 63);
    if (fd >= 0)
        close(fd);
    t[n > 0 ? n : 0] = 0;
    char *q = t;
    int z = atoi(q);
    while (*q && *q != ' ')
        q++;
    if (z < 1 || z > ZLAST || !*q)
        return;
    g_z = z;
    g_x = atol(++q) & 33554431;
    while (*q && *q != ' ')
        q++;
    if (*q)
        go(g_x, atol(q + 1));
}

void save()
{
    char t[48], *q;
    int fd = open(home(".maps"), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;
    q = number(t, g_z);
    *q++ = ' ';
    q = number(q, g_x & 33554431);
    *q++ = ' ';
    q = number(q, g_y);
    *q++ = '\n';
    write(fd, t, q - t);
    close(fd);
}

void key()
{
    int c = g_e.key, far = g_e.ctl == 2 ? 1 : 2;        // (with SHIFT as far as the window goes)
    for (const char *s = g_e.text; *s; s++) {
        if (*s == 27 && s[1] == '[' && s[2]) {
            c = s[2];
            if (c == 'A')
                step(0, -(g_vh >> far));
            else if (c == 'B')
                step(0, g_vh >> far);
            else if (c == 'C')
                step(even(g_vw >> far), 0);
            else if (c == 'D')
                step(-even(g_vw >> far), 0);
            s += 2;
        } else if (*s == '+' || *s == ';' || *s == '=')         // (; is + without SHIFT)
            zoom(1);
        else if (*s == '-')
            zoom(-1);
        else if ((*s | 32) == 'f' || *s == '/') {
            find();
            return;
        } else if (*s == '?' || (*s | 32) == 'h') {
            about();
            return;
        }
    }
}

int main()
{
    if (desk_join(2) < 0) {
        printf("deskmaps: no desktop runs (startx)\n");
        return 1;
    }
    load();
    int mode = pix_mode(), ok;
    g_ww = mode ? 70 : 40;
    g_win = win_new("Maps", mode ? 5 : 0, 4, 70, 172);
    if (g_win < 0)
        return 1;
    win_adapt(g_win);
    win_select(g_win);
    g_wh = 172;
    g_find = ctl_button(g_win, 1, 1, 8, "Find");
    g_in = ctl_button(g_win, 10, 1, 4, "+");
    g_out = ctl_button(g_win, 15, 1, 4, "-");
    g_help = ctl_button(g_win, 20, 1, 4, "?");
    g_where = ctl_label(g_win, 25, 3, "");
    g_say = ctl_label(g_win, 1, g_wh - BOTTOM + 1, "");
    g_wide = ctl_label(g_win, 41, g_wh - BOTTOM + 1, "");
    ok = picture(mode);
    credit();
    win_show(g_win);
    while (!ok && !px_quit) {
        if (px_new >= 0) {              // another mode: the picture anew
            int m = px_new;
            px_new = -1;
            ok = picture(m);
            continue;
        }
        if (g_has) {
            memcpy(&g_e, &g_next, sizeof(struct DeskEvent));
            g_has = 0;
        } else {
            int got = pix_event(&g_e, g_hold ? -1 : 0);
            if (got < 0)
                break;
            if (!got) {                 // nothing waits: the map comes to where it was moved
                settle();
                if (g_has || px_new >= 0 || px_quit)
                    continue;
                if (pix_event(&g_e, -1) <= 0)
                    break;
            }
        }
        if (g_e.win != g_win)
            continue;
        if (g_e.kind == EV_CLOSE)
            break;
        if (g_e.kind == EV_SIZE) {
            g_ww = g_e.ctl;
            g_wh = g_e.key;
            layout();
            place();
            view();
        } else if (g_e.kind == EV_KEY)
            key();
        else if (g_e.kind == EV_RIGHT && g_e.ctl == px_ctl) {
            point(canvas_x(&g_e), g_e.key);
            zoom(1);
        } else if (g_e.kind == EV_GRID && g_e.ctl == px_ctl) {
            g_hold = 1;
            h_moved = 0;
            h_x = canvas_x(&g_e);
            h_y = g_e.key;
            h_gx = g_x;
            h_gy = g_y;
        } else if (g_hold && (g_e.kind == EV_DRAG || g_e.kind == EV_UP) && g_e.ctl == px_ctl) {
            drag();
            if (g_e.kind == EV_UP) {
                g_hold = 0;
                if (!h_moved)
                    point(h_x, h_y);
            }
        } else if (g_e.kind == EV_CLICK) {
            g_hold = 0;
            if (g_e.ctl == g_find)
                find();
            else if (g_e.ctl == g_in)
                zoom(1);
            else if (g_e.ctl == g_out)
                zoom(-1);
            else if (g_e.ctl == g_help)
                about();
        }
    }
    save();
    if (!px_quit) {
        if (ok < 0) {
            msleep(100);
            printf("deskmaps: the desktop has no memory for the picture\n");
        }
        win_close(g_win);
    }
    desk_close();
    return ok ? 1 : 0;
}
