// netchess.cpp - Chess with somebody else, each at an Amstrad, over the site of LinCPC (plan item 231)
//
//      netchess
//
//      on the PC:   tools/lcc.py sdk/desk/netchess.cpp -o NETCHESS -I build/desk --pages 41
//
// The board, the men and the rules are Chess's (chess.cpp, taken in here without its player: a program of the
// desktop has 41 pages at most, and that one fills them). The game is the site's: it knows the moves, says whose turn
// it is and how it ended, and refuses what the rules do not allow, so that neither has to trust the other's machine.
// chesswire asks it (sdk/community/chesswire.cpp): once for a move, and all the time whether the other has moved, while
// the window goes on. A game goes on for as long as the two like, an evening or weeks: Games shows them all.
#define NETCHESS
#include "chess.cpp"

int g_ver, g_ply;                       // the game's version at the site, the moves that the site has
char g_key[18];                         // with it one may watch
int g_kid;                              // chesswire, which watches
long g_again;                           // when it is tried again
char g_file[16];                        // chesswire's answers
int g_fd = -1, g_rat, g_rn;
char g_rb[64];

// ---- chesswire -----------------------------------------------------------------------------------
int in_line(char *to, int n)            // a line of the answer: its length, -1 at the end
{
    int k = 0;
    for (;;) {
        if (g_rat == g_rn) {
            g_rn = read(g_fd, g_rb, sizeof g_rb);
            g_rat = 0;
            if (g_rn <= 0) {
                g_rn = 0;
                to[k] = 0;
                return k ? k : -1;
            }
        }
        char c = g_rb[g_rat++];
        if (c == '\n')
            break;
        if (k < n - 1)
            to[k++] = c;
    }
    to[k] = 0;
    return k;
}

void in_close()
{
    if (g_fd >= 0)
        close(g_fd);
    g_fd = -1;
    unlink(g_file);
}

int answer(int hush)                    // the file: 1, its lines to be read; 0: a window says why not (hush: only if it was
{                                       // the site that said no), -1: the site cannot be reached
    char t[40];
    g_rat = g_rn = 0;
    g_fd = open(g_file, O_RDONLY, 0);
    if (g_fd < 0) {
        say("No chesswire");
        return 0;
    }
    in_line(t, sizeof t);
    if (t[0] == 'o')
        return 1;
    in_close();
    if (!hush || t[0] == 'n')
        tell(t + 3);
    return t[0] == 'n' ? 0 : -1;
}

int wire(const char *what)             // chesswire FILE what: its pid
{
    char t[72];
    strcpy(t, g_file);
    strcat(t, " ");
    strcat(t, what);
    unlink(g_file);
    return spawn("/usr/bin/chesswire", t);
}

void quiet()                            // nobody watches
{
    if (g_kid > 0) {
        kill(g_kid, SIGTERM);
        waitpid(g_kid, 0);
    }
    g_kid = 0;
}

int ask_(const char *what, int hush)    // to its end: as answer()
{
    quiet();
    desk_busy(1);
    int pid = wire(what);
    if (pid > 0)
        waitpid(pid, 0);
    desk_busy(0);
    return answer(hush);
}

int ask(const char *what) { return ask_(what, 0) > 0; }

char *text(char *to, const char *word, int id)          // "word ID"; where it ends
{
    strcpy(to, word);
    strcat(to, " ");
    itoa(id, to + strlen(to));
    return to + strlen(to);
}

void watch()
{
    char t[48], *p = text(t, "watch", g_id);
    *p++ = ' ';
    strcpy(p, g_key);
    strcat(p, " ");
    itoa(g_ver, p + strlen(p));
    g_kid = wire(t);
}

// ---- the game --------------------------------------------------------------------------------------
int fits(const char *t, Move *m)        // the move that is written e2e4 or e7e8q, if it is one here
{
    int from = (t[1] - '1') * 16 + t[0] - 'a', to = (t[3] - '1') * 16 + t[2] - 'a', n = ch_legal(), kind = 0;
    if (t[4])
        kind = M_PROMO + (t[4] == 'n' ? 0 : t[4] == 'b' ? 1 : t[4] == 'r' ? 2 : 3);
    for (int k = 0; k < n; k++)
        if (ch_m[k].from == from && ch_m[k].to == to && (!kind || ch_m[k].kind == kind)) {
            memcpy((char *)m, (char *)&ch_m[k], sizeof(Move));
            return 1;
        }
    return 0;
}

