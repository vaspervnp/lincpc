// tools.cpp - what a client can do here: look at the screen, type, press keys, move the mouse
//
// Places are those of the picture that screenshot sends, 640 x 400 in every mode. A program that holds the
// screen has a pointer of its own, 320 x 200 (the desktop, SuperBASIC, Paint), and only it knows where that is: so it is
// first sent into the corner at the top left, where it stops, and from there to its place.

static char t_text[1];                  // (the empty text)

static void t_begin()
{
    o_result();
    o_str("\"content\":[{\"type\":\"text\",\"text\":\"");
}

static void t_end(int bad)
{
    o_str("\"}],\"isError\":");
    o_str(bad ? "true" : "false");
    o_str("}}");
    o_end();
}

void t_say(const char *text)
{
    t_begin();
    o_str(text);
    t_end(0);
}

void t_fail(const char *text)
{
    t_begin();
    o_str(text);
    t_end(1);
}

static void t_screen(Screen *s)         // which screen it is, in words
{
    o_str(s->shown < 6 ? "Console tty" : "Text desktop ");
    o_num(s->shown < 6 ? s->shown + 1 : s->shown - 5);
    if (s->drawn) {
        o_str(", where a program draws (the desktop or a game), in Mode ");
        o_num(s->mode);
    }
}

static int t_int(char *args, const char *name, int none, int from, int to)      // a number, or what it is without one
{
    int n;
    if (!js_int(js_find(args, name), &n))
        return none;
    return n < from ? from : n > to ? to : n;
}

// ---- the screen ----
static void t_shot(char *args)
{
    Screen s;
    pf_sleep(t_int(args, "wait_ms", 0, 0, 9999));
    pf_screen(&s);
    t_begin();
    t_screen(&s);
    o_str("\"},{\"type\":\"image\",\"mimeType\":\"image/png\",\"data\":\"");
    shot(&s);
    t_end(0);
}

static void t_read(char *args)
{
    Screen s;
    u16 *row = (u16 *)g_body;           // (the message has been read: its place is free)
    int tty, x, y, n, k, r, empty = 0;
    pf_sleep(t_int(args, "wait_ms", 0, 0, 9999));
    pf_screen(&s);
    tty = t_int(args, "console", 0, 1, 6) - 1;
    if (tty < 0) {
        tty = s.shown;
        if (tty >= 6 || s.drawn) {
            t_fail("The screen shows no text console now but a picture (the desktop or a game): take a screenshot, or name a console.");
            return;
        }
    }
    if (pf_text(tty, &x, &y) < 0) {
        t_fail("That console is not in use.");
        return;
    }
    t_begin();
    for (r = 0; r < 24; r++) {
        pf_row(r, row);
        for (n = 80; n && row[n - 1] <= ' '; n--)
            ;
        if (!n) {                       // (rows without text: only when some follows them)
            empty++;
            continue;
        }
        for (; empty; empty--)
            o_json('\n');
        for (k = 0; k < n; k++)
            o_json(row[k]);
        o_json('\n');
    }
    o_str("\"},{\"type\":\"text\",\"text\":\"Console tty");
    o_num(tty + 1);
    o_str(", 80 columns, 24 rows; the cursor is in column ");
    o_num(x + 1);
    o_str(" of row ");
    o_num(y + 1);
    o_chr('.');
    if (tty != s.shown)
        o_str(" It is not the one on the screen.");
    t_end(0);
}

// ---- the keyboard ----
static void t_type(char *args)
{
    char *p = js_find(args, "text");
    int n, i, r = 0, c;
    n = js_text(p, p, BODY);
    if (n < 0) {
        t_fail("type_text needs a text.");
        return;
    }
    for (i = 0; i < n; i++) {
        c = p[i];
        if (c == 13 && p[i + 1] == 10)
            continue;
        r = pf_type(c == 10 ? 13 : c);
        if (r)
            break;
    }
    if (r < 0)
        t_fail("Nothing takes the keys now.");
    else if (r) {
        t_begin();
        o_str("Only ");
        o_num(i);
        o_str(" of ");
        o_num(n);
        o_str(" bytes were typed: the program on the screen has stopped reading its keys.");
        t_end(1);
    } else {
        pf_typed();
        pf_settle(100);                 // (so that a look at the screen now shows what came of it)
        t_begin();
        o_str("Typed ");
        o_num(n);
        o_str(n == 1 ? " byte." : " bytes.");
        t_end(0);
    }
}

