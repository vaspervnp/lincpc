// cal.h - the calendar's file and its dates (calendar.cpp, calwatch.cpp; plan item 205)
//
// ~/.calendar is text, a line for each entry, in the order of their dates:
//
//      2026-12-24 18:30 w 15 Dentist
//
// the date it begins, the time (--:-- : the whole day), how it comes again (- once, d every day, w week,
// m month, y year), so many minutes before it is told (- not at all), what it is. A line that begins with #
// is left as it is. An entry of the whole day is told at 9 o'clock of its day, less those minutes.
// The birthdays of the user's contacts (people.h) are entries too: rep 'b', in 1980, told on the day.
#ifndef DESK_CAL_H
#define DESK_CAL_H
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include "util.h"
#include "people.h"

enum { CA_TEXT = 34, CA_ALL = 1440, CA_NINE = 540, CA_NONE = -1 };

struct CalItem {
    int day;                            // the days since 1-1-1980 (a Tuesday)
    int min;                            // the minute of the day, CA_ALL: all of it
    int warn;                           // minutes before, CA_NONE: it is not told
    char rep;                           // '-', 'd', 'w', 'm', 'y'; 'b' a birthday
    char text[CA_TEXT];
    int born;                           // the year of a birthday, 0: not known
};

int ca_y, ca_m, ca_d;                   // a date (ca_date fills them in)

int ca_leap(int y)                      // (1980 to 2079: every fourth)
{
    return (y & 3) == 0;
}

int ca_days(int y, int m)               // the days of a month
{
    return m == 2 ? 28 + ca_leap(y) : m == 4 || m == 6 || m == 9 || m == 11 ? 30 : 31;
}

int ca_day(int y, int m, int d)         // a date as a day's number
{
    int n = (y - 1980) * 365 + (y - 1977 >> 2) + d - 1;
    for (int k = 1; k < m; k++)
        n += ca_days(y, k);
    return n;
}

void ca_date(int n)                     // and back
{
    int k;
    for (ca_y = 1980; n >= (k = 365 + ca_leap(ca_y)); ca_y++)
        n -= k;
    for (ca_m = 1; n >= (k = ca_days(ca_y, ca_m)); ca_m++)
        n -= k;
    ca_d = n + 1;
}

int ca_week(int n)                      // the day of the week, 0: Monday
{
    return (n + 1) % 7;
}

int ca_on(const struct CalItem *e, int n)       // does it fall on day n (the date of n in ca_y, ca_m, ca_d)?
{
    if (n < e->day)
        return 0;
    if (n == e->day)
        return 1;
    if (e->rep == 'd')
        return 1;
    if (e->rep == 'w')
        return (n - e->day) % 7 == 0;
    if (e->rep != 'm' && e->rep != 'y' && e->rep != 'b')
        return 0;
    int y = ca_y, m = ca_m, d = ca_d, yes;      // (the 31st, in a month without one: its last day)
    ca_date(e->day);
    yes = e->rep == 'm' || ca_m == m;
    if (yes)
        yes = d == ca_d || (d == ca_days(y, m) && ca_d > d);
    ca_y = y;
    ca_m = m;
    ca_d = d;
    return yes;
}

int ca_digits(const char *s, int n)     // n digits as a number, -1: they are none
{
    int v = 0;
    while (n--) {
        if (*s < '0' || *s > '9')
            return -1;
        v = v * 10 + *s++ - '0';
    }
    return v;
}

int ca_time(const char *s)              // "18:30" or "8:30": the minute of the day; -1: no time
{
    int n = s[1] == ':' ? 1 : 2, h = ca_digits(s, n), m;
    if (h < 0 || h > 23 || s[n] != ':' || (m = ca_digits(s + n + 1, 2)) < 0 || m > 59)
        return -1;
    return h * 60 + m;
}

int ca_line(char *s, struct CalItem *e) // a line of the file: 1, or 0: it is no entry
{
    int y = ca_digits(s, 4), m = ca_digits(s + 5, 2), d = ca_digits(s + 8, 2);
    if (strlen(s) < 21 || y < 1980 || y > 2068 || m < 1 || m > 12 || d < 1 || d > ca_days(y, m) || s[10] != ' ' || s[16] != ' ' || s[18] != ' ')
        return 0;
    e->day = ca_day(y, m, d);
    e->min = s[11] == '-' ? CA_ALL : ca_time(s + 11);
    if (e->min < 0)
        return 0;
    e->rep = s[17];
    e->warn = s[19] == '-' ? CA_NONE : atoi(s + 19);
    s = strchr(s + 19, ' ');
    if (!s)
        return 0;
    int n = strlen(++s);
    if (n > CA_TEXT - 1)
        n = CA_TEXT - 1;
    memcpy(e->text, s, n);
    e->text[n] = 0;
    return 1;
}

void ca_two(char *t, int v)
{
    t[0] = '0' + v / 10;
    t[1] = '0' + v % 10;
}

void ca_path(char *p)                   // the user's calendar
{
    u_home(p);
    if (strcmp(p, "/"))
        strcat(p, "/");
    strcat(p, ".calendar");
}

void ca_people(char *p)                 // and the contacts
{
    ca_path(p);
    strcpy(p + strlen(p) - 9, ".contacts");
}

int ca_birth(const char *line, struct CalItem *e)       // the birthday in a contact's line: 1, or 0: there is none
{
    char b[12];
    int m, d = pe_born(pe_part(line, PE_BORN, b, sizeof b), &e->born, &m);
    if (!d || d > ca_days(1980, m))
        return 0;
    e->day = ca_day(1980, m, d);
    e->min = CA_ALL;
    e->warn = 0;
    e->rep = 'b';
    pe_part(line, PE_NAME, e->text, CA_TEXT - 6);       // (room for the years)
    return 1;
}

void ca_years(struct CalItem *e, int y) // how old in year y, behind the name
{
    if (!e->born || y <= e->born)
        return;
    strcat(e->text, ", ");
    u_num(e->text, y - e->born);
}
#endif
