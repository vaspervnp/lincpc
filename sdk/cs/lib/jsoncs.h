/* jsoncs.h - the C side of System.Text.Json (System.Text.Json.cs): it goes over JSON text a character
   at a time, which in C# would take ten times as long. A place in the text is its index. */
#include <string.h>
#pragma speed json_space json_string json_check json_close json_over json_is json_char json_esc json_quote

char *json_bad;                         /* where the text is wrong, after a json_check that gave -1 */
char *json_at;                          /* where a loop is (a global costs half the time of a local) */

char *json_space(char *p)
{
    while (*p == ' ' || *p == 10 || *p == 13 || *p == 9)
        p++;
    return p;
}

int json_ws(char *s, int at)            /* from at on: the first character that is no white space */
{
    return (int)(json_space(s + at) - s);
}

char json_hexd(char c)                  /* a hexadecimal digit: its value, or 255 */
{
    if (c >= '0' && c <= '9')
        return c - '0';
    c |= 0x20;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : 255;
}

/* the text at p, behind the opening quote of a string, looked at: behind the closing one, or 0 */
char *json_string(char *p)
{
    char c;
    unsigned n;
    char *q = memchr(p, '"', 0x7FFF);
    if (q) {                            /* nearly always: no \ and no control character in it, and so good */
        n = (unsigned)(q - p);
        if (memrun(p, n, ' ', 255) == n && !memchr(p, '\\', n))
            return q + 1;
    }
    while ((c = *p) != '"') {
        if (c < ' ') {
            json_bad = p;
            return 0;
        }
        p++;
        if (c == '\\') {
            c = *p;
            if (c == 'u') {
                for (n = 0; n < 4; n++)
                    if (json_hexd(*++p) == 255) {
                        json_bad = p;
                        return 0;
                    }
            } else if (!c || !strchr("\"\\/bfnrt", c)) {
                json_bad = p;
                return 0;
            }
            p++;
        }
    }
    return p + 1;
}

char *json_name(char *p)                /* "name" : of an object's member, white space and all; behind it, or 0 */
{
    p = json_space(p);
    if (*p != '"') {
        json_bad = p;
        return 0;
    }
    p = json_string(p + 1);
    if (!p)
        return 0;
    p = json_space(p);
    if (*p != ':') {
        json_bad = p;
        return 0;
    }
    return p + 1;
}

char *json_digits(char *p)              /* one digit or more */
{
    char *q = p;
    while (*p >= '0' && *p <= '9')
        p++;
    if (p == q) {
        json_bad = p;
        return 0;
    }
    return p;
}

char *json_number(char *p)              /* a number: behind it, or 0 */
{
    if (*p == '-')
        p++;
    if (*p == '0')
        p++;
    else if (!(p = json_digits(p)))
        return 0;
    if (*p == '.' && !(p = json_digits(p + 1)))
        return 0;
    if ((*p | 0x20) == 'e') {
        p++;
        if (*p == '+' || *p == '-')
            p++;
        return json_digits(p);
    }
    return p;
}

/* The value at `at` looked at to its last character: the place behind it, or -1 (json_bad says where
   it went wrong). Objects and arrays may lie 64 deep, as in .NET. */
int json_check(char *s, int at)
{
    char open[64];
    char depth = 0;
    char c;
    char *p = s + at;
    while (1) {
        p = json_space(p);
        c = *p;
        if (c == '{' || c == '[') {
            json_bad = p;
            p = json_space(p + 1);
            c += 2;                     /* the bracket that closes it */
            if (*p == c)
                p++;
            else {
                if (depth == 64)
                    return -1;
                open[depth++] = c;
                if (c == '}' && !(p = json_name(p)))
                    return -1;
                continue;
            }
        } else if (c == '"')
            p = json_string(p + 1);
        else if (c == '-' || (c >= '0' && c <= '9'))
            p = json_number(p);
        else if (!memcmp(p, "true", 4) || !memcmp(p, "null", 4))
            p += 4;
        else if (!memcmp(p, "false", 5))
            p += 5;
        else {
            json_bad = p;
            return -1;
        }
        if (!p)
            return -1;
        while (1) {                     /* behind a value */
            if (!depth)
                return (int)(p - s);
            p = json_space(p);
            c = *p;
            if (c == open[depth - 1]) {
                p++;
                depth--;
            } else if (c == ',') {
                p++;
                if (open[depth - 1] == '}' && !(p = json_name(p)))
                    return -1;
                break;
            } else {
                json_bad = p;
                return -1;
            }
        }
    }
}

int json_kind(char *s, int at)          /* the JsonValueKind of the value at `at` */
{
    char c;
    if (at < 0)
        return 0;
    c = s[at];
    return c == '{' ? 1 : c == '[' ? 2 : c == '"' ? 3 : c == 't' ? 5 : c == 'f' ? 6 : c == 'n' ? 7 : 4;
}

int json_where(char *s)
{
    return (int)(json_bad - s);
}

/* ---- text that json_check has found good ---- */

char *json_close(char *p)               /* p: behind the opening quote -> at the closing one */
{
    char *q;
    char odd;
    while (1) {
        p = memchr(p, '"', 0x7FFF);
        odd = 0;
        for (q = p - 1; *q == '\\'; q--)        /* (a quote with \ in front belongs to the text; \\ is a \) */
            odd ^= 1;
        if (!odd)
            return p;
        p++;
    }
}

