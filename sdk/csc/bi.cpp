// bi.cpp - the part of .NET's library that csc knows: Console, Math, string,
// char, int, List, Dictionary, StringBuilder, Random, arrays, Environment;
// new; and interpolated strings.
//
// Each of them becomes a call of a function of the runtime (csrt.c, the
// functions whose names begin with rt_), which the program gets a copy of
// if it uses it.
#include "csc.h"

int af(const char *pat, int a, int b, int c, int d);
int anum(int v);
int c_string(const char *s, int n);
int tname(int n);
int new_temp();
extern int want_type;
extern int temp_string;
void need_int(E &e, const char *what);
int call_args(E *a);
int mname(int m, const char *what);
void type_error(int to, int from, const char *what);
extern int pending[];
extern int npending;
int setter_name(int m);
int elements_array(int type, int t);

static void val(E &e, int t, int type)
{
    e.t = t;
    e.type = type;
    e.lv = LV_NONE;
    e.cnst = 0;
}

static int args(E *a)                   // ( arguments ): how many
{
    need(P_LPAR, "(");
    return call_args(a);
}

static void no_args()
{
    need(P_LPAR, "(");
    need(P_RPAR, ")");
}

static void want(E &a, int type, const char *what0)     // an argument of this type
{
    char what[40];                      // (a copy: see csc.h, everypart)
    copyn(what, what0, 40);
    if (type == TY_INT && (a.type == TY_CHAR || a.type == TY_BYTE))
        return;
    if (a.type == TY_NULL && (type == TY_STRING || is_ref(type)))
        return;
    if (!assignable(type, a.type))
        type_error(type, a.type, what);
}

static int ru(const char *fn)           // the name of a function of the runtime, which the program then needs
{
    use_rt(fn);
    return astr(fn);
}

// ---- writing values: Console.Write ----
// rt_wi, rt_wc, rt_wb, rt_ws: the value goes out as it is, nothing is made
// for it. A string that was made only to be written is freed afterwards.
int write_text(E &e)
{
    int s;
    if (e.type == TY_INT || e.type == TY_BYTE)
        return af("@1(@2)", ru("rt_wi"), e.t, 0, 0);
    if (e.type == TY_CHAR)
        return af("@1(@2)", ru("rt_wc"), e.t, 0, 0);
    if (e.type == TY_BOOL)
        return af("@1(@2)", ru("rt_wb"), e.t, 0, 0);
    s = to_string(e);
    if (temp_string || e.lv == 30)
        return af("@1(@2, 1)", ru("rt_ws"), s, 0, 0);
    return af("@1(@2, 0)", ru("rt_ws"), s, 0, 0);
}

// A value with a format and an alignment ({x,5:D3}) as a string.
static int formatted(E &e, int align, int fmt)
{
    int s, len, digits = 0, i;
    char *f;
    if (fmt >= 0) {
        f = str_of(fmt, &len);
        for (i = 1; i < len; i++)
            digits = digits * 10 + f[i] - '0';
        if ((f[0] == 'D' || f[0] == 'd') && is_intlike(e.type))
            s = af("@1(@2, @3)", ru("rt_dpad"), e.t, anum(digits), 0);
        else if ((f[0] == 'X' || f[0] == 'x') && is_intlike(e.type))
            s = af("@1(@2, @3, @4)", ru("rt_hex"), e.t, anum(digits), anum(f[0] == 'X'));
        else if ((f[0] == 'N' || f[0] == 'n') && is_intlike(e.type) && digits == 0)
            s = af("@1(@2)", ru("rt_n0"), e.t, 0, 0);
        else
            unsupported("this format (only D, X and N0 are there)");
        temp_string = 1;
    } else
        s = to_string(e);
    if (align)
        s = af("@1(@2, @3, @4)", ru("rt_align"), s, anum(align), anum(temp_string || e.lv == 30));
    else if (e.lv == 30)
        temp_string = 1;
    if (align)
        temp_string = 1;
    return s;
}

// $"..." : as a string (to_write 0), or as what writes it (to_write 1: no string is made).
static int interp_text(int to_write)
{
    int acc = -1, s, len, align, fmt, accf = 0;
    char *p;
    E h;
    next();
    while (tk != T_IEND) {
        if (tk == T_STR) {
            p = str_of(tv, &len);
            s = c_string(p, len);
            next();
            if (to_write)
                s = af("@1(@2, 0)", ru("rt_ws"), s, 0, 0);
            temp_string = 0;
        } else if (tk == T_HOLE) {
            next();
            expression(h);
            align = 0;
            fmt = -1;
            if (tk == T_HALIGN) {
                align = tv;
                next();
            }
            if (tk == T_HFMT) {
                fmt = tv;
                next();
            }
            need(T_HEND, "}");
            if (to_write && !align && fmt < 0)
                s = write_text(h);
            else {
                s = formatted(h, align, fmt);
                if (to_write)
                    s = af("@1(@2, @3)", ru("rt_ws"), s, anum(temp_string), 0);
            }
        } else
            fail("a broken interpolated string");
        if (to_write)
            acc = acc < 0 ? s : afz("@1, @2", acc, s, 0, 0, acc);
        else if (acc < 0) {
            acc = s;
            accf = temp_string;
        } else {
            acc = afz("@1(@2, @3, @4)", ru("rt_cat"), acc, s, anum(accf + 2 * temp_string), acc);
            accf = 1;
        }
    }
    next();
    if (acc < 0)
        acc = to_write ? astr("0") : astr("(int)\"\"");
    temp_string = accf;
    return acc;
}

void interp(E &e)
{
    int t = interp_text(0);
    val(e, t, TY_STRING);
    if (temp_string)
        e.lv = 30;
}

