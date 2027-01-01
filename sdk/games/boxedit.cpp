/* boxedit.cpp - rooms for boxes, made on the Amstrad (plan item 239; docs/USAGE.md, section 18).

       tools/lcc.py sdk/games/boxedit.cpp -o BOXEDIT --pages 17

       boxedit [-l ROOM] [FILE.box]     without a name ~/rooms.box

   The cursor keys or the joystick move the frame; a letter puts something there: W a wall, G a goal,
   B a box, P the player, X or DEL nothing (a goal and a box on it are two letters). SPACE or fire puts
   the last one again, held down it draws. The floor makes itself: it is what the player can come to.
   T tries the room; who has solved it has said in how many pushes it can be done, and that stands
   behind PUSH for whoever plays it. N and V go to the next room and the one before, A adds one, K takes
   one away, M is its name, S saves, H tells all this, ESC ends.

   The file being changed is a copy in /tmp until S. */
#include "boxes/board.h"

char g_file[64], g_work[24], g_other[24], g_arg[24];
int cur = 5 * MW + 9, brush = T_WALL, dirty, unsaved, trying, ticks;
const char *g_say;                      /* what stands on the last line, for a while */

void bottom(const char *s, int pen)
{
    char t[22];
    int n = strlen(s);
    strcpy(t, s);
    while (n < 20)
        t[n++] = ' ';
    t[20] = 0;
    p_text(0, 192, t, pen);
}

void say(const char *s)
{
    g_say = s;
    ticks = 0;
    bottom(s, 6);
}

void frame(int on)                      /* around the square of the cursor */
{
    int at = cur % MW * 4, y = TOP + cur / MW * 16, b = gfx_pen(0, 10);
    if (!on) {
        tile(cur);
        return;
    }
    gfx_fill(gfx_at(at, y), b, 4, 2);
    gfx_fill(gfx_at(at, y + 14), b, 4, 2);
    gfx_fill(gfx_at(at, y), b, 1, 16);
    gfx_fill(gfx_at(at + 3, y), b, 1, 16);
}

void head()                             /* "EDIT  1/ 3  2 BOXES" */
{
    char t[24], *p;
    int a, n = 0;
    if (trying) {
        numbers();
        return;
    }
    for (a = 0; a < ALL; a++)
        n += box[a];
    strcpy(t, "EDIT ");
    p = p_num(t + 5, room + 1, 2);
    *p++ = '/';
    p = p_num(p, f_n > room ? f_n : room + 1, 2);
    p = p_num(p, n, 3);
    strcpy(p, n == 1 ? " BOX   " : " BOXES ");
    p_line(top_line, 0, t, 10);
}

void redraw()
{
    int i;
    gfx_fill(gfx_at(0, 0), 0, 80, 200);
    top_line[0] = 0;
    head();
    for (i = 0; i < ALL; i++)
        if (ground[i] != T_NOTHING || box[i] || i == man)
            tile(i);
    if (g_say)
        bottom(g_say, 6);
    else
        bottom(trying ? "U BACK R AGAIN ESC" : g_name[0] ? g_name : "H HELP  T TRY  S", 2);
    if (!trying)
        frame(1);
}

/* ---- the file ---- */

char g_buf[256];

int copy(int from, int to, unsigned n)  /* n bytes, or until the end: 0, -1: there is no room */
{
    int k;
    while (n) {
        k = read(from, g_buf, n < 256 ? (int)n : 256);
        if (k <= 0)
            break;
        if (write(to, g_buf, k) != k)
            return -1;
        n -= k;
    }
    return 0;
}