static int k_char(const char *keys, int c)      // which of them types c, or -1
{
    int i;
    if (c != '~')                       // (it stands for "none here")
        for (i = 0; keys[i]; i++)
            if (keys[i] == c)
                return i;
    return -1;
}

static int k_look(const char *p, const char *name, int n)       // the number behind a name of n letters, or -1
{
    int i;
    while (*p) {
        for (i = 0; p[i] != ' '; i++)
            ;
        if (i == n && !memcmp(p, name, n))
            return atoi(p + i + 1);
        p += i + 1;
        while (*p != ' ')
            p++;
        p++;
    }
    return -1;
}

// the matrix number (a line and a bit: sdk/include/gfx.h) of a key, or -1
static int k_find(const char *name, int n, int *shift)
{
    int i;
    *shift = 0;
    if (n == 1) {                       // what each key of the lines 2 to 8 types, alone and with SHIFT
        i = k_char("~[~]~~\\~^-@p;:/.09oilkm,87uyhjn 65rtgfbv43ewsdcx12~q~a~z", name[0]);
        if (i < 0) {
            *shift = 1;
            i = name[0] == '~' ? 8 : k_char("~{~}~~`~~=|P+*?>_)OILKM<('UYHJN~&%RTGFBV$#EWSDCX!\"~Q~A~Z", name[0]);
        }
        return i < 0 ? -1 : i + 16;
    }
    return k_look("up 0 right 1 down 2 f9 3 f6 4 f3 5 enter 6 f. 7 left 8 copy 9 f7 10 f8 11 f5 12 f1 13 f2 14 f0 15 clr 16 "
                  "return 18 f4 20 shift 21 ctrl 23 space 47 esc 66 escape 66 tab 68 caps 70 joy_up 72 joy_down 73 "
                  "joy_left 74 joy_right 75 joy_fire2 76 joy_fire 77 joy_fire1 77 del 79 delete 79 backspace 79 ", name, n);
}

static void t_down(char *m, int key) { m[key >> 3] |= 1 << (key & 7); }

static void t_key(char *args)
{
    char name[40], m[10];
    int key, i, k, mods = 0, shift, hold, times, seen;
    char *p, *q;
    Screen s;
    pf_screen(&s);
    if (js_text(js_find(args, "key"), name, sizeof name) < 1) {
        t_fail("press_key needs a key.");
        return;
    }
    memset(m, 0, 10);
    p = name;
    for (;;) {                          // ctrl+shift+f1
        for (q = p + 1; *q && *q != '+'; q++)
            ;
        if (!*q || !q[1])
            break;
        *q = 0;
        if (!strcmp(p, "shift")) {
            mods |= 1;
            t_down(m, 21);
        } else if (!strcmp(p, "ctrl")) {
            mods |= 2;
            t_down(m, 23);
        } else if (!strcmp(p, "copy")) {
            mods |= 4;
            t_down(m, 9);
        } else {
            t_fail("Before a + there can be shift, ctrl and copy.");
            return;
        }
        p = q + 1;
    }
    key = k_find(p, strlen(p), &shift);
    if (key < 0) {
        t_fail("There is no such key. A character, or: return, esc, tab, del, clr, space, up, down, left, right, "
               "copy, enter, caps, f0 to f9, joy_up, joy_down, joy_left, joy_right, joy_fire.");
        return;
    }
    if (shift) {
        mods |= 1;
        t_down(m, 21);
    }
    t_down(m, key);
    hold = t_int(args, "hold_ms", 60, 20, 9999);
    times = t_int(args, "times", 1, 1, 100);
    for (i = 0; i < times; i++) {
        seen = pf_keyseen();
        pf_key(m, key, mods);
        pf_sleep(hold);
        for (k = 0; k < 20 && s.drawn && (pf_keyseen() - seen & 255) < 2; k++)
            pf_sleep(20);               // (a game that looks at the keys now and then: until it has)
        memset(name, 0, 10);            // and let go
        pf_key(name, 255, 0);
        pf_sleep(40);
        pf_typed();
    }
    pf_settle(100);
    t_say("Pressed.");
}

// ---- the mouse ----
static int p_kind;                      // what pf_pointer said
static void p_none() { t_fail("There is no pointer on the screen now: it shows a text console. The desktop has one (startx)."); }
static void p_deaf() { t_fail("The program on the screen does not read the mouse."); }