char json_deep;

char *json_over(char *p)                /* over the value at p */
{
    char c = *p;
    if (c == '"')
        return json_close(p + 1) + 1;
    json_at = p + 1;
    if (c != '{' && c != '[') {         /* a number, true, false, null */
        while ((c = *json_at) > ' ' && c != ',' && c != '}' && c != ']')
            json_at++;
        return json_at;
    }
    json_deep = 1;
    while (1) {
        c = *json_at++;
        if (c == '"')
            json_at = json_close(json_at) + 1;
        else if (c >= '[' && (c < 'a' || c > 'z')) {    /* [ ] { }: outside of strings nothing else is left */
            if (!(c & 4))
                json_deep++;
            else if (!--json_deep)
                return json_at;
        }
    }
}

int json_end(char *s, int at)
{
    return (int)(json_over(s + at) - s);
}

/* The next element of an array, the next member of an object: at is the opening bracket or the place
   behind the element before. Where it begins (a member: its name), or -1 behind the last one. */
int json_next(char *s, int at)
{
    char *p = json_space(s + at);
    if (*p == '[' || *p == '{' || *p == ',')
        p = json_space(p + 1);
    return *p == ']' || *p == '}' ? -1 : (int)(p - s);
}

int json_value(char *s, int at)         /* at: a member's name -> where its value begins */
{
    char *p = json_space(json_close(s + at + 1) + 1);
    return (int)(json_space(p + 1) - s);
}

char json_char()                        /* the next character of a string's text at json_at */
{
    char c = *json_at++;
    char n;
    unsigned v;
    if (c != '\\')
        return c;
    c = *json_at++;
    if (c == 'n')
        return 10;
    if (c == 't')
        return 9;
    if (c == 'r')
        return 13;
    if (c == 'b')
        return 8;
    if (c == 'f')
        return 12;
    if (c != 'u')
        return c;
    v = 0;
    for (n = 0; n < 4; n++)
        v = v << 4 | json_hexd(*json_at++);
    if ((v & 0xFC00) == 0xD800 && json_at[0] == '\\' && json_at[1] == 'u')
        json_at += 6;                   /* (a character in two halves) */
    return v && v < 256 ? (char)v : '?';
}

char json_low(char c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* the string at `at` (its opening quote) has the text name? any: capital letters count as small ones */
int json_is(char *s, int at, char *name, char any)
{
    char c;
    unsigned n = strlen(name);
    json_at = s + at + 1;
    if (json_at[n] == '"' && !memcmp(json_at, name, n))
        return 1;
    while (*json_at != '"') {
        c = json_char();
        if (c != *name && (!any || json_low(c) != json_low(*name)))
            return 0;
        if (!*name++)
            return 0;
    }
    return !*name;
}

int json_find(char *s, int at, char *name, char any)    /* at: an object -> where its member `name` has its value, or -1 */
{
    while ((at = json_next(s, at)) >= 0) {
        if (json_is(s, at, name, any))
            return json_value(s, at);
        at = json_end(s, json_value(s, at));
    }
    return -1;
}

char *json_text(char *s, int at)        /* the string at `at` as a string of the program */
{
    char *end = json_close(s + at + 1);
    char *r;
    unsigned n = (unsigned)(end - s) - at - 1;
    s += at + 1;
    if (!memchr(s, '\\', n)) {
        r = cs_newstr(n);
        memcpy(r, s, n);
        return r;
    }
    json_at = s;
    for (n = 0; json_at != end; n++)
        json_char();
    r = cs_newstr(n);
    json_at = s;
    for (n = 0; json_at != end; n++)
        r[n] = json_char();
    return r;
}

/* how a character is written in a JSON string: 0 as it is, 1 as \u00XX, else the letter behind the \
   (.NET's own choice of what is written how) */
char json_esc(char c)
{
    if (c >= 'a' && c < 127)
        return 0;
    if (c < ' ')
        return c == 10 ? 'n' : c == 13 ? 'r' : c == 9 ? 't' : c == 8 ? 'b' : c == 12 ? 'f' : 1;
    if (c == '\\')
        return c;
    return c > 126 || c == '"' || c == '&' || c == '\'' || c == '+' || c == '<' || c == '>' || c == '`';
}

char *json_quote(char *s)               /* the text s as a JSON string, quotes and all */
{
    char *p;
    char *r, *q;
    char e;
    unsigned n = 2;
    for (p = s; *p; p++) {
        n++;
        if (*p < 'a' || *p > 'z') {
            e = json_esc(*p);
            if (e)
                n += e == 1 ? 5 : 1;
        }
    }
    q = r = cs_newstr(n);
    *q++ = '"';
    if (n == (unsigned)(p - s) + 2) {   /* nothing in it is written another way */
        memcpy(q, s, n - 2);
        q[n - 2] = '"';
        return r;
    }
    for (p = s; *p; p++) {
        e = json_esc(*p);
        if (!e)
            *q++ = *p;
        else {
            *q++ = '\\';
            if (e != 1)
                *q++ = e;
            else {
                *q++ = 'u';
                *q++ = '0';
                *q++ = '0';
                *q++ = "0123456789ABCDEF"[*p >> 4];
                *q++ = "0123456789ABCDEF"[*p & 15];
            }
        }
    }
    *q = '"';
    return r;
}
