// walk.cpp - games of random moves by sdk/desk/chess.h, for tests/chessnet.py: the site's rules (web/LinCPC.Web/Chess) must
// be the same. A line for each position: the move that led to it (or "new"), all moves that may follow, and how it stands,
// with the times that it was there, the square behind a pawn counted and not counted.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../sdk/desk/chess.h"

int ch_ask() { return 0; }
int ch_sums(unsigned s) { return 0; }

static void put(int from, int to, int kind)
{
    printf("%c%c%c%c", 'a' + (from & 7), '1' + (from >> 4), 'a' + (to & 7), '1' + (to >> 4));
    if (kind >= M_PROMO)
        putchar("nbrq"[kind - M_PROMO]);
}

int main(int argc, char **argv)
{
    static unsigned with[400], without[400];
    Move mine[2] = {};
    srand(atoi(argv[1]));
    for (int game = 0; game < atoi(argv[2]); game++) {
        ch_open();
        ch_new();
        printf("new|");
        for (int ply = 0;; ply++) {
            int n = ch_legal(), a = 0, b = 0, ep = ch_ep;
            for (int k = 0; k < n; k++) {
                if (k)
                    putchar(' ');
                put(ch_m[k].from, ch_m[k].to, ch_m[k].kind);
            }
            with[ply] = ch_sum();
            ch_ep = NOSQ;
            without[ply] = ch_sum();
            ch_ep = ep;
            for (int k = 0; k <= ply; k++) {
                a += with[k] == with[ply];
                b += without[k] == without[ply];
            }
            const char *s = !n ? ch_check() ? "mate" : "stale" : ch_bare() ? "bare" : ch_fifty >= 100 ? "fifty" : "play";
            printf("|%s|%d|%d\n", s, a, b);
            if (s[0] != 'p' || a > 2 || ply == 218)
                break;
            Move m = ch_m[rand() % n];
            for (int t = 0; t < 3 && game % 3 == 0; t++) {      // (some games of quiet moves, for the draws)
                if (!ch_b[m.to] && (ch_b[m.from] & 7) != PAWN)
                    break;
                m = ch_m[rand() % n];
            }
            for (int k = 0; k < n && game % 5 == 1 && ply > 6 && rand() % 9; k++)      // (and some to and fro)
                if (ch_m[k].from == mine[ply & 1].to && ch_m[k].to == mine[ply & 1].from)
                    m = ch_m[k];
            mine[ply & 1] = m;
            put(m.from, m.to, m.kind);
            putchar('|');
            ch_root();
            ch_make(&m);
            ch_root();
            ch_count();
        }
    }
    return 0;
}
