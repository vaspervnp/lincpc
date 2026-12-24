// slide.h - where the slides of a Markdown file begin, and its colours (slides.cpp, present.cpp;
// plan item 204)
//
// A line "# Title" begins a slide, and so does a line of --- (one right before a # is the same slide).
// Colours: a comment in the file, <!-- colours 1 26 24 20 -->: paper, text, titles, the rest; numbers
// as INK has them. Lines of ``` hold text as it is: nothing in them begins a slide.
#ifndef DESK_SLIDE_H
#define DESK_SLIDE_H
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>

enum { SL_MAX = 96, SL_BUF = 512 };
#define SL_TMP "/tmp/.slides"           // "12 /home/me/talk.md": slides -t begins there

long sl_at[SL_MAX + 1];                 // where each begins; the last one's end
int sl_n;                               // so many
char sl_ink[4];                         // its colours
int sl_inkat = -1, sl_inklen;           // where the comment is in the file (-1: none), and how long the line
#ifndef sl_b
char sl_b[SL_BUF];
#endif
char sl_line[80];                       // the beginning of a line

const char sl_ink0[4] = {1, 26, 24, 20};

void sl_found(int k, const char *s);    // slide k has the title s (the program's own)

void sl_colours(const char *p)          // the numbers after "colours"
{
    for (int k = 0; k < 4; k++) {
        while (*p == ' ')
            p++;
        if (*p < '0' || *p > '9')
            return;
        int v = atoi(p);
        sl_ink[k] = v > 26 ? 26 : v;
        while (*p >= '0' && *p <= '9')
            p++;
    }
}

int sl_rule(const char *s)              // ---, *** or ___, alone on its line
{
    int n = 0;
    for (const char *p = s; *p; p++)
        if (*p == s[0])
            n++;
        else if (*p != ' ')
            return 0;
    return n > 2 && (s[0] == '-' || s[0] == '*' || s[0] == '_');
}

int sl_read(const char *path)           // 0, or -1: it cannot be read
{
    int fd = open(path, O_RDONLY, 0), n, k = 0, code = 0, empty = 1;
    long at = 0, line = 0;
    sl_n = 0;
    sl_inkat = -1;
    memcpy(sl_ink, sl_ink0, 4);
    if (fd < 0)
        return -1;
    sl_at[0] = 0;
    sl_line[0] = 0;
    do {
        n = read(fd, sl_b, SL_BUF);
        for (int i = 0; i < n || (n <= 0 && i == 0); i++) {
            int c = n > 0 ? sl_b[i] : '\n';     // (the end of the file ends its last line)
            if (c != '\n') {
                if (k < 79 && c != '\r')
                    sl_line[k++] = c;
                continue;
            }
            sl_line[k] = 0;
            char *s = sl_line;
            long next = at + i + 1;
            if (!memcmp(s, "```", 3)) {
                code = !code;
                if (!sl_n)
                    sl_n = 1;
                empty = 0;
            } else if (code)
                ;
            else if (!memcmp(s, "<!-- colours", 12)) {
                sl_colours(s + 12);
                if (sl_inkat < 0) {
                    sl_inkat = (int)line;
                    sl_inklen = (int)(next - line);
                }
            } else if (s[0] == '#' && s[1] == ' ' && (empty && sl_n || sl_n < SL_MAX)) {
                if (!sl_n || !empty) {
                    sl_at[sl_n] = sl_n ? line : 0;
                    sl_n++;
                }
                sl_found(sl_n - 1, s + 2);
                empty = 0;
            } else if (sl_rule(s)) {
                if (!empty && sl_n < SL_MAX) {
                    sl_at[sl_n++] = next;
                    sl_found(sl_n - 1, "");
                    empty = 1;
                }
            } else if (s[0] && !(s[0] == '<' && s[1] == '!')) {
                if (!sl_n)              // (text before any title: a slide as well)
                    sl_n = 1;
                if (empty)
                    sl_found(sl_n - 1, s);
                empty = 0;
            }
            k = 0;
            line = next;
        }
        if (n > 0)
            at += n;
    } while (n > 0);
    close(fd);
    if (sl_n > 1 && empty)              // (--- at the very end)
        sl_n--;
    sl_at[sl_n] = at;
    return 0;
}
#endif
