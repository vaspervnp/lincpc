// snake.cpp - the snake game: eat, grow, and do not run into the wall or into yourself
//
//      on the PC:   tools/lcc.py sdk/examples/snake.cpp -o SNAKE --pages 8
//      on the CPC:  cc snake.cpp -m 8
//
//      snake [1-6]             the speed to start at (1 if nothing is said)
//
// The keys: the cursor keys or W A S D turn the snake, P or the space bar stops
// the game until a key is pressed, Q or ESC ends it.
//
// A square of the field is two characters wide, because a character of the
// CPC's 80 column screen is twice as high as it is wide. The snake and the wall
// are blanks in inverse video, which every terminal can draw: the console, a
// window (the field is as large as the window allows) and a login over the
// network. The best score is kept in the file .snake of the player's home.
//
// Like fm.cpp it keeps to the C++ that cc, the compiler on the CPC, knows.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef SI_TERM                         // (the small headers of cc do not have the kernel's numbers)
#define SI_TERM 2
#define TIOCGTTY 7
#endif

enum { MAXW = 37, MAXH = 21 };          // the field in squares, on a terminal of 80 x 24
enum { EMPTY = 0, UP = 1, RIGHT = 2, DOWN = 3, LEFT = 4, FOOD = 5 };
enum { K_NONE = 256, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_ESC };
enum { NDELAY = 16 };                   // for ttymode: keys as they are pressed, and reading does not wait
enum { GROWTH = 2, PER_LEVEL = 4, LEVELS = 6 };

int DX[5] = { 0, 0, 1, 0, -1 };         // a step in each direction
int DY[5] = { 0, -1, 0, 1, 0 };

// ---- the terminal: what is written is collected and goes out in pieces ----
class Screen {
    char buf[128];
    int n;
public:
    Screen() { n = 0; }
    void flush() {
        if (n)
            write(1, buf, n);
        n = 0;
    }
    void put(int c) {
        if (n == 128)
            flush();
        buf[n++] = c;
    }
    void str(const char *s);
    void fill(int c, int count);
    void num(unsigned v);
    void at(int row, int col);          // the cursor goes there: ESC [ row ; column H
    void block(int count) {             // `count` squares of wall or snake
        str("\033[7m");
        fill(' ', count * 2);
        str("\033[0m");
    }
    void cursor(int on) { str(on ? "\033[?25h" : "\033[?25l"); }
    int key();                          // the key that waits, or K_NONE
    int wait();                         // the next key, however long it takes
};

void Screen::str(const char *s)
{
    while (*s)
        put(*s++);
}

void Screen::fill(int c, int count)
{
    while (count-- > 0)
        put(c);
}

void Screen::num(unsigned v)
{
    char d[6];
    int i = 0;
    do {
        d[i++] = '0' + v % 10;
        v = v / 10;
    } while (v);
    while (i)
        put(d[--i]);
}

void Screen::at(int row, int col)
{
    put(27);
    put('[');
    num(row);
    put(';');
    num(col);
    put('H');
}

// In an ESC sequence: its next byte, if it comes within a fifth of a second. On a console the bytes
// of a cursor key are there at once; in a Terminal window of the desktop, over telnet and over ssh
// another program types them into the terminal one at a time, a moment later: looked for at once
// they were not there, and the cursor key was ESC, which ends the game (plan item 194).
int next_byte(char *c)                  // (on a console, terminals 0 to 5, it is there or does not come)
{
    int tries = ioctl(0, TIOCGTTY, 0) < 6 ? 1 : 10;
    for (int i = 0; i < tries; i++) {
        if (read(0, c, 1) > 0)
            return 1;
        if (tries > 1)
            msleep(20);
    }
    return 0;
}

int Screen::key()                       // a cursor key comes as ESC [ letter
{
    char c;
    flush();
    if (read(0, &c, 1) <= 0)
        return K_NONE;
    if (c >= 'A' && c <= 'Z')
        return c + 32;
    if (c != 27)
        return c;
    if (!next_byte(&c) || c != '[' || !next_byte(&c))
        return K_ESC;
    if (c == 'A')
        return K_UP;
    if (c == 'B')
        return K_DOWN;
    if (c == 'C')
        return K_RIGHT;
    if (c == 'D')
        return K_LEFT;
    return K_NONE;
}