static int p_to(int x, int y, int near) // the pointer to a place; near: beside it, one count to go. The way that is left, 0 if none; -99: failed
{
    int cx, cy, i, w = 0;
    p_kind = pf_pointer(&cx, &cy);
    if (!p_kind) {
        p_none();
        return -99;
    }
    if (p_kind == 2) {                  // cells of 8 x 16 dots, four counts each
        for (i = 0; i < 6; i++) {
            cx = x / 8 - cx;
            cy = y / 16 - cy;
            if (!cx && !cy)
                return 0;
            pf_mouse(cx * 4, cy * 4, 0);
            pf_pointer(&cx, &cy);
        }
        return 0;
    }
    x /= 2;
    if (near) {
        w = x ? 1 : -1;
        x -= w;
    }
    if (pf_mouse(-340, -220, 0) < 0 || pf_mouse(x, y / 2, 0) < 0) {
        p_deaf();
        return -99;
    }
    return w;
}

static int t_button(char *args)
{
    char b[8];
    return js_text(js_find(args, "button"), b, sizeof b) > 0 && !strcmp(b, "right") ? 2 : 1;
}

static void t_move(char *args)
{
    int x = t_int(args, "x", -1, 0, 639), y = t_int(args, "y", -1, 0, 399), cx, cy;
    if (x >= 0 && y >= 0) {
        if (p_to(x, y, 0) == -99)
            return;
    } else {                            // a distance: for a game, whose mouse has no place
        x = t_int(args, "dx", 0, -2000, 2000);
        y = t_int(args, "dy", 0, -2000, 2000);
        p_kind = pf_pointer(&cx, &cy);
        if (!p_kind) {
            p_none();
            return;
        }
        if (pf_mouse(x / 2, y / 2, 0) < 0) {
            p_deaf();
            return;
        }
    }
    t_say("Moved.");
}

static void t_click(char *args)
{
    int x = t_int(args, "x", -1, 0, 639), y = t_int(args, "y", -1, 0, 399), b = t_button(args);
    int i, w, n = t_int(args, "times", 1, 1, 5);
    if (x < 0 || y < 0) {
        t_fail("click needs x and y, a place in the picture of screenshot.");
        return;
    }
    w = p_to(x, y, 1);
    if (w == -99)
        return;
    for (i = 0; i < n; i++) {
        pf_mouse(w, 0, b);              // (the last step comes with the button: once it is read, the button is too)
        pf_sleep(w ? 40 : 120);
        w = 0;
        pf_mouse(0, 0, 0);
        pf_released();
        pf_sleep(60);
    }
    pf_settle(100);
    t_say("Clicked.");
}

static void t_drag(char *args)
{
    int x = t_int(args, "from_x", -1, 0, 639), y = t_int(args, "from_y", -1, 0, 399);
    int tx = t_int(args, "to_x", -1, 0, 639), ty = t_int(args, "to_y", -1, 0, 399);
    int b = t_button(args), w, i, n, dx, dy, gx = 0, gy = 0, k;
    if (x < 0 || y < 0 || tx < 0 || ty < 0) {
        t_fail("drag needs from_x, from_y, to_x and to_y, places in the picture of screenshot.");
        return;
    }
    w = p_to(x, y, 1);
    if (w == -99)
        return;
    pf_mouse(w, 0, b);
    pf_sleep(120);
    if (p_kind == 2) {
        dx = (tx / 8 - x / 8) * 4;
        dy = (ty / 16 - y / 16) * 4;
    } else {
        dx = tx / 2 - x / 2;
        dy = ty / 2 - y / 2;
    }
    n = (abs(dx) > abs(dy) ? abs(dx) : abs(dy)) / 16 + 1;       // (in steps, as a hand does it)
    for (i = 1; i <= n; i++) {
        k = dx * i / n;
        w = dy * i / n;
        pf_mouse(k - gx, w - gy, b);
        gx = k;
        gy = w;
    }
    pf_sleep(120);
    pf_mouse(0, 0, 0);
    pf_released();
    pf_sleep(60);
    pf_settle(100);
    t_say("Dragged.");
}

void call_tool(char *name, char *args)
{
    if (!args)
        args = t_text;
    if (!strcmp(name, "screenshot"))
        t_shot(args);
    else if (!strcmp(name, "read_screen"))
        t_read(args);
    else if (!strcmp(name, "type_text"))
        t_type(args);
    else if (!strcmp(name, "press_key"))
        t_key(args);
    else if (!strcmp(name, "move_mouse"))
        t_move(args);
    else if (!strcmp(name, "click"))
        t_click(args);
    else if (!strcmp(name, "drag"))
        t_drag(args);
    else
        o_err(200, "-32602", "Unknown tool");
}