void written(int v, char *t)            // and the other way: a move of the game as text
{
    Move m;
    unpack(v, &m);
    t[0] = 'a' + (m.from & 7);
    t[1] = '1' + (m.from >> 4);
    t[2] = 'a' + (m.to & 7);
    t[3] = '1' + (m.to >> 4);
    t[4] = m.kind >= M_PROMO ? "nbrq"[m.kind - M_PROMO] : 0;
    t[5] = 0;
}

char *field(char **p)                   // the next field of a line, parted by TABs
{
    char *s = *p, *e = s;
    while (*e && *e != '\t')
        e++;
    if (*e)
        *e++ = 0;
    *p = e;
    return s;
}

int ending(const char *s)               // the site's word for it
{
    const char *w = "mate stalethreefiftybare givenagreelate long ";
    for (int k = 0; k < 9; k++)
        if (!memcmp(s, w + 5 * k, 4))
            return k == 0 ? OV_MATE : k == 1 ? OV_STALE : k == 2 ? OV_THREE : k == 3 ? OV_FIFTY : k == 4 ? OV_BARE : k == 5 ? OV_GIVEN
                   : k == 6 ? OV_AGREED : k == 7 ? OV_LATE : OV_LONG;
    return OV_NO;
}

// The answer is a game: what the board has not is played on it, one move so that it is seen. 1, or 0
int game()
{
    char l[84], *p = l, *s, t[8];
    Move m;
    int id, white, at = 0, i, k, all, over;
    if (in_line(l, sizeof l) < 0) {
        in_close();
        return 0;
    }
    id = atoi(field(&p));
    white = *field(&p) == 'w';
    s = field(&p);
    strncpy_(g_vs, s, sizeof g_vs);
    s = field(&p);
    g_offer = *s == 'o';
    over = ending(s);
    g_draw = *field(&p);
    g_ver = atoi(field(&p));
    strncpy_(g_key, field(&p), sizeof g_key);
    g_ply = atoi(field(&p));
    all = id != g_id;                   // (another one: from its beginning)
    if (all) {
        g_id = id;
        g_me = white ? 0 : 8;
        g_flip = !white;
        again(0);
    }
    g_over = OV_NO;
    while (in_line(l, sizeof l) > 0 && strcmp(l, "end"))
        for (p = l; *p; at++) {
            for (i = 0; *p && *p != ' '; p++)
                if (i < 6)
                    t[i++] = *p;
            t[i] = 0;
            while (*p == ' ')
                p++;
            if (at < g_n) {             // it stands here already, or is it another?
                char have[8];
                written(g_h[at], have);
                if (!strcmp(have, t))
                    continue;
                again(at);
                all = 1;
            }
            if (g_n >= GAME - 1 || !fits(t, &m)) {
                in_close();
                say("Not a game");
                return 0;
            }
            if (!all && at == g_ply - 1)
                play(&m);
            else {
                do_move(&m);
                all = 1;
            }
        }
    in_close();
    if (g_n > g_ply) {                  // (what the site has not: a move of mine that it did not take)
        again(g_ply);
        all = 1;
    }
    g_unsent = 0;
    g_over = over;
    if (all) {
        g_sel = NOSQ;
        g_nleg = 0;
        show_all();
    } else
        state();
    return 1;
}

void send()                             // my last move, to the site; later again, if it cannot be reached
{
    char t[48], *p = text(t, "move", g_id);
    *p++ = ' ';
    itoa(g_n - 1, p);
    strcat(p, " ");
    written(g_h[g_n - 1], p + strlen(p));
    int r = ask_(t, 1);
    if (r > 0)
        game();
    else if (r < 0) {
        g_unsent = 1;
        g_again = jiffies() + 500;
        state();
    } else {                            // (the site did not want it: the game as it is there)
        text(t, "open", g_id);
        if (ask(t))
            game();
    }
}

void leave()
{
    quiet();
    g_id = g_unsent = 0;
    g_over = OV_NO;
    g_me = 16;
    again(0);
}

// ---- its windows -----------------------------------------------------------------------------------
int g_twin, g_tl;