int waited;                             // how long the player took to press keys: the dice are thrown with it

int Screen::wait()
{
    int k;
    while ((k = key()) == K_NONE) {
        msleep(20);
        waited++;
    }
    return k;
}

Screen scr;

// ---- the best score, in the file .snake of the player's home directory ----
// The home is the sixth field of the line of /etc/passwd whose third field is
// the player's number: name:x:1000:1000:name:/home/name:/bin/sh
class Best {
    char path[56];
    unsigned kept;                      // what the file says
public:
    unsigned score;
    Best();
    void keep();                        // write the best score down, if it is a new one
};

Best::Best()
{
    char buf[64];
    int fd = open("/etc/passwd", O_RDONLY, 0);
    int n, i, c;
    int field = 0, len = 0, mine = 0, found = 0;
    unsigned uid = getuid();
    unsigned v = 0;
    score = kept = 0;
    path[0] = 0;
    if (fd < 0)
        return;
    while (!found && (n = read(fd, buf, 64)) > 0)
        for (i = 0; i < n && !found; i++) {
            c = buf[i];
            if (c == ':' || c == '\n') {
                if (field == 2)
                    mine = v == uid;
                if (field == 5 && mine)
                    found = 1;
                else if (c == '\n') {
                    field = 0;
                    v = 0;
                    len = 0;
                    mine = 0;
                } else
                    field++;
            } else if (field == 2)
                v = v * 10 + (c - '0');
            else if (field == 5 && mine && len < 48)
                path[len++] = c;
        }
    close(fd);
    if (!found) {
        path[0] = 0;
        return;
    }
    strcpy(path + len, "/.snake");
    fd = open(path, O_RDONLY, 0);
    if (fd < 0)
        return;
    n = read(fd, buf, 8);
    close(fd);
    for (i = 0; i < n && buf[i] >= '0' && buf[i] <= '9'; i++)
        score = score * 10 + (buf[i] - '0');
    kept = score;
}

void Best::keep()                       // (once a game, not at every bite: where the system saves itself to an
{                                       // SD card, every change of a file is followed by such a save)
    char d[8];
    int i = 0, fd;
    unsigned value = score;
    if (score == kept || !path[0])
        return;
    kept = score;
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;                         // (a home that cannot be written to: the score lasts as long as the game)
    do {
        d[i++] = '0' + value % 10;
        value = value / 10;
    } while (value);
    while (i)
        write(fd, d + --i, 1);
    write(fd, "\n", 1);
    close(fd);
}

Best best;

// ---- the game ----
// The field remembers the snake by itself: a square the snake lies on holds the
// direction in which the snake went on from there. So the tail finds its way
// by reading the square it leaves, and no list of the snake's squares is kept.
class Game {
    char grid[MAXW * MAXH];
    int cols;                           // the columns of the terminal
    int hx, hy, tx, ty;                 // the head and the tail, in squares
    int dir;                            // where the snake is going
    int turn1, turn2;                   // turns the player asked for that are still to be made
    int grow;                           // squares the snake has still to grow
    int empty;                          // squares with nothing on them
    int eaten;
    int first;                          // the speed a game begins at
    int said;                           // the line of the field a message was written on
public:
    int w, h;                           // the field in squares
    int level;                          // the speed, 1 to LEVELS
    unsigned score;
    void size(int columns, int rows, int speed);
    void square(int x, int y);          // draw one square as the field has it
    void line(int y);                   // and a whole line of them
    void frame();
    void status();
    void say(const char *text);         // a message in the middle of the field
    void unsay() { line(said); }        // and the field again where it stood
    void fresh();                       // a new game: the snake in the middle of an empty field
    void feed();
    void turn(int to);
    int step();                         // 0: the snake has hit something
    int play();                         // one game. 0: the player wants no more
};