// "{0} and {1,5}" with the arguments: the pieces, as a string or as writes.
static int composite(int fmtpos, E *a, int n, int to_write)
{
    int len, i, k, s, acc = -1, accf = 0, align, start, f;
    char *piece;
    char fmt[8];
    piece = str_of(fmtpos, &len);       // (in xbuf, which nothing else uses until this is done)
    i = 0;
    while (i < len) {
        start = i;
        k = 0;
        while (i < len && !(piece[i] == '{' && piece[i + 1] != '{') && !(piece[i] == '}' && piece[i + 1] != '}')) {
            if ((piece[i] == '{' || piece[i] == '}'))
                i++;                    // {{ and }}
            piece[k + start] = piece[i];
            k++;
            i++;
        }
        if (k) {
            s = c_string(piece + start, k);
            temp_string = 0;
            if (to_write)
                s = af("@1(@2, 0)", ru("rt_ws"), s, 0, 0);
            if (to_write)
                acc = acc < 0 ? s : afz("@1, @2", acc, s, 0, 0, acc);
            else if (acc < 0) {
                acc = s;
                accf = 0;
            } else {
                acc = afz("@1(@2, @3, @4)", ru("rt_cat"), acc, s, anum(accf), acc);
                accf = 1;
            }
        }
        if (i >= len)
            break;
        if (piece[i] == '}')
            fail("a } without its { in a format");
        i++;
        f = 0;
        while (i < len && piece[i] >= '0' && piece[i] <= '9')
            f = f * 10 + piece[i++] - '0';
        if (f >= n)
            fail("the format names an argument that is not there");
        align = 0;
        if (piece[i] == ',') {
            int sign = 1;
            i++;
            if (piece[i] == '-') {
                sign = -1;
                i++;
            }
            while (i < len && piece[i] >= '0' && piece[i] <= '9')
                align = align * 10 + piece[i++] - '0';
            align *= sign;
        }
        k = -1;
        if (piece[i] == ':') {
            int j = 0;
            i++;
            while (i < len && piece[i] != '}' && j < 7)
                fmt[j++] = piece[i++];
            fmt[j] = 0;
            {                           // (formatted() reads the format from the strings' file)
                E h = a[f];
                int d = 0, m;
                for (m = 1; fmt[m]; m++)
                    d = d * 10 + fmt[m] - '0';
                if ((fmt[0] == 'D' || fmt[0] == 'd') && is_intlike(h.type))
                    s = af("@1(@2, @3)", ru("rt_dpad"), h.t, anum(d), 0);
                else if ((fmt[0] == 'X' || fmt[0] == 'x') && is_intlike(h.type))
                    s = af("@1(@2, @3, @4)", ru("rt_hex"), h.t, anum(d), anum(fmt[0] == 'X'));
                else if ((fmt[0] == 'N' || fmt[0] == 'n') && is_intlike(h.type))
                    s = af("@1(@2)", ru("rt_n0"), h.t, 0, 0);
                else
                    unsupported("this format (only D, X and N0 are there)");
                if (align)
                    s = af("@1(@2, @3, 1)", ru("rt_align"), s, anum(align), 0);
                temp_string = 1;
            }
        } else if (to_write && !align) {
            s = write_text(a[f]);
            temp_string = -1;
        } else
            s = formatted(a[f], align, -1);
        if (piece[i] != '}')
            fail("a { without its } in a format");
        i++;
        if (to_write) {
            if (temp_string >= 0)
                s = af("@1(@2, @3)", ru("rt_ws"), s, anum(temp_string), 0);
            acc = acc < 0 ? s : afz("@1, @2", acc, s, 0, 0, acc);
        } else if (acc < 0) {
            acc = s;
            accf = temp_string;
        } else {
            acc = afz("@1(@2, @3, @4)", ru("rt_cat"), acc, s, anum(accf + 2 * temp_string), acc);
            accf = 1;
        }
    }
    if (acc < 0)
        acc = to_write ? astr("0") : astr("(int)\"\"");
    temp_string = accf;
    return acc;
}

// Console.Write(...) and Console.WriteLine(...): the writes, one after the other.
static int console_write(int line_end)
{
    E a[MAXARG];
    int n, t, fmt;
    need(P_LPAR, "(");
    if (tk == P_RPAR) {
        next();
        return line_end ? af("@1()", ru("rt_nl"), 0, 0, 0) : astr("0");
    }
    if (tk == T_ISTR && (peek(1) != P_ADD)) {       // $"...": written piece by piece
        int save = tpos, depth_ = 0;
        do {                            // (only if the string is the whole argument)
            if (tk == T_ISTR)
                depth_++;
            if (tk == T_IEND)
                depth_--;
            next();
        } while (depth_ > 0);
        if (tk == P_RPAR) {
            tok_at(save);
            t = interp_text(1);
            next();
            return line_end ? af("(@1, @2())", t, ru("rt_nl"), 0, 0) : af("(@1)", t, 0, 0, 0);
        }
        tok_at(save);
    }
    fmt = tk == T_STR && peek(1) == P_COMMA ? tv : -1;
    n = call_args(a);
    if (n > 1) {
        if (fmt < 0)
            fail("a format with arguments must be a string written here");
        t = composite(fmt, a + 1, n - 1, 1);
    } else
        t = write_text(a[0]);
    return line_end ? af("(@1, @2())", t, ru("rt_nl"), 0, 0) : af("(@1)", t, 0, 0, 0);
}

