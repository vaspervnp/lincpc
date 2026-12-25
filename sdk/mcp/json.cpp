// json.cpp - JSON read where it lies: no tree is built of it, a member is looked for when it is wanted

enum { JS_DEEP = 32 };

static char *js_ws(char *p)
{
    while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')
        p++;
    return p;
}

static char *js_quoted(char *p)         // behind the string at p, or 0
{
    if (*p != '"')
        return 0;
    for (p++; *p != '"'; p++) {
        if (*p < 32)
            return 0;
        if (*p == '\\' && !*++p)
            return 0;
    }
    return p + 1;
}

static char *js_name(char *p)           // behind a member's name and its colon, or 0
{
    p = js_quoted(p);
    if (!p)
        return 0;
    p = js_ws(p);
    return *p == ':' ? p + 1 : 0;
}

static char *js_word(char *p)           // behind a number, true, false or null, or 0
{
    char *s = p;
    if (!memcmp(p, "true", 4) || !memcmp(p, "null", 4))
        return p + 4;
    if (!memcmp(p, "false", 5))
        return p + 5;
    while (*p >= '0' && *p <= '9' || *p == '-' || *p == '+' || *p == '.' || *p == 'e' || *p == 'E')
        p++;
    return p == s || s[0] != '-' && (s[0] < '0' || s[0] > '9') ? 0 : p;
}

char *js_skip(char *p)
{
    char end[JS_DEEP];                  // what closes each object and array that is open
    int d = 0;
    int value = 1;                      // a value has to come (0: what stands behind one)
    char e;
    for (;;) {
        p = js_ws(p);
        if (value) {
            if (*p == '{' || *p == '[') {
                e = *p == '{' ? '}' : ']';
                p = js_ws(p + 1);
                if (*p == e)
                    p++;
                else {
                    if (d == JS_DEEP)
                        return 0;
                    end[d++] = e;
                    if (e == '}') {
                        p = js_name(p);
                        if (!p)
                            return 0;
                    }
                    continue;
                }
            } else {
                p = *p == '"' ? js_quoted(p) : js_word(p);
                if (!p)
                    return 0;
            }
            if (!d)
                return p;
            value = 0;
        } else if (*p == ',') {
            p = js_ws(p + 1);
            if (end[d - 1] == '}') {
                p = js_name(p);
                if (!p)
                    return 0;
            }
            value = 1;
        } else if (*p == end[d - 1]) {
            p++;
            if (!--d)
                return p;
        } else
            return 0;
    }
}

char *js_find(char *p, const char *name)        // (the message was looked over: it is JSON)
{
    int n = strlen(name);
    char *q;
    if (!p || *p != '{')
        return 0;
    p = js_ws(p + 1);
    while (*p == '"') {
        q = js_ws(js_name(p));
        if (!memcmp(p + 1, name, n) && p[n + 1] == '"')
            return q;
        p = js_ws(js_skip(q));
        if (*p != ',')
            return 0;
        p = js_ws(p + 1);
    }
    return 0;
}

static int js_hex(char *p, u16 *u)      // four hexadecimal digits: 1, or 0
{
    int i, c;
    *u = 0;
    for (i = 0; i < 4; i++) {
        c = p[i] | 32;
        if (c >= '0' && c <= '9')
            c -= '0';
        else if (c >= 'a' && c <= 'f')
            c -= 'a' - 10;
        else
            return 0;
        *u = *u << 4 | c;
    }
    return 1;
}

int js_text(char *v, char *to, int n)   // (to may be v itself: the text is never longer than its JSON)
{
    int k = 0;
    u16 u;
    if (!v || *v != '"')
        return -1;
    for (v++; *v != '"'; v++) {
        u = *v;
        if (u == '\\') {
            u = *++v;
            if (u == 'n') u = 10;
            else if (u == 't') u = 9;
            else if (u == 'r') u = 13;
            else if (u == 'b') u = 8;
            else if (u == 'f') u = 12;
            else if (u == 'u') {
                if (!js_hex(v + 1, &u))
                    return -1;
                v += 4;
                if ((u & 0xF800) == 0xD800)     // (half a pair: what lies beyond 16 bits has no key here)
                    u = '?';
            }
            if (u >= 128) {
                if (k + 3 >= n)
                    break;
                if (u >= 0x800) {
                    to[k++] = 0xE0 | u >> 12;
                    to[k++] = 0x80 | u >> 6 & 63;
                } else
                    to[k++] = 0xC0 | u >> 6;
                u = 0x80 | u & 63;
            }
        }
        if (k + 1 >= n)
            break;
        to[k++] = u;
    }
    to[k] = 0;
    return k;
}

int js_int(char *v, int *n)
{
    int k = 0, neg = 0;
    if (!v)
        return 0;
    if (*v == '-') {
        neg = 1;
        v++;
    }
    if (*v < '0' || *v > '9')
        return 0;
    while (*v >= '0' && *v <= '9') {
        if (k > 999)
            return 0;
        k = k * 10 + *v++ - '0';
    }
    *n = neg ? -k : k;                  // (what is behind a point is dropped)
    return 1;
}