void Game::size(int columns, int rows, int speed)
{
    cols = columns;
    w = (columns - 1) / 2 - 2;          // a wall of one square on each side; the last column stays empty
    h = rows - 3;                       // a line for the score, and the wall above and below
    if (w > MAXW)
        w = MAXW;
    if (h > MAXH)
        h = MAXH;
    first = speed;
}

void Game::square(int x, int y)
{
    int what = grid[y * w + x];
    scr.at(y + 3, x * 2 + 3);
    if (x == hx && y == hy)
        scr.str("\033[7moo\033[0m");    // the head has eyes
    else if (what == EMPTY)
        scr.str("  ");
    else if (what == FOOD)
        scr.str("()");
    else
        scr.block(1);
}

void Game::line(int y)
{
    int x;
    for (x = 0; x < w; x++)
        square(x, y);
}

void Game::frame()
{
    int y;
    scr.str("\033[0m\033[2J");
    scr.at(2, 1);
    scr.block(w + 2);
    for (y = 0; y < h; y++) {
        scr.at(y + 3, 1);
        scr.block(1);
        scr.at(y + 3, w * 2 + 3);
        scr.block(1);
    }
    scr.at(h + 3, 1);
    scr.block(w + 2);
}

void Game::status()
{
    int wide = cols >= 46;              // (in a window the line is short, and the numbers may grow)
    scr.at(1, 1);
    scr.str(wide ? " Snake   Score " : " Score ");
    scr.num(score);
    scr.str(wide ? "   Best " : "  Best ");
    scr.num(best.score);
    scr.str(wide ? "   Speed " : "  Speed ");
    scr.num(level);
    scr.str("\033[K");
    if (cols >= 78) {
        scr.at(1, 46);
        scr.str("Arrows or WASD   P pause   Q quit");
    }
}

void Game::say(const char *text)
{
    int len = strlen(text);
    int room = w * 2;
    if (len > room)
        len = room;
    said = h / 2;
    if (said == hy)                     // not on top of the head: the player wants to see where it is
        said = said + 2 < h ? said + 2 : said - 2;
    scr.at(said + 3, 3 + (room - len) / 2);
    scr.str("\033[7m");
    while (len-- > 0)
        scr.put(*text++);
    scr.str("\033[0m");
}

void Game::fresh()
{
    int i;
    memset(grid, EMPTY, MAXW * MAXH);
    hy = ty = h / 2 - 1;                // (above the line the messages are written on)
    if (hy < 0)
        hy = ty = 0;
    tx = w / 2 - 2;
    hx = tx + 2;                        // three squares long, on its way to the right
    for (i = tx; i <= hx; i++)
        grid[hy * w + i] = RIGHT;
    dir = RIGHT;
    turn1 = turn2 = 0;
    grow = 0;
    empty = w * h - 3;
    eaten = 0;
    score = 0;
    level = first;
    frame();
    line(hy);
    status();
}

void Game::feed()                       // food on a square that is empty, wherever the dice say
{
    int at;
    if (empty <= 0)
        return;
    do
        at = rand() % (w * h);
    while (grid[at] != EMPTY);
    grid[at] = FOOD;
    empty--;
    square(at % w, at / w);
}

void Game::turn(int to)                 // up to two turns wait for their step: "up, left" typed fast is both
{
    int from = turn1 ? turn1 : dir;
    if (to == from || to == ((from + 1) & 3) + 1)
        return;                         // straight on, or back into its own neck: not a turn
    if (!turn1)
        turn1 = to;
    else if (!turn2)
        turn2 = to;
}