// ---- Console, Math, string, int, char, Environment, Array ----
// e is the static class (e.val: -1 - K_STRING ... for a keyword, -100 and the name in e.a for the others)
int builtin_static(E &e, int name)
{
    E a[MAXARG];
    int n, k = e.val, w;
    const char *s = nm(name);
    char cls_[16];
    if (k == -100)
        copyn(cls_, nm(e.a), 16);
    else
        strcpy(cls_, k == -1 - K_STRING ? "string" : k == -1 - K_INT || k == -1 - K_SHORT ? "int" :
                     k == -1 - K_CHAR ? "char" : k == -1 - K_BOOL ? "bool" : "byte");
    cls_[15] = 0;
    if (!strcmp(cls_, "String"))
        strcpy(cls_, "string");
    if (!strcmp(cls_, "Int32") || !strcmp(cls_, "Int16"))
        strcpy(cls_, "int");
    if (!strcmp(cls_, "Char"))
        strcpy(cls_, "char");
    if (!strcmp(cls_, "Console")) {
        if (!strcmp(s, "WriteLine") || !strcmp(s, "Write")) {
            val(e, console_write(s[5] == 'L'), TY_VOID);
            return 1;
        }
        if (!strcmp(s, "ReadLine")) {
            no_args();
            val(e, af("@1()", ru("rt_rl"), 0, 0, 0), TY_STRING);
            return 1;
        }
        if (!strcmp(s, "Clear")) {
            no_args();
            val(e, af("@1((int)\"\\033[0m\\033[2J\\033[H\", 0)", ru("rt_ws"), 0, 0, 0), TY_VOID);
            return 1;
        }
        unsupported("this member of Console");
    }
    if (!strcmp(cls_, "Math")) {
        n = args(a);
        for (w = 0; w < n; w++)
            need_int(a[w], s);
        if (!strcmp(s, "Abs") && n == 1)
            val(e, af("@1(@2)", ru("rt_abs"), a[0].t, 0, 0), TY_INT);
        else if (!strcmp(s, "Max") && n == 2)
            val(e, af("@1(@2, @3)", ru("rt_max"), a[0].t, a[1].t, 0), TY_INT);
        else if (!strcmp(s, "Min") && n == 2)
            val(e, af("@1(@2, @3)", ru("rt_min"), a[0].t, a[1].t, 0), TY_INT);
        else if (!strcmp(s, "Sign") && n == 1)
            val(e, af("((@1) > 0 ? 1 : (@1) < 0 ? -1 : 0)", a[0].t, 0, 0, 0), TY_INT);
        else if (!strcmp(s, "Clamp") && n == 3)
            val(e, af("@1(@2, @3, @4)", ru("rt_min"), af("@1(@2, @3)", ru("rt_max"), a[0].t, a[1].t, 0), a[2].t, 0),
                TY_INT);
        else
            unsupported("this member of Math (only Abs, Max, Min, Sign and Clamp: there are no doubles)");
        return 1;
    }
    if (!strcmp(cls_, "string")) {
        if (!strcmp(s, "Empty")) {
            val(e, astr("(int)\"\""), TY_STRING);
            return 1;
        }
        if (!strcmp(s, "Format")) {
            need(P_LPAR, "(");
            w = tk == T_STR ? tv : -1;
            n = call_args(a);
            if (w < 0)
                fail("the format must be a string written here");
            val(e, composite(w, a + 1, n - 1, 0), TY_STRING);
            return 1;
        }
        n = args(a);
        if ((!strcmp(s, "IsNullOrEmpty") || !strcmp(s, "IsNullOrWhiteSpace")) && n == 1) {
            want(a[0], TY_STRING, s);
            val(e, af("@1(@2, @3)", ru("rt_isne"), a[0].t, anum(s[8] == 'W'), 0), TY_BOOL);
        } else if (!strcmp(s, "Join") && n == 2) {
            int k2 = tkind(a[1].type);
            if (!(k2 == CT_ARRAY || k2 == CT_LIST))
                fail("string.Join needs an array or a list");
            {
                E sep = a[0];
                int st = to_string(sep);
                int el = telem(a[1].type);
                val(e, af("@1(@2, @3, @4)", ru("rt_join"), st, a[1].t,
                          anum((k2 == CT_LIST) + 2 * (el == TY_STRING ? 0 : el == TY_CHAR ? 2 : el == TY_BOOL ? 3 : 1))),
                    TY_STRING);
                if (el != TY_STRING && !is_intlike(el) && el != TY_BOOL)
                    unsupported("string.Join of objects");
            }
        } else if (!strcmp(s, "Concat") && n >= 2) {
            int i, acc = to_string(a[0]), f = temp_string;
            for (i = 1; i < n; i++) {
                int x = to_string(a[i]);
                acc = af("@1(@2, @3, @4)", ru("rt_cat"), acc, x, anum(f + 2 * temp_string));
                f = 1;
            }
            val(e, acc, TY_STRING);
        } else if (!strcmp(s, "Compare") && n == 2)
            val(e, af("@1(@2, @3)", ru("rt_scmp"), a[0].t, a[1].t, 0), TY_INT);
        else if (!strcmp(s, "Equals") && n == 2)
            val(e, af("@1(@2, @3)", ru("rt_seq"), a[0].t, a[1].t, 0), TY_BOOL);
        else
            unsupported("this member of string");
        return 1;
    }
    if (!strcmp(cls_, "int")) {
        if (!strcmp(s, "MaxValue")) {
            val(e, astr("32767"), TY_INT);
            e.cnst = 1;
            e.val = 32767;
            return 1;
        }
        if (!strcmp(s, "MinValue")) {
            val(e, astr("(-32767-1)"), TY_INT);
            e.cnst = 1;
            e.val = -32768;
            return 1;
        }
        n = args(a);
        if (!strcmp(s, "Parse") && n == 1) {
            want(a[0], TY_STRING, s);
            val(e, af("@1(@2)", ru("rt_parse"), a[0].t, 0, 0), TY_INT);
        } else if (!strcmp(s, "TryParse") && n == 2 && a[1].lv == 20) {
            want(a[0], TY_STRING, s);
            if (a[1].type != TY_INT && a[1].type != TY_VAR)
                fail("int.TryParse needs an int variable");
            val(e, af("@1(@2, @3)", ru("rt_tryp"), a[0].t, a[1].t, 0), TY_BOOL);
        } else
            unsupported("this member of int");
        return 1;
    }
    if (!strcmp(cls_, "char")) {
        n = args(a);
        if (n != 1)
            unsupported("this member of char");
        need_int(a[0], s);
        w = !strcmp(s, "IsDigit") ? 1 : !strcmp(s, "IsLetter") ? 2 : !strcmp(s, "IsLetterOrDigit") ? 3 :
            !strcmp(s, "IsUpper") ? 4 : !strcmp(s, "IsLower") ? 5 : !strcmp(s, "IsWhiteSpace") ? 6 :
            !strcmp(s, "IsPunctuation") ? 7 : 0;
        if (w)
            val(e, af("@1(@2, @3)", ru("rt_cis"), a[0].t, anum(w), 0), TY_BOOL);
        else if (!strcmp(s, "ToUpper"))
            val(e, af("@1(@2)", ru("rt_cup"), a[0].t, 0, 0), TY_CHAR);
        else if (!strcmp(s, "ToLower"))
            val(e, af("@1(@2)", ru("rt_clow"), a[0].t, 0, 0), TY_CHAR);
        else
            unsupported("this member of char");
        return 1;
    }
    if (!strcmp(cls_, "Environment")) {
        if (!strcmp(s, "NewLine")) {
            val(e, astr("(int)\"\\n\""), TY_STRING);
            return 1;
        }
        if (!strcmp(s, "Exit")) {
            n = args(a);
            if (n != 1)
                fail("Environment.Exit needs the exit code");
            need_int(a[0], s);
            val(e, af("@1(@2)", ru("rt_exit"), a[0].t, 0, 0), TY_VOID);
            return 1;
        }
        unsupported("this member of Environment");
    }
    if (!strcmp(cls_, "Array")) {
        n = args(a);
        if (n < 1 || tkind(a[0].type) != CT_ARRAY)
            fail("Array's methods need an array");
        w = telem(a[0].type) == TY_STRING;
        if (!strcmp(s, "Sort") && n == 1)
            val(e, af("@1(@2, @3)", ru("rt_asort"), a[0].t, anum(w), 0), TY_VOID);
        else if (!strcmp(s, "Reverse") && n == 1)
            val(e, af("@1(@2)", ru("rt_arev"), a[0].t, 0, 0), TY_VOID);
        else if (!strcmp(s, "IndexOf") && n == 2)
            val(e, af("@1(@2, @3, @4)", ru("rt_aidx"), a[0].t, a[1].t, anum(w)), TY_INT);
        else if (!strcmp(s, "Fill") && n == 2)
            val(e, af("@1(@2, @3)", ru("rt_afill"), a[0].t, a[1].t, 0), TY_VOID);
        else if (!strcmp(s, "Clear") && n == 1)
            val(e, af("@1(@2, 0)", ru("rt_afill"), a[0].t, 0, 0), TY_VOID);
        else if (!strcmp(s, "Copy") && n == 3)
            val(e, af("@1(@2, @3, @4)", ru("rt_acopy"), a[0].t, a[1].t, a[2].t), TY_VOID);
        else
            unsupported("this member of Array");
        return 1;
    }
    if (!strcmp(cls_, "Convert")) {
        n = args(a);
        if (!strcmp(s, "ToInt32") && n == 1 && a[0].type == TY_STRING)
            val(e, af("@1(@2)", ru("rt_parse"), a[0].t, 0, 0), TY_INT);
        else if (!strcmp(s, "ToInt32") && n == 1 && is_intlike(a[0].type))
            val(e, a[0].t, TY_INT);
        else if (!strcmp(s, "ToChar") && n == 1 && is_intlike(a[0].type))
            val(e, af("((@1) & 255)", a[0].t, 0, 0, 0), TY_CHAR);
        else if (!strcmp(s, "ToString") && n == 1) {
            int t = to_string(a[0]);
            val(e, t, TY_STRING);
        } else
            unsupported("this member of Convert");
        return 1;
    }
    if (!strcmp(cls_, "Thread") && !strcmp(s, "Sleep")) {
        n = args(a);
        need_int(a[0], s);
        val(e, af("msleep(@1)", a[0].t, 0, 0, 0), TY_VOID);
        return 1;
    }
    {
        char m[60];
        strcpy(m, cls_);
        strcat(m, " (a class csc does not know)");
        unsupported(m);
    }
    return 0;
}

