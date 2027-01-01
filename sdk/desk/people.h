// people.h - the user's contacts, as Contacts (contacts.cpp), Mail (mailwin.cpp), mail (sdk/examples/mail.cpp) and the
// calendar (calendar.cpp, calwatch.cpp) read them (plan item 236)
//
// ~/.contacts is text, a line for each person, its parts with a TAB between them, those at the end left out if empty:
//
//      Maria Papa <TAB> maria@example.org <TAB> 210 555 0101 <TAB> 1980-05-17 <TAB> a note
//
// The birthday is 05-17 when the year is not known. A line that begins with # is left as it is.
#ifndef DESK_PEOPLE_H
#define DESK_PEOPLE_H
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

enum { PE_NAME, PE_MAIL, PE_PHONE, PE_BORN, PE_NOTE, PE_PARTS, PE_LINE = 200 };

int pe_fd = -1, pe_at, pe_n;            // the file being read
char pe_buf[128];

int pe_open(const char *path)
{
    pe_at = pe_n = 0;
    pe_fd = open(path, O_RDONLY, 0);
    return pe_fd;
}

int pe_get()                            // its next byte, -1 at the end: and it is closed
{
    if (pe_at == pe_n) {
        pe_at = 0;
        pe_n = pe_fd < 0 ? 0 : read(pe_fd, pe_buf, sizeof pe_buf);
        if (pe_n <= 0) {
            pe_n = 0;
            if (pe_fd >= 0)
                close(pe_fd);
            pe_fd = -1;
            return -1;
        }
    }
    return pe_buf[pe_at++] & 255;
}

int pe_line(char *to)                   // the next person's line (PE_LINE bytes at most): 0 at the end
{
    int k = 0, c;
    do {
        c = pe_get();
        if (c >= 0 && c != '\n') {
            if (k < PE_LINE - 1 && (c >= 32 || c == '\t'))
                to[k++] = c;
            continue;
        }
        to[k] = 0;
        if (k && to[0] != '#')
            return 1;
        k = 0;
    } while (c >= 0);
    return 0;
}

const char *pe_part(const char *line, int k, char *to, int size)       // part k of a line
{
    int n = 0;
    while (k && *line)
        if (*line++ == '\t')
            k--;
    if (!k)
        while (*line && *line != '\t' && n < size - 1)
            to[n++] = *line++;
    while (n && *line && *line != '\t' && (*line & 0xC0) == 0x80 && (to[n - 1] & 0x80)) // (not a part of a letter)
        if ((to[--n] & 0xC0) == 0xC0)
            break;
    to[n] = 0;
    return to;
}

int pe_low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int pe_starts(const char *s, const char *what)  // does a word of s begin with that?
{
    for (;;) {
        int i = 0;
        while (what[i] && pe_low(s[i]) == pe_low(what[i]))
            i++;
        if (!what[i])
            return 1;
        while (*s && *s != ' ')
            s++;
        if (!*s++)
            return 0;
    }
}

// the address of the nth person (0: the first) who has one and whose name has a word that begins with `what`, or whose
// address begins with it
int pe_mail(const char *path, const char *what, int nth, char *to, int size)
{
    char line[PE_LINE], t[64];
    int got = 0;
    if (pe_open(path) < 0)
        return 0;
    while (pe_line(line))
        if (!got && pe_part(line, PE_MAIL, t, sizeof t)[0]
            && (pe_starts(t, what) || pe_starts(pe_part(line, PE_NAME, t, sizeof t), what)) && !nth--) {
            pe_part(line, PE_MAIL, to, size);
            got = 1;
        }
    return got;
}

// TAB after a part of a name in a line of addresses with commas between them: the address in its place, with TAB again
// that of the next person. t has *len bytes and room for max, the cursor is at *cur, the addresses begin at `from`.
char pe_what[32];
int pe_nth, pe_put = -1, pe_len;        // the last one: where it was put, how long it is

int pe_tab(const char *path, char *t, int *len, int *cur, int from, int max)
{
    char a[64];
    int at = *cur, n;
    if (pe_put >= from && at == pe_put + pe_len) {      // (once more)
        at = pe_put;
        pe_nth++;
    } else {
        while (at > from && t[at - 1] != ',')
            at--;
        while (at < *cur && t[at] == ' ')
            at++;
        n = *cur - at;
        if (n < 1 || n > 31)
            return 0;
        memcpy(pe_what, t + at, n);
        pe_what[n] = 0;
        pe_nth = 0;
    }
    if (!pe_mail(path, pe_what, pe_nth, a, sizeof a)) {
        if (!pe_nth)
            return 0;
        pe_nth = 0;                     // (after the last the first again)
        if (!pe_mail(path, pe_what, 0, a, sizeof a))
            return 0;
    }
    n = strlen(a);
    if (*len - (*cur - at) + n > max)
        return 0;
    memmove(t + at + n, t + *cur, *len - *cur + 1);
    memcpy(t + at, a, n);
    *len += n - (*cur - at);
    *cur = at + n;
    pe_put = at;
    pe_len = n;
    return 1;
}

int pe_born(const char *s, int *y, int *m)      // "1980-05-17" or "05-17": the day of the month, 0: neither; *y 0: not known
{
    int v[3], k = 0;
    for (;;) {
        v[k] = 0;
        if (*s < '0' || *s > '9')
            return 0;
        while (*s >= '0' && *s <= '9')
            v[k] = v[k] * 10 + *s++ - '0';
        if (++k == 3 || *s != '-')
            break;
        s++;
    }
    if (*s || k < 2 || v[k - 2] < 1 || v[k - 2] > 12 || v[k - 1] < 1 || v[k - 1] > 31)
        return 0;
    *y = k == 3 ? v[0] : 0;
    *m = v[k - 2];
    return v[k - 1];
}
#endif