void tell(const char *why)              // what the site or chesswire says, in a window: longer than the label
{
    char t[34];
    int w = win_new("The site says", 24, 60, 36, 28), k = strlen(why), at = 0;
    struct DeskEvent e;
    if (w < 0)
        return;
    for (int r = 0; r < 2 && at < k; r++) {
        int n = k - at;
        if (n > 32)
            for (n = 32; n > 1 && why[at + n] != ' '; n--)
                ;
        memcpy(t, why + at, n);
        t[n] = 0;
        ctl_label(w, 2, 2 + r * 8, t);
        for (at += n; why[at] == ' '; at++)
            ;
    }
    ctl_button(w, 14, 18, 8, "OK");
    win_show(w);
    while (pix_event(&e, -1) > 0)
        if (e.win == w && (e.kind == EV_CLICK || e.kind == EV_CLOSE || e.kind == EV_KEY))
            break;
    if (!px_quit)
        win_close(w);
}

void line(char *t, char *l, char *kind, int *id)        // of the list: as one reads it
{
    char *p = l, *k = field(&p), *n = field(&p), *c = field(&p), *vs = field(&p), *ply = field(&p), *st = p;
    int turn = (atoi(ply) & 1 ? 'b' : 'w') == *c, i;
    *kind = *k == 'g' ? 'g' : *k == 'm' ? 'm' : 'j';
    *id = atoi(n);
    strcpy(t, *k == 'm' ? "You offer" : vs);
    if (*k == 'm' && *vs != '-') {
        strcat(t, " ");
        strcat(t, vs);
    }
    if (*k == 'o')
        strcat(t, " offers");
    else if (*k == 'a')
        strcat(t, " asks you");
    for (i = strlen(t); i < 20; i++)
        t[i] = ' ';
    strcpy(t + 20, *k == 'm' ? *c == 'w' ? "white " : "black " : *c == 'w' ? "you: white " : "you: black ");
    strcat(t, *k == 'm' ? "take it back" : *k != 'g' ? "play" : strcmp(st, "play") ? "over" : turn ? "your move" : "waits");
}

void games()                            // all that there are, for me: a click plays one
{
    char l[64], t[64], kind[12];
    int id[12], n = 0, w, grid, r = -1;
    struct DeskEvent e;
    say("Asking...");
    if (!ask("list")) {
        state();
        return;
    }
    w = win_new("Games", 14, 24, 47, 98);
    if (w < 0) {
        in_close();
        return;
    }
    grid = ctl_grid(w, 1, 2, 45, 12);
    ctl_label(w, 2, 88, "A click on one: it is played");
    win_show(w);
    while (n < 12 && in_line(l, sizeof l) > 0 && strcmp(l, "end")) {
        line(t, l, &kind[n], &id[n]);
        grid_put(w, grid, n, 0, t);
        n++;
    }
    in_close();
    if (!n)
        grid_put(w, grid, 0, 0, "None yet: offer one (Game)");
    while (pix_event(&e, -1) > 0)
        if (e.win == w && e.kind == EV_GRID && e.key < n) {
            r = e.key;
            break;
        } else if (e.win == w && e.kind == EV_CLOSE)
            break;
    if (px_quit)
        return;
    win_close(w);
    if (r >= 0) {
        char *p = text(l, kind[r] == 'g' ? "open" : kind[r] == 'm' ? "end" : "join", id[r]);
        if (kind[r] == 'm') {
            strcpy(p, " cancel");
            if (ask(l)) {
                in_close();
                if (id[r] == g_id)
                    leave();
            }
        } else if (ask(l))
            game();
        if (!px_quit)
            show_all();
    } else
        state();
}

void somebody()                         // a game offered to one person: whom?
{
    char t[48];
    struct DeskEvent e;
    int w = win_new("Ask somebody", 20, 60, 40, 30);
    if (w < 0)
        return;
    ctl_label(w, 2, 2, "The name at the site, then RETURN:");
    ctl_field(w, 2, 12, 20, "");
    win_show(w);
    t[0] = 0;
    while (pix_event(&e, -1) > 0)
        if (e.win == w && e.kind == EV_ENTER) {
            strcpy(t, "new - ");
            strncpy_(t + 6, e.text, 18);
            break;
        } else if (e.win == w && e.kind == EV_CLOSE)
            break;
    if (px_quit)
        return;
    win_close(w);
    if (t[0] && t[6] && !strchr(t + 6, ' ') && ask(t))
        game();
}