// ---- members of values: strings, lists, dictionaries ... ----
int builtin_member(E &e, int name)
{
    E a[MAXARG];
    int n = 0, k = tkind(e.type), el = telem(e.type), call = tk == P_LPAR, isstr;
    const char *s = nm(name);
    int o = e.t;
    if ((k == 5 || k == 6) && !call && e.lv == LV_VAR) {      // kv.Key, kv.Value in a foreach over a dictionary
        int d = loc[e.val].aux;
        if (!strcmp(s, "Key"))
            val(e, af("((int*)((int*)t@1)[2])[@2]", anum(d), o, 0, 0), k == 5 ? TY_STRING : TY_INT);
        else if (!strcmp(s, "Value"))
            val(e, af("((int*)((int*)t@1)[3])[@2]", anum(d), o, 0, 0), el);
        else
            return 0;
        return 1;
    }
    if (call)
        n = args(a);
    if (!call && !strcmp(s, "Length") && (e.type == TY_STRING || k == CT_ARRAY || e.type == TY_SB)) {
        val(e, af("@1(@2)", ru(e.type == TY_STRING ? "rt_slen" : e.type == TY_SB ? "rt_sblen" : "rt_alen"), o, 0, 0),
            TY_INT);
        return 1;
    }
    if (!strcmp(s, "ToString") && call && n == 0) {
        val(e, to_string(e), TY_STRING);
        if (temp_string)
            e.lv = 30;
        return 1;
    }
    if (!strcmp(s, "ToString") && call && n == 1 && is_intlike(e.type) && a[0].type == TY_STRING) {
        unsupported("ToString with a format: write $\"{x:D3}\"");
    }
    if (call && (!strcmp(s, "Equals") || !strcmp(s, "CompareTo")) && n == 1) {
        if (e.type == TY_STRING)
            val(e, af(s[0] == 'E' ? "@1(@2, @3)" : "@1(@2, @3)", ru(s[0] == 'E' ? "rt_seq" : "rt_scmp"), o, a[0].t, 0),
                s[0] == 'E' ? TY_BOOL : TY_INT);
        else if (is_intlike(e.type) || e.type == TY_BOOL)
            val(e, af(s[0] == 'E' ? "((@1) == (@2))" : "((@1) < (@2) ? -1 : (@1) > (@2))", o, a[0].t, 0, 0),
                s[0] == 'E' ? TY_BOOL : TY_INT);
        else
            val(e, af("((@1) == (@2))", o, a[0].t, 0, 0), TY_BOOL);
        return 1;
    }
    if (e.type == TY_STRING) {
        isstr = n > 0 && a[0].type == TY_STRING;
        if (!call)
            ;
        else if (n == 0 && (!strcmp(s, "ToUpper") || !strcmp(s, "ToLower") || !strcmp(s, "ToUpperInvariant") ||
                            !strcmp(s, "ToLowerInvariant"))) {
            val(e, af("@1(@2, @3)", ru("rt_case"), o, anum(s[2] == 'U'), 0), TY_STRING);
            e.lv = 30;
            return 1;
        } else if (n == 0 && (!strcmp(s, "Trim") || !strcmp(s, "TrimStart") || !strcmp(s, "TrimEnd"))) {
            val(e, af("@1(@2, @3)", ru("rt_trim"), o, anum(s[4] == 'S' ? 1 : s[4] == 'E' ? 2 : 3), 0), TY_STRING);
            e.lv = 30;
            return 1;
        } else if (!strcmp(s, "Substring") && (n == 1 || n == 2)) {
            val(e, af("@1(@2, @3, @4)", ru("rt_sub"), o, a[0].t, n == 2 ? a[1].t : astr("-1")), TY_STRING);
            e.lv = 30;
            return 1;
        } else if ((!strcmp(s, "IndexOf") || !strcmp(s, "LastIndexOf")) && (n == 1 || n == 2)) {
            if (s[0] == 'L' && n == 2)
                unsupported("LastIndexOf with a start");
            val(e, af("@1(@2, @3, @4)", ru(s[0] == 'L' ? (isstr ? "rt_lidxs" : "rt_lidxc") : isstr ? "rt_idxs" : "rt_idxc"),
                      o, a[0].t, n == 2 ? a[1].t : astr("0")), TY_INT);
            return 1;
        } else if (!strcmp(s, "Contains") && n == 1) {
            val(e, af("(@1(@2, @3, 0) >= 0)", ru(isstr ? "rt_idxs" : "rt_idxc"), o, a[0].t, 0), TY_BOOL);
            return 1;
        } else if ((!strcmp(s, "StartsWith") || !strcmp(s, "EndsWith")) && n == 1) {
            if (!isstr)
                a[0].t = af("@1(@2)", ru("rt_chs"), a[0].t, 0, 0);
            val(e, af("@1(@2, @3, @4)", ru("rt_swew"), o, a[0].t, anum(s[0] == 'E')), TY_BOOL);
            return 1;
        } else if (!strcmp(s, "Replace") && n == 2) {
            if (isstr)
                val(e, af("@1(@2, @3, @4)", ru("rt_repl"), o, a[0].t, a[1].t), TY_STRING);
            else
                val(e, af("@1(@2, @3, @4)", ru("rt_replc"), o, a[0].t, a[1].t), TY_STRING);
            e.lv = 30;
            return 1;
        } else if (!strcmp(s, "Split") && n >= 1) {
            if (a[0].type != TY_CHAR || n > 1)
                unsupported("Split by anything but one char");
            val(e, af("@1(@2, @3)", ru("rt_split"), o, a[0].t, 0), mk_type(CT_ARRAY, TY_STRING));
            return 1;
        } else if ((!strcmp(s, "PadLeft") || !strcmp(s, "PadRight")) && (n == 1 || n == 2)) {
            val(e, af("@1(@2, @3, @4)", ru("rt_pad"), o, af(s[3] == 'L' ? "-(@1)" : "@1", a[0].t, 0, 0, 0),
                      n == 2 ? a[1].t : astr("32")), TY_STRING);
            e.lv = 30;
            return 1;
        } else if (!strcmp(s, "ToCharArray") && n == 0) {
            val(e, af("@1(@2)", ru("rt_tochars"), o, 0, 0), mk_type(CT_ARRAY, TY_CHAR));
            return 1;
        } else if (!strcmp(s, "Insert") && n == 2) {
            val(e, af("@1(@2, @3, @4)", ru("rt_sins"), o, a[0].t, a[1].t), TY_STRING);
            e.lv = 30;
            return 1;
        } else if (!strcmp(s, "Remove") && (n == 1 || n == 2)) {
            val(e, af("@1(@2, @3, @4)", ru("rt_srem"), o, a[0].t, n == 2 ? a[1].t : astr("-1")), TY_STRING);
            e.lv = 30;
            return 1;
        }
        return 0;
    }
    if (k == CT_LIST) {
        isstr = el == TY_STRING;
        if (!call && !strcmp(s, "Count")) {
            val(e, af("@1(@2)", ru("rt_lcount"), o, 0, 0), TY_INT);
            return 1;
        }
        if (!call)
            return 0;
        if (!strcmp(s, "Add") && n == 1) {
            want(a[0], el, "List.Add");
            val(e, af("@1(@2, @3)", ru("rt_ladd"), o, a[0].t, 0), TY_VOID);
        } else if (!strcmp(s, "Insert") && n == 2) {
            want(a[1], el, "List.Insert");
            val(e, af("@1(@2, @3, @4)", ru("rt_lins"), o, a[0].t, a[1].t), TY_VOID);
        } else if (!strcmp(s, "RemoveAt") && n == 1)
            val(e, af("@1(@2, @3)", ru("rt_ldel"), o, a[0].t, 0), TY_VOID);
        else if (!strcmp(s, "Clear") && n == 0)
            val(e, af("@1(@2)", ru("rt_lclear"), o, 0, 0), TY_VOID);
        else if ((!strcmp(s, "Contains") || !strcmp(s, "IndexOf") || !strcmp(s, "Remove")) && n == 1) {
            want(a[0], el, s);
            if (s[0] == 'R')
                val(e, af("@1(@2, @3, @4)", ru("rt_lremove"), o, a[0].t, anum(isstr)), TY_BOOL);
            else
                val(e, af(s[0] == 'C' ? "(@1(@2, @3, @4) >= 0)" : "@1(@2, @3, @4)", ru("rt_lidx"), o, a[0].t, anum(isstr)),
                    s[0] == 'C' ? TY_BOOL : TY_INT);
        } else if (!strcmp(s, "Sort") && n == 0) {
            if (!isstr && !is_intlike(el))
                unsupported("Sort of a list of objects (it needs a comparison, which needs a lambda)");
            val(e, af("@1(@2, @3)", ru("rt_lsort"), o, anum(isstr), 0), TY_VOID);
        } else if (!strcmp(s, "Reverse") && n == 0)
            val(e, af("@1(@2)", ru("rt_lrev"), o, 0, 0), TY_VOID);
        else if (!strcmp(s, "ToArray") && n == 0)
            val(e, af("@1(@2)", ru("rt_ltoarr"), o, 0, 0), mk_type(CT_ARRAY, el));
        else if (!strcmp(s, "AddRange") && n == 1) {
            int k2 = tkind(a[0].type);
            if ((k2 != CT_ARRAY && k2 != CT_LIST) || telem(a[0].type) != el)
                fail("AddRange needs an array or a list of the same type");
            val(e, af("@1(@2, @3, @4)", ru("rt_laddr"), o, a[0].t, anum(k2 == CT_LIST)), TY_VOID);
        } else
            return 0;
        return 1;
    }
    if (k == CT_DICTS || k == CT_DICTI) {
        int kt = k == CT_DICTS ? TY_STRING : TY_INT;
        if (!call && !strcmp(s, "Count")) {
            val(e, af("@1(@2)", ru("rt_lcount"), o, 0, 0), TY_INT);
            return 1;
        }
        if (!call && (!strcmp(s, "Keys") || !strcmp(s, "Values"))) {
            val(e, af("@1(@2, @3)", ru("rt_dlist"), o, anum(s[0] == 'K'), 0), mk_type(CT_LIST, s[0] == 'K' ? kt : el));
            return 1;
        }
        if (!call)
            return 0;
        if ((!strcmp(s, "Add") || !strcmp(s, "TryAdd")) && n == 2) {
            want(a[0], kt, "the key");
            want(a[1], el, "the value");
            val(e, af("@1(@2, @3, @4)", ru(s[0] == 'A' ? "rt_dadd" : "rt_dtryadd"), o, a[0].t, a[1].t),
                s[0] == 'A' ? TY_VOID : TY_BOOL);
        } else if (!strcmp(s, "ContainsKey") && n == 1) {
            want(a[0], kt, "the key");
            val(e, af("(@1(@2, @3) >= 0)", ru("rt_dfind"), o, a[0].t, 0), TY_BOOL);
        } else if (!strcmp(s, "Remove") && n == 1)
            val(e, af("@1(@2, @3)", ru("rt_ddel"), o, a[0].t, 0), TY_BOOL);
        else if (!strcmp(s, "TryGetValue") && n == 2 && a[1].lv == 20) {
            if (a[1].type != el && a[1].type != TY_VAR)
                fail("TryGetValue needs a variable of the type of the values");
            val(e, af("@1(@2, @3, @4)", ru("rt_dtry"), o, a[0].t, a[1].t), TY_BOOL);
        } else if (!strcmp(s, "Clear") && n == 0)
            val(e, af("@1(@2)", ru("rt_lclear"), o, 0, 0), TY_VOID);
        else
            return 0;
        return 1;
    }
    if (e.type == TY_SB) {
        if (!call && !strcmp(s, "Length")) {
            val(e, af("@1(@2)", ru("rt_sblen"), o, 0, 0), TY_INT);
            return 1;
        }
        if (!call)
            return 0;
        if ((!strcmp(s, "Append") || !strcmp(s, "AppendLine")) && n <= 1) {
            int t = o;
            if (n == 1) {
                if (a[0].type == TY_CHAR)
                    t = af("@1(@2, @3)", ru("rt_sbaddc"), t, a[0].t, 0);
                else {
                    int x = to_string(a[0]);
                    t = af("@1(@2, @3, @4)", ru("rt_sbadd"), t, x, anum(temp_string || a[0].lv == 30));
                }
            } else if (s[6] != 'L')
                fail("Append needs a value");
            if (s[6] == 'L')
                t = af("@1(@2, 10)", ru("rt_sbaddc"), t, 0, 0);
            val(e, t, TY_SB);
            return 1;
        }
        if (!strcmp(s, "Clear") && n == 0) {
            val(e, af("@1(@2)", ru("rt_lclear"), o, 0, 0), TY_SB);
            return 1;
        }
        return 0;
    }
    if (e.type == TY_RANDOM && call && !strcmp(s, "Next")) {
        if (n == 0)
            val(e, af("@1(@2, 0, 32767)", ru("rt_rnext"), o, 0, 0), TY_INT);
        else if (n == 1)
            val(e, af("@1(@2, 0, @3)", ru("rt_rnext"), o, a[0].t, 0), TY_INT);
        else
            val(e, af("@1(@2, @3, @4)", ru("rt_rnext"), o, a[0].t, a[1].t), TY_INT);
        return 1;
    }
    return 0;
}