int out(int fd)                         /* the room as text; none if it is empty */
{
    int x, y, x0 = MW, x1 = -1, y0 = MH, y1 = -1, a, n;
    char *p = g_buf;
    for (a = 0; a < ALL; a++)
        if (ground[a] != T_NOTHING || box[a] || a == man) {
            x = a % MW;
            y = a / MW;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
    if (x1 < 0)
        return 0;
    if (f_from)
        *p++ = '\n';
    if (g_name[0]) {
        strcpy(p, "; ");
        strcat(p, g_name);
        strcat(p, "\n");
        p = strchr(p, 0);
    }
    if (fewest_) {
        strcpy(p, "; pushes ");
        p = p_num(strchr(p, 0), fewest_, fewest_ < 10 ? 1 : fewest_ < 100 ? 2 : 3);
        *p++ = '\n';
    }
    n = p - g_buf;
    if (write(fd, g_buf, n) != n)
        return -1;
    for (y = y0; y <= y1; y++) {
        p = g_buf;
        for (x = x0; x <= x1; x++) {
            a = y * MW + x;
            *p++ = ground[a] == T_WALL ? '#' : ground[a] == T_GOAL ? (box[a] ? '*' : a == man ? '+' : '.') : box[a] ? '$' : a == man ? '@' : ' ';
        }
        while (p > g_buf && p[-1] == ' ')
            p--;
        if (p == g_buf)
            *p++ = '#';                 /* (an empty row would end the room; it cannot be played anyway) */
        *p++ = '\n';
        if (write(fd, g_buf, p - g_buf) != p - g_buf)
            return -1;
    }
    return 0;
}

int keep(int gone)                      /* the room into the file in /tmp; gone: it is taken away */
{
    char t[24];
    int from, to, bad;
    if (!dirty && !gone)
        return 0;
    from = open(g_work, O_RDONLY, 0);
    to = open(g_other, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    bad = to < 0 || (from >= 0 && copy(from, to, f_from) < 0) || (!gone && out(to) < 0);
    if (from >= 0) {
        lseek(from, f_to);
        bad = bad || copy(from, to, 0xFFFF) < 0;
        close(from);
    }
    if (to >= 0)
        close(to);
    if (bad) {
        say("NO ROOM IN /TMP");
        return -1;
    }
    strcpy(t, g_work);
    strcpy(g_work, g_other);
    strcpy(g_other, t);
    dirty = 0;
    unsaved = 1;
    return 0;
}

void enter(int k)                       /* room k, or an empty one behind the last */
{
    room = k;
    if (file_room(g_work, k) < 0) {
        room = f_n;
        fewest_ = 0;
        g_name[0] = 0;
        build("_");
    } else
        file_build();
    dirty = 0;
}

int save()
{
    int from, to, bad;
    if (keep(0) < 0)
        return -1;
    from = open(g_work, O_RDONLY, 0);
    to = open(g_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    bad = to < 0 || (from >= 0 && copy(from, to, 0xFFFF) < 0);
    if (from >= 0)
        close(from);
    if (to >= 0)
        close(to);
    if (bad) {
        say("IT CANNOT BE WRITTEN");
        return -1;
    }
    unsaved = 0;
    return 0;
}

/* ---- what is put where ---- */

void put(int what)
{
    int old = man;
    if (what != T_MAN && what != T_BOX && what != T_GOAL && cur == man)
        man = -1;
    if (what == T_NOTHING || what == T_WALL) {
        box[cur] = 0;
        ground[cur] = what;
    } else if (what == T_GOAL)
        ground[cur] = ground[cur] == T_GOAL ? T_FLOOR : T_GOAL;
    else {
        if (ground[cur] == T_WALL || ground[cur] == T_NOTHING)
            ground[cur] = T_FLOOR;
        if (what == T_BOX) {
            box[cur] = !box[cur];
            if (cur == man)
                man = -1;
        } else {
            box[cur] = 0;
            man = cur;
            if (old >= 0 && old != cur)
                tile(old);
        }
    }
    brush = what;
    fewest_ = 0;                        /* (nobody has solved this one) */
    dirty = 1;
    tile(cur);
    frame(1);
    head();
}

char g_keys[37] = { KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q,
                    KEY_R, KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z, KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7,
                    KEY_8, KEY_9, KEY_SPACE };

void name_it()                          /* the room's name, typed on the last line */
{
    char t[24];
    int i, n = strlen(g_name);
    for (;;) {
        strcpy(t, g_name);
        t[n] = '_';
        t[n + 1] = 0;
        bottom(n < 20 ? t : g_name, 10);
        do {
            if (gfx_wait())
                redraw();
            p_keys();
        } while (!p_isnew);
        if (hit(KEY_RETURN, KEY_ENTER, KEY_ESC))
            break;
        if (hit(KEY_DEL, KEY_DEL, KEY_CLR) && n)
            g_name[--n] = 0;
        for (i = 0; i < 37 && n < 20; i++)
            if (gfx_key(p_new, g_keys[i])) {
                g_name[n++] = i < 26 ? 'A' + i : i < 36 ? '0' + i - 26 : ' ';
                g_name[n] = 0;
            }
    }
    while (n && g_name[n - 1] == ' ')
        g_name[--n] = 0;
    dirty = 1;
    redraw();
}

int ask(const char *what)               /* Y 1, N 0, ESC -1 */
{
    bottom(what, 6);
    for (;;) {
        if (gfx_wait()) {
            redraw();
            bottom(what, 6);
        }
        p_keys();
        if (hit(KEY_Y, KEY_Y, KEY_RETURN))
            return 1;
        if (hit(KEY_N, KEY_N, KEY_N))
            return 0;
        if (hit(KEY_ESC, KEY_ESC, KEY_ESC))
            return -1;
    }
}

const char *g_help[16] = {
    "W  A WALL", "G  A GOAL", "B  A BOX", "P  THE PLAYER", "X  NOTHING", "SPACE  THE SAME", "", "T  TRY IT", "N V  NEXT, BEFORE", "A  A NEW ROOM",
    "K  TAKE IT AWAY", "M  ITS NAME", "S  SAVE   ESC  END", "", "THE FLOOR COMES BY", "ITSELF."};

void help()
{
    int i;
    do {
        gfx_fill(gfx_at(0, 0), 0, 80, 200);
        for (i = 0; i < 16; i++)
            p_text(0, 8 + 11 * i, g_help[i], i < 6 ? 10 : 2);
        while (!(i = gfx_wait())) {
            p_keys();
            if (p_isnew)
                break;
        }
    } while (i);
    redraw();
}

void try_it()
{
    const char *w = wrong();
    int few = fewest_, n = 0;
    if (w) {
        redraw();
        say(w);
        return;
    }
    if (keep(0) < 0)
        return;
    trying = 1;
    g_say = 0;
    file_room(g_work, room);
    file_build();
    redraw();
    for (;;) {
        if (gfx_wait())
            redraw();
        p_keys();
        if (hit(KEY_ESC, KEY_Q, KEY_ESC))
            break;
        if (hit(KEY_R, KEY_R, KEY_R)) {
            file_build();
            redraw();
        } else
            steps();
        if (!to_go) {
            for (n = 0; n < 5; n++)
                p_note(0, snd_pitch(5, n * 3), 12, 0, 6, 0);
            n = pushes;
            break;
        }
    }
    trying = 0;
    enter(room);
    if (n && (!few || n < few)) {
        fewest_ = n;
        dirty = 1;
    }
    redraw();
    if (n) {
        p_num(g_arg, n, 3);
        strcat(g_arg, " PUSHES: DONE");
        for (w = g_arg; *w == ' '; w++)
            ;
        say(w);
    }
}

int main(int argc, char **argv)
{
    int i, d, was = -1, hold = 0, k, from;
    g_file[0] = 0;
    for (i = 1; i < argc; i++)
        if (argv[i][0] != '-' && argv[i - 1][0] != '-' && strlen(argv[i]) < 63)
            strcpy(g_file, argv[i]);
    if (!g_file[0]) {
        p_home("rooms.box");
        strcpy(g_file, p_file[0] ? p_file : "rooms.box");
    }
    strcpy(g_work, "/tmp/.box");
    itoa(getpid(), g_work + 9);
    strcpy(g_other, g_work);
    strcat(g_work, "a");
    strcat(g_other, "b");
    from = open(g_file, O_RDONLY, 0);
    k = open(g_work, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (from >= 0)
        copy(from, k, 0xFFFF);
    close(from);
    close(k);
    if (gfx_open(0) < 0) {
        printf("boxedit: the screen is not to be had (run it on a console, not with &)\n");
        unlink(g_work);
        return 1;
    }
    gfx_inks(pens);
    k = p_option(argc, argv, 'l', 1) - 1;
    enter(k < 0 ? 0 : k);
    redraw();
    p_keys();
    for (;;) {
        if (gfx_wait())
            redraw();
        p_keys();
        if (g_say && ++ticks == 150) {
            g_say = 0;
            bottom(g_name[0] ? g_name : "H HELP  T TRY  S", 2);
        }
        d = !p_isdown ? -1 : down(KEY_UP, KEY_JOY_UP, KEY_UP) ? 0 : down(KEY_DOWN, KEY_JOY_DOWN, KEY_DOWN) ? 1
            : down(KEY_LEFT, KEY_JOY_LEFT, KEY_LEFT) ? 2 : down(KEY_RIGHT, KEY_JOY_RIGHT, KEY_RIGHT) ? 3 : -1;
        if (d != was)
            hold = 0;
        was = d;
        if (again(&hold, d >= 0, 14, 4)) {
            k = cur + step[d];
            if (k >= 0 && k < ALL && (d < 2 || k / MW == cur / MW)) {
                frame(0);
                cur = k;
                frame(1);
                if (down(KEY_SPACE, KEY_FIRE1, KEY_COPY) && (brush == T_WALL || brush == T_NOTHING))
                    put(brush);
            }
        }
        if (!p_isnew)
            continue;
        if (hit(KEY_W, KEY_W, KEY_W))
            put(T_WALL);
        else if (hit(KEY_G, KEY_G, KEY_G))
            put(T_GOAL);
        else if (hit(KEY_B, KEY_B, KEY_B))
            put(T_BOX);
        else if (hit(KEY_P, KEY_P, KEY_P))
            put(T_MAN);
        else if (hit(KEY_X, KEY_DEL, KEY_CLR))
            put(T_NOTHING);
        else if (hit(KEY_SPACE, KEY_FIRE1, KEY_COPY))
            put(brush);
        else if (hit(KEY_H, KEY_H, KEY_H))
            help();
        else if (hit(KEY_M, KEY_M, KEY_M))
            name_it();
        else if (hit(KEY_T, KEY_T, KEY_T))
            try_it();
        else if (hit(KEY_S, KEY_S, KEY_S)) {
            if (save() == 0)
                say("SAVED");
            head();
        } else if (hit(KEY_K, KEY_K, KEY_K)) {
            if (ask("TAKE IT AWAY? Y N") == 1 && keep(1) == 0)
                enter(room && room + 1 >= f_n ? room - 1 : room);
            redraw();
        } else if (hit(KEY_A, KEY_N, KEY_V)) {
            k = hit(KEY_A, KEY_A, KEY_A) ? 99 : hit(KEY_N, KEY_N, KEY_N) ? room + 1 : room - 1;
            if (k >= 0 && keep(0) == 0) {
                file_room(g_work, 0);
                enter(k == 99 || k < f_n ? k : room);
            }
            redraw();
        } else if (hit(KEY_ESC, KEY_ESC, KEY_ESC)) {
            if (!dirty && !unsaved)
                break;
            k = ask("SAVE IT? Y N");
            if (k == 0 || (k == 1 && save() == 0))
                break;
            redraw();
        }
    }
    gfx_close();
    unlink(g_work);
    unlink(g_other);
    file_room(g_file, 0);
    printf("boxedit: %s has %d room%s\n", g_file, f_n, f_n == 1 ? "" : "s");
    return 0;
}
