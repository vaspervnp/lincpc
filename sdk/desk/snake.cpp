// snake.cpp - Snake on the desktop (plan item 102): the game of sdk/examples/snake.cpp in a window
// of its own. Eat, grow, and do not run into the wall or into yourself.
//
//      on the PC:   tools/lcc.py sdk/desk/snake.cpp -o DESKSNAKE --pages 8
//
//      desksnake [1-6]         the speed to start at (1 if nothing is said)
//
// The keys: the cursor keys or W A S D turn the snake, P or the space bar pause, N a new game,
// Q or ESC ends it; the menu Snake does the same. The field is a grid of the desktop, a square two
// cells wide (a cell is 4 x 7 pixels): the snake and the wall are cells in inverse video, the head
// has eyes, the food is (). Each step sends the desktop the few squares that changed. The best
// score is the console game's: the file .snake of the player's home.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <desk.h>

enum { W = 24, H = 16, COLS = 2 * W + 4, ROWS = H + 2 };   // the field in squares; the grid, with the wall
enum { EMPTY = 0, UP = 1, RIGHT = 2, DOWN = 3, LEFT = 4, FOOD = 5 };
enum { K_NONE = 0, K_UP = 'A' + 128, K_DOWN = 'B' + 128, K_RIGHT = 'C' + 128, K_LEFT = 'D' + 128, K_ESC = 27 };
enum { GROWTH = 2, PER_LEVEL = 4, LEVELS = 6 };
enum { M_NEW = 100, M_PAUSE, M_QUIT, M_CLOSE };     // what the menu or the window's close box asks

int DX[5] = { 0, 0, 1, 0, -1 };
int DY[5] = { 0, -1, 0, 1, 0 };

int g_win, g_grid, g_status;
char grid[W * H];                       // a square the snake lies on: where it went on from there
int hx, hy, tx, ty, dir, turn1, turn2, grow, empty, eaten, level, first, said;
unsigned score;
unsigned waited;                        // ticks the player took to press keys: the dice's seed

// ---- the best score, in ~/.snake (the console game's) ----
char g_best_path[56];
unsigned best, kept;

void best_load()                        // the home: the sixth field of our line of /etc/passwd
{
    char buf[64];
    int field = 0, len = 0, mine = 0, found = 0, n;
    unsigned uid = getuid(), v = 0;
    best = kept = 0;
    g_best_path[0] = 0;
    int fd = open("/etc/passwd", O_RDONLY, 0);
    if (fd < 0)
        return;
    while (!found && (n = read(fd, buf, 64)) > 0)
        for (int i = 0; i < n && !found; i++) {
            int c = buf[i];
            if (c == ':' || c == '\n') {
                if (field == 2)
                    mine = v == uid;
                if (field == 5 && mine)
                    found = 1;
                else if (c == '\n') {
                    field = len = mine = 0;
                    v = 0;
                } else
                    field++;
            } else if (field == 2)
                v = v * 10 + (c - '0');
            else if (field == 5 && mine && len < 48)
                g_best_path[len++] = c;
        }
    close(fd);
    if (!found) {
        g_best_path[0] = 0;
        return;
    }
    strcpy(g_best_path + len, "/.snake");
    fd = open(g_best_path, O_RDONLY, 0);
    if (fd < 0)
        return;
    n = read(fd, buf, 8);
    close(fd);
    for (int i = 0; i < n && buf[i] >= '0' && buf[i] <= '9'; i++)
        best = best * 10 + (buf[i] - '0');
    kept = best;
}