// ---- new ----
static int ctor_call(int c, E *a, int n) // Class__new(...)
{
    int m, found = -1, any = 0, i, t;
    Param *p;
    for (m = 0; m < nmem; m++)
        if (mem[m].cls == c && mem[m].kind == MK_CTOR) {
            any = 1;
            if (n > mem[m].np)
                continue;
            for (i = 0; i < mem[m].np; i++) {
                p = &par[mem[m].p0 + i];
                if (i >= n ? p->def < 0 : !(assignable(p->type, a[i].type) ||
                                             (p->type == TY_BYTE && a[i].cnst && a[i].val >= 0 && a[i].val < 256)))
                    break;
            }
            if (i == mem[m].np) {
                found = m;
                break;
            }
        }
    if (found < 0) {
        if (any || n)
            failn("no constructor of the class takes these arguments: ", cls[c].name);
        cls[c].flags |= CF_USED;
        return af("@1__new()", astr(nm(cls[c].name)), 0, 0, 0);
    }
    m = found;
    for (i = n; i < mem[m].np; i++) {
        int keep = tpos;
        p = &par[mem[m].p0 + i];
        tok_at(p->def);
        expr_to(a[i], p->type, "a default value");
        tok_at(keep);
    }
    t = af("@1(", mname(m, "new"), 0, 0, 0);
    for (i = 0; i < mem[m].np; i++)
        t = af(i ? "@1, @2" : "@1@2", t, a[i].t, 0, 0);
    return af("@1)", t, 0, 0, 0);
}

