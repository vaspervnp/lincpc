// ztext.h - a story's texts, its words and its objects (sdk/story/story.cpp)
const char g_a2[27] = " \n0123456789.,!?_#'\"/\\-:()";       // the third alphabet (the first two are the letters)
// ZSCII 155-223: what stands for each where the console has no such letter
#pragma behind outc g_more
const char g_more[] = "ae\0oe\0ue\0Ae\0Oe\0Ue\0ss\0>>\0<<\0e\0i\0y\0E\0I\0a\0e\0i\0o\0u\0y\0A\0E\0I\0O\0U\0Y\0a\0e\0i\0o\0u\0A\0E\0I\0O\0U\0"
                      "a\0e\0i\0o\0u\0A\0E\0I\0O\0U\0a\0A\0o\0O\0a\0n\0o\0A\0N\0O\0ae\0AE\0c\0C\0th\0th\0Th\0Th\0L\0oe\0OE\0!\0?\0";
int s_screen = 1, s_nmem;               // the output streams: the screen; how many tables are written to, one in the other
u16 s_table[16], s_count[16];

void to_screen(int c)
{
    if (!s_screen)
        return;
    if (win)
        uout(c);
    else
        lout(c);
}

void log_out(int c)                     // the transcript
{
    char t[2];
    t[0] = c == 13 ? '\n' : c;
    if (g_log >= 0 && !win)
        write(g_log, t, 1);
}

void outc(int c)                        // a character of the story's (ZSCII)
{
    if (s_nmem) {                       // into a table, and nowhere else
        int k = s_nmem - 1;
        wb_(s_table[k] + 2 + s_count[k], c);
        s_count[k]++;
        return;
    }
    if (c == 13 || c >= 32 && c < 127) {
        to_screen(c);
        log_out(c);
    } else if (c >= 155 && c <= 223) {
        const char *p = g_more;
        for (c -= 155; c; c--)
            p += strlen(p) + 1;
        for (; *p; p++) {
            to_screen(*p);
            log_out(*p);
        }
    } else if (c == 9 || c == 11)
        to_screen(' ');
}

void out_unicode(u16 c)
{
    if (c < 127)
        outc(c == 10 ? 13 : c);
    else if (c >= 0x391 && c <= 0x3CE && !s_nmem && !win && s_screen)
        lutf(c);
    else
        outc('?');
}

void out_text(const char *s)
{
    for (; *s; s++)
        outc(*s == '\n' ? 13 : *s);
}

void out_num(int v)
{
    char t[8];
    itoa((s16)v, t);
    out_text(t);
}

u16 z_b;                                // where the text just written ended
int z_off;

int alphabet(int set, int c)            // letter c (6-31) of an alphabet
{
    if (h_alph)
        return rb(h_alph + set * 26 + c - 6);
    return set == 0 ? 'a' + c - 6 : set == 1 ? 'A' + c - 6 : g_a2[c - 6];
}

void ztext(u16 b, int off, int deep)    // the text there
{
    int w, set = 0, part = 0, code = 0, abbr = 0, c;
    do {
        char *p = blk(b);               // (an abbreviation may have sent the block away)
        w = (p[off] & 255) << 8;
        if (++off > 255) {              // (at an odd address a word can lie in two of them)
            off = 0;
            p = blk(++b);
        }
        w |= p[off] & 255;
        if (++off > 255) {
            off = 0;
            b++;
        }
        for (int s = 10; s >= 0; s -= 5) {
            c = w >> s & 31;
            if (part == 1) {
                code = c << 5;
                part = 2;
            } else if (part == 2) {
                outc(code | c);
                part = 0;
            } else if (abbr) {
                u16 at = rw(h_abbr + (((abbr - 1) << 5) + c) * 2);      // (in words)
                abbr = 0;
                if (!deep)
                    ztext(at >> 7, (at & 127) << 1, 1);
            } else if (c > 5) {
                if (set == 2 && c == 6)
                    part = 1;
                else {
                    c = set == 2 && c == 7 ? 13 : alphabet(set, c);
                    outc(c);
                }
                set = 0;
            } else if (c == 0)
                outc(' '), set = 0;
            else if (c < 4)
                abbr = c, set = 0;
            else
                set = c - 3;
        }
    } while (!(w & 0x8000) && !g_over);
    z_b = b;
    z_off = off;
}