int hands(struct DeskEvent *e, int *down)       // the mouse on the board, the keys: 1 when I have moved
{
    int n = g_n, sq;
    if (e->kind == EV_GRID && e->ctl == px_ctl && mine()) {
        sq = under(e);
        *down = NOSQ;
        if (sq == NOSQ)
            choose(NOSQ);
        else if (g_sel != NOSQ && to_there(sq))
            ;
        else if (ch_b[sq] && (ch_b[sq] & 8) == ch_side) {
            choose(sq == g_sel ? NOSQ : sq);
            *down = g_sel;
        } else if (g_sel != NOSQ)
            choose(NOSQ);
    } else if (e->kind == EV_UP && e->ctl == px_ctl) {
        sq = under(e);                  // (taken along with the button held)
        if (*down != NOSQ && sq != *down && sq != NOSQ && mine() && !to_there(sq))
            choose(NOSQ);
        *down = NOSQ;
    } else if (e->kind == EV_KEY)
        for (char *p = e->text; *p && mine(); p++)
            if (*p == 27) {
                if (p[1] == '[' && p[2])
                    p += 2;
                else {
                    g_typed[0] = 0;
                    choose(NOSQ);
                }
            } else
                typed(*p);
    return g_n > n;
}

int menu(int m, int k)                  // 1: the program ends
{
    char t[32], *p;
    if (m == 0) {
        if (k == 0)
            games();
        else if (k < 3) {
            if (ask(k == 1 ? "new w" : "new b"))
                game();
        } else if (k == 3)
            somebody();
        else
            return 1;
    } else if (g_id && !g_over && !g_offer) {
        p = text(t, "end", g_id);
        strcpy(p, k ? " resign" : " draw");
        if (ask(t))
            game();
    }
    if (!px_quit)
        state();
    return 0;
}

int main(int argc, char **argv)
{
    struct DeskEvent e;
    int down = NOSQ, mode, got;
    if (desk_join(3) < 0) {
        printf("netchess: no desktop runs (startx)\n");
        return 1;
    }
    strcpy(g_file, "/tmp/ches");
    itoa(getpid(), g_file + 9);
    ch_open();
    g_me = 16;
    again(0);
    mode = pix_mode();
    g_win = win_new("Chess with others", mode == 0 ? 0 : 8, 0, 60, 170);
    if (g_win < 0)
        return 1;
    win_adapt(g_win);
    win_menu(g_win, "Game|Games...|Offer: I am white|Offer: I am black|Ask...|Quit");
    win_menu(g_win, "Play|Draw?|Resign");
    win_select(g_win);
    g_st = ctl_label(g_win, 43, 2, "");
    g_lv = ctl_label(g_win, 43, 11, "");
    g_grid = ctl_grid(g_win, 43, 22, WIDE, LINES);
    g_b[0] = ctl_button(g_win, 43, 117, 7, "Games");
    g_b[1] = ctl_button(g_win, 51, 117, 6, "Turn");
    if (make(mode) < 0) {
        printf("netchess: no memory for the board\n");
        return 1;
    }
    win_show(g_win);
    games();
    while (!px_quit) {
        if (px_new >= 0) {              // the desktop is in another mode: the board anew
            int m = px_new;
            px_new = -1;
            if (make(m) < 0)
                break;
            continue;
        }
        if (g_unsent && jiffies() - g_again >= 0)
            send();
        if (g_id && !g_over && !g_kid && !g_unsent)
            watch();
        got = pix_event(&e, g_kid || g_unsent ? 25 : -1);
        if (got < 0)
            break;
        if (g_kid > 0 && waitpid(g_kid, WNOHANG)) {     // the other has moved, or something else is new
            g_kid = 0;
            if (answer(0) > 0)
                game();
            else if (!px_quit) {        // (the game is no more: the other's account is gone)
                leave();
                show_all();
            }
        }
        if (!got || e.win != g_win)
            continue;
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_MENU) {
            if (menu(e.ctl, e.key))
                break;
        } else if (e.kind == EV_CLICK) {
            if (e.ctl == g_b[0])
                games();
            else {
                g_flip = !g_flip;
                board();
            }
        } else if (hands(&e, &down))
            send();
    }
    quiet();
    unlink(g_file);
    if (!px_quit)
        win_close(g_win);
    desk_close();
    return 0;
}