static int fresh_collection(int type)   // an empty list, dictionary, StringBuilder ...
{
    int k = tkind(type);
    if (k == CT_LIST)
        return af("@1()", ru("rt_lnew"), 0, 0, 0);
    if (k == CT_DICTS || k == CT_DICTI)
        return af("@1(@2)", ru("rt_dnew"), anum(k == CT_DICTS), 0, 0);
    return 0;
}

// { a, b, c } behind a new array or list: the elements go in one by one, through a temporary.
static int elements(int type, int t, int is_list)
{
    E v;
    int tt = tname(t), acc = -1, i = 0, el = telem(type);
    need(P_LBRACE, "{");
    while (tk != P_RBRACE) {
        if (tk == P_LBRACE)
            unsupported("{ } inside { }: write new[] { ... } for an array in an array");
        expr_to(v, el, "an element");
        if (is_list)
            v.t = af("@1(@2, @3)", ru("rt_ladd"), tt, v.t, 0);
        else
            v.t = af("((int*)@1)[@2] = @3", tt, anum(i), v.t, 0);
        acc = acc < 0 ? v.t : afz("@1, @2", acc, v.t, 0, 0, acc);
        i++;
        if (!take(P_COMMA))
            break;
    }
    need(P_RBRACE, "}");
    return acc < 0 ? astr("0") : acc;
}