void ztext_here()                       // the text that follows in the program, and past it
{
    ztext(zpcb, pc_low(), 0);
    setpc(z_b, z_off);
}

// ---- words ---------------------------------------------------------------------------------------
void encode(const char *s, int len, char *to)           // as the dictionary has it: 4 bytes, 6 from version 4 on
{
    int z[12], k = 0, max = g_ver < 4 ? 6 : 9;
    for (int i = 0; i < len && k < max; i++) {
        int c = s[i] & 255, set = -1, at = 0;
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if (!h_alph && c >= 'a' && c <= 'z')
            set = 0, at = c - 'a' + 6;
        else
            for (int q = 0; q < 3 && set < 0; q++)
                for (int j = q == 2 ? 8 : 6; j < 32; j++)
                    if (alphabet(q, j) == c) {
                        set = q;
                        at = j;
                        break;
                    }
        if (set > 0 && k < max)
            z[k++] = 3 + set;
        if (set >= 0) {
            if (k < max)
                z[k++] = at;
        } else {
            z[k++] = 5;
            if (k < max) z[k++] = 6;
            if (k < max) z[k++] = c >> 5;
            if (k < max) z[k++] = c & 31;
        }
    }
    while (k < max)
        z[k++] = 5;
    for (k = 0; k < max; k += 3) {
        int w = z[k] << 10 | z[k + 1] << 5 | z[k + 2];
        *to++ = w >> 8 | (k + 3 == max ? 128 : 0);
        *to++ = w;
    }
}

u16 find_word(u16 dict, const char *s, int len)         // its address in the dictionary, 0: it is not there
{
    char z[6], e[6];
    int size = g_ver < 4 ? 4 : 6, each, count, lo, hi, c;
    u16 at = dict + rb(dict) + 1;
    encode(s, len, z);
    each = rb(at);
    count = (s16)rw(at + 1);
    at += 3;
    lo = 0;
    hi = (count < 0 ? -count : count) - 1;
    while (lo <= hi) {
        int k = count < 0 ? lo : (lo + hi) >> 1;        // (a count less than 0: its words are in no order)
        u16 w = at + (u16)k * each;
        for (int i = 0; i < size; i++)
            e[i] = rb(w + i);
        c = memcmp(z, e, size);
        if (!c)
            return w;
        if (count < 0 || c > 0)
            lo = k + 1;
        else
            hi = k - 1;
    }
    return 0;
}

int is_sep(u16 dict, int c)             // one of the signs that are words by themselves
{
    for (int k = rb(dict); k > 0; k--)
        if (rb(dict + k) == c)
            return 1;
    return 0;
}

void tokenise(u16 text, u16 parse, u16 dict, int only_known)
{
    char s[130];
    int len = 0, first = g_ver < 5 ? 1 : 2, i = 0, got = 0, max = rb(parse), c;
    if (!dict)
        dict = h_dict;
    if (g_ver < 5)
        while (len < 128 && (c = rb(text + 1 + len)))
            s[len++] = c;
    else
        for (len = 0; len < rb(text + 1) && len < 128; len++)
            s[len] = rb(text + 2 + len);
    while (i < len && got < max) {
        int from = i;
        u16 w, p = parse + 2 + got * 4;
        if (s[i] == ' ') {
            i++;
            continue;
        }
        if (is_sep(dict, s[i] & 255))
            i++;
        else
            while (i < len && s[i] != ' ' && !is_sep(dict, s[i] & 255))
                i++;
        w = find_word(dict, s + from, i - from);
        if (w || !only_known)
            ww(p, w);
        wb_(p + 2, i - from);
        wb_(p + 3, from + first);
        got++;
    }
    wb_(parse + 1, got);
}

// ---- objects: a tree, with flags and properties ---------------------------------------------------
u16 o_at(u16 o) { return g_ver < 4 ? h_obj + 62 + (o - 1) * 9 : h_obj + 126 + (o - 1) * 14; }

u16 kin(u16 o, int which)               // 0 its parent, 1 the next in there, 2 the first in it
{
    if (!o)
        return 0;
    return g_ver < 4 ? rb(o_at(o) + 4 + which) : rw(o_at(o) + 6 + which * 2);
}