void best_keep()                        // (once a game: on an SD card every change of a file is a save)
{
    char d[8];
    if (best == kept || !g_best_path[0])
        return;
    kept = best;
    int fd = open(g_best_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;
    itoa(best, d);
    strcat(d, "\n");
    write(fd, d, strlen(d));
    close(fd);
}

// ---- the keys: a message's text, ESC [ x as x + 128 (a sequence may be split between two) ----
int g_kesc;

int keys_of(const char *p, int *k, int n)
{
    int m = 0;
    for (; *p && m < n; p++) {
        int c = *p & 255;
        if (g_kesc == 1) {
            g_kesc = c == '[' ? 2 : 0;
            if (!g_kesc)
                k[m++] = K_ESC;
            continue;
        }
        if (g_kesc == 2) {
            g_kesc = 0;
            k[m++] = c + 128;
            continue;
        }
        if (c == 27) {
            g_kesc = 1;
            if (!p[1]) {                // ESC alone
                g_kesc = 0;
                k[m++] = K_ESC;
            }
            continue;
        }
        k[m++] = c >= 'A' && c <= 'Z' ? c + 32 : c;
    }
    return m;
}

// the keys that came (into k, up to n), or a menu's choice or the close box as M_...; 0: none.
// ticks: how long to wait for the first (-1: for ever)
int g_k[16], g_nk, g_ik;

int next_key(int ticks)
{
    while (g_ik >= g_nk) {
        struct DeskEvent e;
        int r = desk_event(&e, ticks);
        if (r < 0)
            return M_CLOSE;
        if (r == 0)
            return K_NONE;
        if (e.kind == EV_CLOSE || e.kind == EV_QUIT)
            return M_CLOSE;
        if (e.kind == EV_MENU)
            return e.key == 0 ? M_NEW : e.key == 1 ? M_PAUSE : M_QUIT;
        if (e.kind == EV_KEY) {
            g_nk = keys_of(e.text, g_k, 16);
            g_ik = 0;
        }
    }
    return g_k[g_ik++];
}

int wait_key()                          // the next key, however long it takes
{
    int k;
    while ((k = next_key(5)) == K_NONE)
        waited += 5;
    return k;
}

int quits(int k)
{
    return k == 'q' || k == K_ESC || k == 3 || k == M_QUIT || k == M_CLOSE;
}

// ---- drawing: a square is two cells of the grid ----
char g_cell[3];

void square(int x, int y)
{
    int what = grid[y * W + x];
    if (x == hx && y == hy)
        g_cell[0] = g_cell[1] = 'o' | 128;              // the head has eyes
    else if (what == EMPTY)
        g_cell[0] = g_cell[1] = ' ';
    else if (what == FOOD) {
        g_cell[0] = '(';
        g_cell[1] = ')';
    } else
        g_cell[0] = g_cell[1] = ' ' | 128;
    g_cell[2] = 0;
    grid_put(g_win, g_grid, y + 1, x * 2 + 2, g_cell);
}

void line(int y)                        // a row of the field, with the wall at its ends
{
    char t[COLS + 1];
    t[0] = t[1] = t[COLS - 2] = t[COLS - 1] = ' ' | 128;
    for (int x = 0; x < W; x++) {
        int what = grid[y * W + x];
        char a, b;
        if (x == hx && y == hy)
            a = b = 'o' | 128;
        else if (what == EMPTY)
            a = b = ' ';
        else if (what == FOOD) {
            a = '(';
            b = ')';
        } else
            a = b = ' ' | 128;
        t[x * 2 + 2] = a;
        t[x * 2 + 3] = b;
    }
    t[COLS] = 0;
    grid_put(g_win, g_grid, y + 1, 0, t);
}

void wall(int row)
{
    char t[COLS + 1];
    memset(t, ' ' | 128, COLS);
    t[COLS] = 0;
    grid_put(g_win, g_grid, row, 0, t);
}

void status()
{
    char t[48], n[8];
    strcpy(t, "Score ");
    itoa(score, n);
    strcat(t, n);
    strcat(t, "   Best ");
    itoa(best, n);
    strcat(t, n);
    strcat(t, "   Speed ");
    itoa(level, n);
    strcat(t, n);
    ctl_text(g_win, g_status, t);
}

void say(const char *text)              // a message across the middle of the field
{
    char t[COLS + 1];
    int len = strlen(text);
    if (len > 2 * W)
        len = 2 * W;
    said = H / 2;
    if (said == hy)                     // (not over the head: the player wants to see where it is)
        said = said + 2 < H ? said + 2 : said - 2;
    for (int i = 0; i < len; i++)
        t[i] = text[i] | 128;
    t[len] = 0;
    grid_put(g_win, g_grid, said + 1, 2 + (2 * W - len) / 2, t);
}

// ---- the game: the field remembers the snake, a square holding the way it went on ----
void fresh()
{
    memset(grid, EMPTY, sizeof grid);
    hy = ty = H / 2 - 1;
    tx = W / 2 - 2;
    hx = tx + 2;                        // three squares long, on its way to the right
    for (int i = tx; i <= hx; i++)
        grid[hy * W + i] = RIGHT;
    dir = RIGHT;
    turn1 = turn2 = grow = eaten = 0;
    empty = W * H - 3;
    score = 0;
    level = first;
    wall(0);
    for (int y = 0; y < H; y++)
        line(y);
    wall(H + 1);
    status();
}

void feed()                             // food on an empty square, wherever the dice say
{
    if (empty <= 0)
        return;
    int at;
    do
        at = rand() % (W * H);
    while (grid[at] != EMPTY);
    grid[at] = FOOD;
    empty--;
    square(at % W, at / W);
}

void turn(int to)                       // up to two turns wait for their step: "up, left" typed fast is both
{
    int from = turn1 ? turn1 : dir;
    if (to == from || to == ((from + 1) & 3) + 1)
        return;                         // straight on, or back into its own neck
    if (!turn1)
        turn1 = to;
    else if (!turn2)
        turn2 = to;
}

int step()                              // 0: the snake has hit something
{
    if (turn1) {
        dir = turn1;
        turn1 = turn2;
        turn2 = 0;
    }
    if (grow)
        grow--;
    else {                              // the tail goes on: the square it leaves says where to
        int d = grid[ty * W + tx];
        grid[ty * W + tx] = EMPTY;
        empty++;
        square(tx, ty);
        tx += DX[d];
        ty += DY[d];
    }
    int x = hx + DX[dir], y = hy + DY[dir];
    if (x < 0 || y < 0 || x >= W || y >= H)
        return 0;                       // the wall
    int was = grid[y * W + x];
    if (was != EMPTY && was != FOOD)
        return 0;                       // itself
    grid[hy * W + hx] = dir;
    grid[y * W + x] = dir;
    int ox = hx, oy = hy;
    hx = x;
    hy = y;
    square(ox, oy);                     // where the head was is body now
    square(x, y);
    if (was == FOOD) {
        grow += GROWTH;
        score += level * 10;
        eaten++;
        if (eaten % PER_LEVEL == 0 && level < LEVELS)
            level++;
        if (score > best)
            best = score;
        feed();
        status();
    } else
        empty--;
    return 1;
}

// one game: 0 when the player wants no more
int play()
{
    best_keep();
    fresh();
    say(" Press a key to start ");
    int k = wait_key();
    if (quits(k))
        return 0;
    srand(waited * 31 + getpid());
    line(said);
    feed();
    int alive = 1;
    while (alive) {
        msleep(180 - level * 20);       // 160 ms a step at speed 1, 60 at speed 6, as in the console
        while ((k = next_key(0)) != K_NONE) {   // the keys that came meanwhile
            if (k == K_UP || k == 'w')
                turn(UP);
            else if (k == K_DOWN || k == 's')
                turn(DOWN);
            else if (k == K_LEFT || k == 'a')
                turn(LEFT);
            else if (k == K_RIGHT || k == 'd')
                turn(RIGHT);
            else if (k == 'n' || k == M_NEW)
                return 1;
            else if (quits(k))
                return 0;
            else if (k == 'p' || k == ' ' || k == M_PAUSE) {
                say(" Paused: press a key ");
                k = wait_key();
                line(said);
                if (quits(k))
                    return 0;
            }
        }
        alive = step();
        if (alive && empty == 0 && grow == 0) {
            say(" The field is full: you win! Again? (Y/N) ");
            alive = 2;
        }
    }
    if (alive != 2)
        say(" Game over. Again? (Y/N) ");
    best_keep();
    for (;;) {
        k = wait_key();
        if (k == 'y' || k == '\r' || k == '\n' || k == M_NEW)
            return 1;
        if (k == 'n' || quits(k))
            return 0;
    }
}

int main(int argc, char **argv)
{
    first = argc > 1 ? atoi(argv[1]) : 1;
    if (first < 1 || first > LEVELS) {
        printf("usage: desksnake [1-6]    the speed to start at\n");
        return 1;
    }
    if (desk_open() < 0) {
        printf("desksnake: no desktop runs (startx)\n");
        return 1;
    }
    best_load();
    g_win = win_new("Snake", 12, 20, COLS + 2, 14 + ROWS * 7 + 4);
    if (g_win < 0) {
        printf("desksnake: no room for a window\n");
        desk_close();
        return 1;
    }
    win_menu(g_win, "Snake|New game (N)|Pause (P)|Quit (Q)");
    g_status = ctl_label(g_win, 1, 3, "");
    g_grid = ctl_grid(g_win, 1, 13, COLS, ROWS);
    win_show(g_win);
    while (play())
        ;
    best_keep();
    win_close(g_win);
    desk_close();
    return 0;
}