// new T[] { a, b }: (t = rt_newa(2), t[0] = a, t[1] = b, t)
int elements_array(int type, int t)
{
    int save = tpos, n = 0, deep = 0, tt = tname(t), body, any = 0;
    need(P_LBRACE, "{");                // count the elements first
    while (!(tk == P_RBRACE && deep == 0)) {
        if (tk == P_LBRACE || tk == P_LPAR || tk == P_LBRACK || tk == T_HOLE)
            deep++;
        else if (tk == P_RBRACE || tk == P_RPAR || tk == P_RBRACK || tk == T_HEND)
            deep--;
        else if (tk == P_COMMA && deep == 0) {
            if (peek(1) != P_RBRACE)
                n++;
        } else if (tk == T_EOF)
            fail("} expected");
        any = 1;
        next();
    }
    if (any)
        n++;
    tok_at(save);
    body = elements(type, t, 0);
    return af("(@1 = @2(@3), @4, @1)", tt, ru("rt_newa"), anum(n), body);
}

void new_expr(E &e)
{
    E a[MAXARG];
    int t, n, k, tmp;
    next();
    if (tk == P_LPAR) {                 // new(): the type the expression is to have
        t = want_type;
        if (!t || t == TY_VAR)
            fail("new() where it is not clear what to make: name the type");
    } else if (tk == P_LBRACK && peek(1) == P_RBRACK) {     // new[] { 1, 2 }
        int save = tpos;
        E first;
        next();
        next();
        need(P_LBRACE, "{");
        expression(first);
        tok_at(save + 2);
        t = mk_type(CT_ARRAY, first.type == TY_NULL ? TY_STRING : first.type);
        tmp = new_temp();
        val(e, elements_array(t, tmp), t);
        return;
    } else {
        if (tk == K_STRING) {           // new string('-', 10) or new string(chars)
            next();
            n = args(a);
            if (n == 2 && is_intlike(a[0].type))
                val(e, af("@1(@2, @3)", ru("rt_strn"), a[0].t, a[1].t, 0), TY_STRING);
            else if (n == 1 && tkind(a[0].type) == CT_ARRAY && telem(a[0].type) == TY_CHAR)
                val(e, af("@1(@2)", ru("rt_fromchars"), a[0].t, 0, 0), TY_STRING);
            else
                unsupported("this kind of new string");
            e.lv = 30;
            return;
        }
        t = parse_type(1);
        if (tk == P_LBRACK) {           // new int[n], new int[n][]
            E size;
            next();
            expr_to(size, TY_INT, "the size of an array");
            need(P_RBRACK, "]");
            while (tk == P_LBRACK && peek(1) == P_RBRACK) {
                next();
                next();
                t = mk_type(CT_ARRAY, t);
            }
            t = mk_type(CT_ARRAY, t);
            val(e, af("@1(@2)", ru("rt_newa"), size.t, 0, 0), t);
            if (tk == P_LBRACE)
                unsupported("a size and { } together");
            return;
        }
        if (tkind(t) == CT_ARRAY) {     // new int[] { ... }
            tmp = new_temp();
            val(e, elements_array(t, tmp), t);
            return;
        }
    }
    k = tkind(t);
    if (is_class(t)) {
        int c = t - TY_CLASS;
        if (cls[c].kind == CK_INTERFACE || (cls[c].flags & CF_ABSTRACT))
            fail("an interface or an abstract class cannot be made with new");
        n = tk == P_LPAR ? args(a) : 0;
        e.t = ctor_call(c, a, n);
        e.type = t;
        e.lv = LV_NONE;
        e.cnst = 0;
        if (tk == P_LBRACE) {           // new Point { X = 1, Y = 2 }
            int acc, tt;
            tmp = new_temp();
            tt = tname(tmp);
            acc = af("@1 = @2", tt, e.t, 0, 0);
            next();
            while (tk != P_RBRACE) {
                E f, v;
                int m, name;
                if (tk != T_ID)
                    fail("the name of a field or property expected here");
                name = tv;
                next();
                need(P_ASSIGN, "=");
                m = find_member(c, name, (1 << MK_FIELD) | (1 << MK_SET) | (1 << MK_GET), 1);
                if (m < 0)
                    failn("no such field or property: ", name);
                if (mem[m].kind == MK_FIELD && !(mem[m].flags & MF_STATIC)) {
                    expr_to(v, mem[m].type, "a field");
                    acc = af("@1, ((int*)@2)[@3] = @4", acc, tt, anum(mem[m].slot), v.t);
                } else {
                    int sm = find_member(c, name, 1 << MK_SET, 1);
                    if (sm < 0)
                        failn("this property cannot be set: ", name);
                    expr_to(v, mem[find_member(c, name, 1 << MK_GET, 1) >= 0 ? find_member(c, name, 1 << MK_GET, 1) : sm].type,
                            "a property");
                    acc = af("@1, @2(@3, @4)", acc, setter_name(sm), tt, v.t);
                }
                if (!take(P_COMMA))
                    break;
            }
            need(P_RBRACE, "}");
            e.t = af("(@1, @2)", acc, tt, 0, 0);
        }
        return;
    }
    if (k == CT_LIST || k == CT_DICTS || k == CT_DICTI) {
        n = tk == P_LPAR ? args(a) : 0;
        if (n == 1 && k == CT_LIST && (tkind(a[0].type) == CT_ARRAY || tkind(a[0].type) == CT_LIST)) {
            tmp = new_temp();           // new List<int>(array): a copy
            e.t = af("(@1 = @2(), @3(@1, @4, ", tname(tmp), ru("rt_lnew"), ru("rt_laddr"), a[0].t);
            e.t = af("@1@2), @3)", e.t, anum(tkind(a[0].type) == CT_LIST), tname(tmp), 0);
        } else {
            if (n == 1 && !is_intlike(a[0].type))
                unsupported("this constructor of a collection");
            e.t = fresh_collection(t);
        }
        e.type = t;
        e.lv = LV_NONE;
        e.cnst = 0;
        if (tk == P_LBRACE) {
            int acc, tt;
            tmp = new_temp();
            tt = tname(tmp);
            acc = af("@1 = @2", tt, e.t, 0, 0);
            if (k == CT_LIST) {
                acc = af("@1, @2", acc, elements(t, tmp, 1), 0, 0);
            } else {
                next();
                while (tk != P_RBRACE) {
                    E key, v;
                    if (take(P_LBRACK)) {         // ["a"] = 1
                        expr_to(key, k == CT_DICTS ? TY_STRING : TY_INT, "a key");
                        need(P_RBRACK, "]");
                        need(P_ASSIGN, "=");
                        expr_to(v, telem(t), "a value");
                        acc = af("@1, @2(@3, @4", acc, ru("rt_dset"), tt, key.t);
                        acc = af("@1, @2)", acc, v.t, 0, 0);
                    } else {                        // { "a", 1 }
                        need(P_LBRACE, "{");
                        expr_to(key, k == CT_DICTS ? TY_STRING : TY_INT, "a key");
                        need(P_COMMA, ",");
                        expr_to(v, telem(t), "a value");
                        need(P_RBRACE, "}");
                        acc = af("@1, @2(@3, @4", acc, ru("rt_dadd"), tt, key.t);
                        acc = af("@1, @2)", acc, v.t, 0, 0);
                    }
                    if (!take(P_COMMA))
                        break;
                }
                need(P_RBRACE, "}");
            }
            e.t = af("(@1, @2)", acc, tt, 0, 0);
        }
        return;
    }
    if (t == TY_SB) {
        n = tk == P_LPAR ? args(a) : 0;
        e.t = af("@1()", ru("rt_sbnew"), 0, 0, 0);
        if (n == 1 && a[0].type == TY_STRING)
            e.t = af("@1(@2, @3, 0)", ru("rt_sbadd"), e.t, a[0].t, 0);
        else if (n)
            unsupported("this constructor of StringBuilder");
        e.type = t;
        e.lv = LV_NONE;
        e.cnst = 0;
        return;
    }
    if (t == TY_RANDOM) {
        n = tk == P_LPAR ? args(a) : 0;
        val(e, af("@1(@2)", ru("rt_rnew"), n ? a[0].t : astr("-1"), 0, 0), TY_RANDOM);
        return;
    }
    fail("new of something csc cannot make");
}