void set_kin(u16 o, int which, u16 v)
{
    if (!o)
        return;
    if (g_ver < 4)
        wb_(o_at(o) + 4 + which, v);
    else
        ww(o_at(o) + 6 + which * 2, v);
}

void take_out(u16 o)                    // of what it is in
{
    u16 p = kin(o, 0), k, s;
    if (!p)
        return;
    k = kin(p, 2);
    if (k == o)
        set_kin(p, 2, kin(o, 1));
    else {
        while (k && (s = kin(k, 1)) != o)
            k = s;
        set_kin(k, 1, kin(o, 1));
    }
    set_kin(o, 0, 0);
    set_kin(o, 1, 0);
}

void put_into(u16 o, u16 d)
{
    take_out(o);
    set_kin(o, 0, d);
    set_kin(o, 1, kin(d, 2));
    set_kin(d, 2, o);
}

int attr(u16 o, int k, int how)         // flag k: 0 asked, 1 set, 2 cleared
{
    if (!o)
        return 0;
    u16 at = o_at(o) + (k >> 3);
    int v = rb(at), m = 128 >> (k & 7);
    if (how)
        wb_(at, how == 1 ? v | m : v & ~m);
    return (v & m) != 0;
}

u16 props(u16 o) { return rw(o_at(o) + (g_ver < 4 ? 7 : 12)); }

int p_num, p_len;                       // the property that prop_at read

u16 prop_at(u16 at)                     // the property there: where its bytes are, 0: there is none
{
    int v = rb(at);
    if (!v) {
        p_num = 0;
        return 0;
    }
    if (g_ver < 4) {
        p_num = v & 31;
        p_len = (v >> 5) + 1;
        return at + 1;
    }
    p_num = v & 63;
    if (v & 128) {
        p_len = rb(at + 1) & 63;
        if (!p_len)
            p_len = 64;
        return at + 2;
    }
    p_len = v & 64 ? 2 : 1;
    return at + 1;
}

u16 first_prop(u16 o)
{
    u16 at = props(o);
    return at + rb(at) * 2 + 1;
}

u16 find_prop(u16 o, int num)           // 0: it has none
{
    u16 at, d;
    if (!o)
        return 0;
    at = first_prop(o);
    while ((d = prop_at(at)) && p_num >= num) {
        if (p_num == num)
            return d;
        at = d + p_len;
    }
    return 0;
}

int prop_len(u16 d)                     // of the property whose bytes are there
{
    int v;
    if (!d)
        return 0;
    v = rb(d - 1);
    if (g_ver < 4)
        return (v >> 5) + 1;
    if (v & 128)
        return v & 63 ? v & 63 : 64;
    return v & 64 ? 2 : 1;
}

void name_of(u16 o)
{
    u16 at;
    if (!o)
        return;
    at = props(o);
    if (!rb(at))
        return;
    at++;
    ztext(at >> 8, at & 255, 0);
}

void status_line()                      // version 3: where one is, and the score or the time
{
    int a1, a2, keep = win, k, st = style;
    char t[30];
    if (plain || g_ver != 3)
        return;
    wflush();
    win = 1;
    style = 1;
    blank_top(0, 1);
    memset(ub, ' ' | 128, cols);
    k = cy;
    int kx = cx;
    cy = 0;
    cx = 1;
    name_of(getv(16));
    a1 = (s16)getv(17);
    a2 = (s16)getv(18);
    if (rb(1) & 2) {
        strcpy(t, "Time: ");
        itoa(a1 % 12 ? a1 % 12 : 12, t + strlen(t));
        strcat(t, a2 < 10 ? ":0" : ":");
        itoa(a2, t + strlen(t));
        strcat(t, a1 < 12 ? " am" : " pm");
    } else {
        strcpy(t, "Score: ");
        itoa(a1, t + strlen(t));
        strcat(t, cols < 60 ? "/" : "   Moves: ");
        itoa(a2, t + strlen(t));
    }
    cx = cols - strlen(t) - 2;
    for (char *p = t; *p; p++)
        uout(*p);
    cy = k;
    cx = kx;
    win = keep;
    style = st;
}