int Game::step()
{
    int x, y, was, was2, d;
    if (turn1) {
        dir = turn1;
        turn1 = turn2;
        turn2 = 0;
    }
    if (grow)
        grow--;
    else {                              // the tail goes on: the square it leaves says where to
        d = grid[ty * w + tx];
        grid[ty * w + tx] = EMPTY;
        empty++;
        square(tx, ty);
        tx = tx + DX[d];
        ty = ty + DY[d];
    }
    x = hx + DX[dir];
    y = hy + DY[dir];
    if (x < 0 || y < 0 || x >= w || y >= h)
        return 0;                       // the wall
    was = grid[y * w + x];
    if (was != EMPTY && was != FOOD)
        return 0;                       // itself
    grid[hy * w + hx] = dir;
    grid[y * w + x] = dir;
    d = hx;
    was2 = hy;
    hx = x;
    hy = y;
    square(d, was2);                    // where the head was is body now
    square(x, y);
    if (was == FOOD) {
        scr.put(7);                     // the bell: a beep (where the terminal has one)
        grow = grow + GROWTH;
        score = score + level * 10;
        eaten++;
        if (eaten % PER_LEVEL == 0 && level < LEVELS)
            level++;
        if (score > best.score)
            best.score = score;
        feed();
        status();
    } else
        empty--;
    return 1;
}

int Game::play()
{
    int k, alive = 1;
    best.keep();                        // (what the game before this one, or the one that was left, came to)
    fresh();
    say(" Press a key to start ");
    k = scr.wait();
    if (k == 'q' || k == K_ESC || k == 3)
        return 0;
    srand(waited * 31 + getpid());      // (how long the player took is what nobody can foretell)
    unsay();
    feed();
    while (alive) {
        while ((k = scr.key()) != K_NONE) {
            if (k == K_UP || k == 'w')
                turn(UP);
            else if (k == K_DOWN || k == 's')
                turn(DOWN);
            else if (k == K_LEFT || k == 'a')
                turn(LEFT);
            else if (k == K_RIGHT || k == 'd')
                turn(RIGHT);
            else if (k == 'q' || k == K_ESC || k == 3)
                return 0;
            else if (k == 'p' || k == ' ') {
                say(" Paused: press a key ");
                k = scr.wait();
                unsay();
                if (k == 'q' || k == K_ESC || k == 3)
                    return 0;
            }
        }
        alive = step();
        if (alive && empty == 0 && grow == 0) {
            say(" The field is full: you win! Again? (Y/N) ");
            alive = 2;
            break;
        }
        scr.flush();
        msleep(180 - level * 20);       // 160 ms a step at speed 1, 60 at speed 6
    }
    if (alive != 2) {
        scr.put(7);
        say(" Game over. Again? (Y/N) ");
    }
    scr.flush();
    best.keep();
    for (;;) {
        k = scr.wait();
        if (k == 'y' || k == '\n' || k == '\r')
            return 1;
        if (k == 'n' || k == 'q' || k == K_ESC || k == 3)
            return 0;
    }
}

Game game;

int main(int argc, char **argv)
{
    char info[64];
    int columns = 80, rows = 24, speed = 1;
    int tty;
    if (!isatty(0) || !isatty(1)) {
        puts("snake: this needs a terminal");
        return 1;
    }
    if (argc > 1)
        speed = atoi(argv[1]);
    if (speed < 1 || speed > LEVELS) {
        puts("usage: snake [1-6]    the speed to start at");
        return 1;
    }
    tty = ioctl(1, TIOCGTTY, 0);        // which terminal this is, and how large: a window can be small
    if (tty >= 0 && sysinfo(SI_TERM, tty, info) >= 0) {
        columns = info[1];
        rows = info[2];
    }
    game.size(columns, rows, speed);
    if (game.w < 8 || game.h < 5) {
        puts("snake: the terminal is too small");
        return 1;
    }
    ttymode(0, NDELAY);                 // keys as they are pressed, no echo, and reading does not wait
    scr.cursor(0);
    while (game.play())
        ;
    best.keep();
    scr.str("\033[0m\033[2J\033[H");    // leave the terminal as it was, and say how it went
    scr.cursor(1);
    scr.str("Snake: ");
    scr.num(game.score);
    scr.str(" points. The best so far: ");
    scr.num(best.score);
    scr.str(".\n");
    scr.flush();
    ttymode(0, COOKED);
    return 0;
}
