// expr.cpp - expressions: their C++, and their types.
//
// An expression becomes a piece of text in the arena, and E says what type
// it has and what can be assigned to it. Everything is an int in the C++:
// an object, an array, a list or a string is the address of its words or
// bytes, so the pieces combine without casts, except where they are looked
// into: ((int*)o)[3] is the third word of an object.
#include "csc.h"

enum { ASZ = 1700 };
char arena[ASZ];
int atop;
int ntemp;
Local loc[NLOCAL];
int nloc, depth;
int cur_class = -1, cur_member = -1, in_static;
int want_type;                          // the type an expression is to become, for new() and []

// ---- the arena ----
char *at_(int off)
{
    return arena + off;
}

static int room(int n)
{
    if (atop + n >= ASZ)
        fail("an expression too long for csc: cut the statement in two");
    return atop;
}

int astr(const char *s)
{
    int n = strlen(s), p = room(n + 1);
    memcpy(arena + p, s, n + 1);
    atop += n + 1;
    return p;
}

// The pattern with @1 .. @4 replaced by the texts a .. d (offsets in the arena).
int af(const char *pat, int a, int b, int c, int d)
{
    int p = atop, k, n;
    const char *s;
    while (*pat) {
        if (*pat == '@' && pat[1] >= '1' && pat[1] <= '4') {
            k = pat[1] - '1';
            k = k == 0 ? a : k == 1 ? b : k == 2 ? c : d;
            s = arena + k;
            n = strlen(s);
            room(n + 1);
            memmove(arena + atop, s, n);
            atop += n;
            pat += 2;
            continue;
        }
        room(2);
        arena[atop++] = *pat++;
    }
    room(1);
    arena[atop++] = 0;
    return p;
}

// The same, and then moved down to `floor`: everything above floor is
// given up but the result. For a text that is built a piece at a time.
int afz(const char *pat, int a, int b, int c, int d, int floor)
{
    int r = af(pat, a, b, c, d), n;
    if (floor < 0 || floor > r)
        return r;
    n = strlen(arena + r) + 1;
    memmove(arena + floor, arena + r, n);
    atop = floor + n;
    return floor;
}

int acat(const char *p, int a, const char *q, int b, const char *r)
{
    int pa = astr(p), qa = astr(q), ra = astr(r);
    return af("@1@2@3@4", pa, a < 0 ? astr("") : a, qa, b < 0 ? astr("") : b) + 0 * ra;
}

int anum(int v)
{
    char b[8];
    itoa(v, b);
    return astr(b);
}

// ---- temporaries and locals ----
int pending[16];
int npending;

int new_temp()                          // an int t<n> that the next statement declares before itself
{
    ntemp++;
    if (npending < 16)
        pending[npending++] = ntemp;
    return ntemp;
}

void flush_temps()
{
    int i;
    for (i = 0; i < npending; i++) {
        if (pending[i] < 0) {           // a variable that out var or is declares
            outs("int l_");
            outs(nm(loc[-1 - pending[i]].name));
        } else {
            outs("int t");
            outi(pending[i]);
        }
        outs(";\n");
    }
    npending = 0;
}

int tname(int n)
{
    char b[8];
    b[0] = 't';
    itoa(n, b + 1);
    return astr(b);
}

int find_local(int name)
{
    int i;
    for (i = nloc - 1; i >= 0; i--)
        if (loc[i].name == name)
            return i;
    return -1;
}

int add_local(int name, int type, int flags)
{
    int i = find_local(name);
    if (i >= 0)
        failn("a variable of this name is there already: ", name);
    if (nloc == NLOCAL)
        fail("too many variables in sight: 48 at most");
    loc[nloc].name = name;
    loc[nloc].type = type;
    loc[nloc].depth = depth;
    loc[nloc].flags = flags;
    loc[nloc].aux = 0;
    return nloc++;
}

// ---- types ----
int assignable(int to, int from)        // a value of type `from` can be stored where `to` is
{
    if (to == from)
        return 1;
    if (from == TY_NULL)
        return is_ref(to);
    if (to == TY_INT && (from == TY_CHAR || from == TY_BYTE))
        return 1;
    if (is_class(to) && is_class(from)) {
        if (cls[to - TY_CLASS].kind == CK_INTERFACE)
            return implements(from - TY_CLASS, to - TY_CLASS) || from == to;
        return subclass_of(from - TY_CLASS, to - TY_CLASS);
    }
    return 0;
}

static const char *tn_basic(int t)
{
    switch (t) {
    case TY_INT: return "Int32";
    case TY_CHAR: return "Char";
    case TY_BOOL: return "Boolean";
    case TY_BYTE: return "Byte";
    case TY_STRING: return "String";
    case TY_SB: return "Text.StringBuilder";
    case TY_RANDOM: return "Random";
    }
    return "Object";
}

int type_name(int t, char *b)           // as .NET writes it: System.Int32[], System.Collections.Generic.List`1[...]
{
    int k = tkind(t);
    if (k == CT_ARRAY) {
        type_name(telem(t), b);
        strcat(b, "[]");
    } else if (k == CT_LIST || k == CT_DICTS || k == CT_DICTI) {
        strcpy(b, k == CT_LIST ? "System.Collections.Generic.List`1[" : "System.Collections.Generic.Dictionary`2[");
        if (k == CT_DICTS)
            strcat(b, "System.String,");
        else if (k == CT_DICTI)
            strcat(b, "System.Int32,");
        type_name(telem(t), b + strlen(b));
        strcat(b, "]");
    } else if (t >= TY_CLASS && t < 256)
        strcpy(b, nm(cls[t - TY_CLASS].name));
    else {
        strcpy(b, "System.");
        strcat(b, tn_basic(t));
    }
    return strlen(b);
}

void type_error(int to, int from, const char *what)
{
    char m[80], a[40], b[40];
    if (from == TY_NULL)
        strcpy(b, "null");
    else
        type_name(from, b);
    type_name(to, a);
    strcpy(m, what);
    strcat(m, ": ");
    strcat(m, b);
    strcat(m, " where ");
    strcat(m, a);
    strcat(m, " is wanted");
    fail(m);
}

// A string constant as C++: "..." with what is not printable written in octal.
int c_string(const char *s, int n)
{
    int p = room(n * 4 + 10), i, ch;
    char *q = arena + p;
    strcpy(q, "(int)\"");
    q += 6;
    for (i = 0; i < n; i++) {
        ch = s[i] & 255;
        if (ch == '"' || ch == '\\') {
            *q++ = '\\';
            *q++ = ch;
        } else if (ch < 32 || ch > 126) {
            *q++ = '\\';
            *q++ = '0' + (ch >> 6);
            *q++ = '0' + ((ch >> 3) & 7);
            *q++ = '0' + (ch & 7);
        } else
            *q++ = ch;
    }
    *q++ = '"';
    *q++ = 0;
    atop = q - arena;
    return p;
}

// ---- conversions ----
void need_int(E &e, const char *what)
{
    if (!is_intlike(e.type)) {
        char m[48];
        strcpy(m, what);
        strcat(m, " needs a number");
        type_error(TY_INT, e.type, m);
    }
}

void need_bool(E &e)
{
    if (e.type != TY_BOOL)
        type_error(TY_BOOL, e.type, "a condition");
}

static void plain(E &e, int t, int type)
{
    e.t = t;
    e.type = type;
    e.lv = LV_NONE;
    e.cnst = 0;
}

extern int temp_string;                 // (set by to_string: the text is a new string that may be freed)
int temp_string;

int enum_name_fn(int c);                // gen.cpp: the function that names the values of an enum
int str_fn_used;

// The value as a string. temp_string is 1 afterwards if it is a string that
// nobody else holds (it may be freed once it has been used).
int to_string(E &e)
{
    char b[80];
    int k = tkind(e.type);
    temp_string = 0;
    if (e.type == TY_STRING)
        return e.t;
    if (e.type == TY_NULL)
        return astr("(int)\"\"");
    temp_string = 1;
    if (e.type == TY_INT || e.type == TY_BYTE) {
        use_rt("rt_its");
        return af("rt_its(@1)", e.t, 0, 0, 0);
    }
    if (e.type == TY_CHAR) {
        use_rt("rt_chs");
        return af("rt_chs(@1)", e.t, 0, 0, 0);
    }
    if (e.type == TY_SB) {
        use_rt("rt_sbstr");
        return af("rt_sbstr(@1)", e.t, 0, 0, 0);
    }
    temp_string = 0;
    if (e.type == TY_BOOL) {
        use_rt("rt_bstr");
        return af("rt_bstr(@1)", e.t, 0, 0, 0);
    }
    if (is_enum(e.type)) {
        return af("@1(@2)", astr(nm(enum_name_fn(e.type - TY_CLASS))), e.t, 0, 0);
    }
    if (is_class(e.type)) {
        str_fn_used = 1;
        return af("cs_str(@1)", e.t, 0, 0, 0);
    }
    if (e.type == TY_RANDOM)
        return astr("(int)\"System.Random\"");
    if (k) {
        type_name(e.type, b);
        return c_string(b, strlen(b));
    }
    fail("this cannot become a string");
    return 0;
}

// The expression, made a value of type `type` if C# would do that by itself.
void expr_to(E &e, int type, const char *what0)
{
    char what[40];                      // (a copy: see csc.h, everypart)
    int keep = want_type;
    copyn(what, what0, 40);
    want_type = type;
    expression(e);
    want_type = keep;
    if (type == TY_VAR || type == 0)
        return;
    if (e.type == TY_BYTE && type == TY_INT)
        e.type = TY_INT;
    if (type == TY_BYTE && e.cnst && e.val >= 0 && e.val <= 255) {
        e.type = TY_BYTE;
        return;
    }
    if (type == TY_CHAR && e.type == TY_INT && e.cnst && e.val >= 0 && e.val <= 255)
        return;                         // (C# would not, but a constant in range is harmless)
    if (!assignable(type, e.type))
        type_error(type, e.type, what);
    if (e.type == TY_NULL)
        e.type = type;
}

// ---- constants ----
int const_value(int m);

// The value of a constant expression here, if it is one: 1 and the value.
// (Only what case labels, constants and default values need.)
int constant_int(int *value)
{
    int save = tpos, keep = atop;
    E e;
    expression(e);
    atop = keep;
    if (!e.cnst) {
        tok_at(save);
        return 0;
    }
    *value = e.val;
    return 1;
}

static int in_const;

int const_value(int m)                  // a const member or an enum value: its value
{
    int save = tpos, v, keepc = cur_class, keepm = cur_member, keeps = in_static;
    if (mem[m].flags & MF_USED)         // (computed before: the value is where its tokens were)
        return mem[m].pos;
    if (in_const > 8)
        fail("a constant that is defined by itself");
    in_const++;
    if (mem[m].pos < 0)                 // an enum value without =: the one before plus 1
        v = mem[m].slot < 0 ? 0 : const_value(mem[m].slot) + 1;
    else {
        tok_at(mem[m].pos);
        cur_class = mem[m].cls;
        cur_member = -1;
        in_static = 1;
        if (!constant_int(&v))
            fail("the value of a constant must be a constant number here");
        tok_at(save);
    }
    cur_class = keepc;
    cur_member = keepm;
    in_static = keeps;
    in_const--;
    mem[m].flags |= MF_USED;
    mem[m].pos = v;
    return v;
}

// ---- names in C++ ----
int mname(int m, const char *what)      // Class__name, Class__name_2, with what in front of the name (new, init, get, set)
{
    char b[80];
    int n;
    strcpy(b, nm(cls[mem[m].cls].name));
    strcat(b, "__");
    strcat(b, what);
    if (mem[m].kind != MK_CTOR)
        strcat(b, nm(mem[m].name));
    if (mem[m].over) {
        n = strlen(b);
        b[n] = '_';
        itoa(mem[m].over, b + n + 1);
    }
    return astr(b);
}

int self_text()
{
    return astr("self");
}

// ---- the parts of an expression ----
void postfix_only(E &e);
int incdec(E &e, int up, int post);
int setter_name(int m);
void cast(E &e, int t);
extern int program_class;
void unary(E &e);
void binary(E &e, int prec);
void primary(E &e);
void postfix(E &e);
void args_call(E &e, int c, int name, int obj, int is_static, int is_base);
int builtin_static(E &e, int name);     // bi.cpp: Console.X, Math.X ... e is a type reference
int builtin_member(E &e, int name);     // bi.cpp: s.Length, list.Add ...
void new_expr(E &e);                    // bi.cpp
void interp(E &e);                      // bi.cpp: $"..."

enum { LV_TYPE = 10 };                  // e is a class (val: its number) or a static class of .NET (val: -1 - BS_*)

static void field_ref(E &e, int m, int obj)     // a field of an object, or a static one
{
    if (mem[m].flags & MF_STATIC) {
        e.t = mname(m, "");
        e.lv = LV_VAR;
    } else {
        e.t = af("((int*)@1)[@2]", obj, anum(mem[m].slot), 0, 0);
        e.lv = (mem[m].kind == MK_FIELD) ? LV_VAR : LV_NONE;
    }
    e.type = mem[m].type;
    e.cnst = 0;
}

int dispatch_name(int m);               // gen.cpp: the virtual call of a member

static int call_get(int m, int obj)     // the getter of a property, called
{
    int root = m;
    if (mem[m].flags & MF_VIRTUAL)
        return af("@1(@2)", dispatch_name(m), obj, 0, 0);
    if (mem[m].flags & MF_STATIC)
        return af("@1()", mname(root, "get_"), 0, 0, 0);
    return af("@1(@2)", mname(root, "get_"), obj, 0, 0);
}

// A member of class c by name, on the object obj (-1: static): a field, a
// property, a constant, or a method (which args_call calls).
static void member_of(E &e, int c, int name, int obj, int is_base)
{
    int m = find_member(c, name, (1 << MK_FIELD) | (1 << MK_CONST) | (1 << MK_GET) | (1 << MK_SET), 1), s;
    if (m < 0 && cls[c].kind == CK_INTERFACE)
        m = -1;
    if (m < 0) {
        if (find_member(c, name, 1 << MK_METHOD, 1) >= 0 && tk == P_LPAR) {
            args_call(e, c, name, obj, obj < 0, is_base);
            return;
        }
        if (tk == P_LPAR && is_name(name, "ToString")) {
            E o;
            next();
            need(P_RPAR, ")");
            o.t = obj;
            o.type = TY_CLASS + c;
            plain(e, to_string(o), TY_STRING);
            return;
        }
        if (tk == P_LPAR && is_name(name, "GetType"))
            unsupported("GetType");
        failn("no such field, property or method: ", name);
    }
    if (obj < 0 && !(mem[m].flags & MF_STATIC) && mem[m].kind != MK_CONST)
        failn("this needs an object (it is not static): ", name);
    switch (mem[m].kind) {
    case MK_CONST:
        e.type = mem[m].type;
        e.lv = LV_NONE;
        if (mem[m].type == TY_STRING) {     // a string constant: its text
            int save = tpos;
            tok_at(mem[m].pos);
            expression(e);
            tok_at(save);
            if (!e.cnst && e.type != TY_STRING)
                fail("a constant string must be a string");
            return;
        }
        e.cnst = 1;
        e.val = const_value(m);
        e.t = anum(e.val);
        e.type = mem[m].type;
        return;
    case MK_FIELD:
        field_ref(e, m, obj);
        return;
    default:                            // a property with a getter or a setter or both
        s = find_member(c, name, 1 << MK_SET, 1);
        e.type = mem[m].kind == MK_GET ? mem[m].type : mem[find_member(c, name, 1 << MK_GET, 1) >= 0 ?
                                                       find_member(c, name, 1 << MK_GET, 1) : m].type;
        if (mem[m].kind == MK_SET && find_member(c, name, 1 << MK_GET, 1) < 0) {
            e.t = astr("0");
            e.type = TY_INT;
        } else {
            m = find_member(c, name, 1 << MK_GET, 1);
            e.type = mem[m].type;
            e.t = call_get(m, obj);
        }
        e.lv = s >= 0 ? LV_PROP : LV_NONE;
        e.a = obj;
        e.m = s;
        e.cnst = 0;
        return;
    }
}

// ---- calls of methods of the program ----
enum { MAXARG = 6 };

static int arg_ok(int m, int nargs, E *a)   // the method m takes these arguments
{
    int i;
    Param *p;
    if (nargs > mem[m].np)
        return 0;
    for (i = 0; i < mem[m].np; i++) {
        p = &par[mem[m].p0 + i];
        if (i >= nargs) {
            if (p->def < 0)
                return 0;
            continue;
        }
        if ((p->flags & (PF_REF | PF_OUT)) != (a[i].lv == 20 ? a[i].val : 0))
            return 0;
        if (p->flags & (PF_REF | PF_OUT)) {
            if (a[i].type != p->type && a[i].type != TY_VAR)
                return 0;
        } else if (!assignable(p->type, a[i].type) && !(p->type == TY_BYTE && a[i].cnst && a[i].val >= 0 && a[i].val < 256))
            return 0;
    }
    return 1;
}

// The arguments of a call, after the (: their texts and types. An argument
// `out x`, `out var x`, `ref x` is the address of the variable (lv 20, val the flag).
int call_args(E *a)
{
    int n = 0, f, t, l;
    while (tk != P_RPAR) {
        if (n == MAXARG)
            fail("more than 6 arguments");
        if (tk == T_ID && peek(1) == P_COLON)
            unsupported("named arguments (name: value)");
        f = 0;
        if (tk == K_OUT)
            f = PF_OUT;
        else if (tk == K_REF)
            f = PF_REF;
        if (f) {
            next();
            if (f == PF_OUT && (tk == K_VAR || (is_type_start() && peek(1) == T_ID) ||
                                (is_type_start() && peek(1) != P_RPAR && peek(1) != P_COMMA && peek(1) != P_DOT))) {
                t = parse_type(1);
                if (tk != T_ID)
                    fail("the name of the variable expected here");
                l = add_local(tv, t, 0);    // (out var x: a variable of the block the statement is in)
                {
                    int k = new_temp();     // (declared before the statement, under its own name)
                    pending[npending - 1] = -1 - l;
                    k = k;
                }
                next();
                a[n].t = af("(int)&l_@1", astr(nm(loc[l].name)), 0, 0, 0);
                a[n].type = t;
                a[n].lv = 20;
                a[n].val = f;
                a[n].cnst = 0;
                n++;
            } else {
                E v;
                postfix_only(v);
                if (v.lv != LV_VAR)
                    fail("out and ref need a variable or a field");
                a[n].t = af("(int)&@1", v.t, 0, 0, 0);
                a[n].type = v.type;
                a[n].lv = 20;
                a[n].val = f;
                a[n].cnst = 0;
                n++;
            }
        } else {
            expression(a[n]);
            n++;
        }
        if (tk != P_RPAR)
            need(P_COMMA, ", or )");
    }
    next();
    return n;
}

int root_of(int m)                      // the member that a virtual one overrides, at the top
{
    int c = mem[m].cls, b, k, r = m, i;
    for (b = cls[c].base; b >= 0; b = cls[b].base) {
        k = -1;
        for (i = 0; i < nmem; i++)
            if (mem[i].cls == b && mem[i].name == mem[m].name && mem[i].kind == mem[m].kind && mem[i].np == mem[m].np)
                k = i;
        if (k >= 0 && (mem[k].flags & MF_VIRTUAL))
            r = k;
    }
    return r;
}

// A call of the method `name` of class c: obj is the object's text (-1 for
// static), is_base: base.Name(), which calls that very method, not the most
// derived one.
void args_call(E &e, int c, int name, int obj, int is_static, int is_base)
{
    E a[MAXARG];
    int n, m, found = -1, cc, i, txt, save = tpos;
    Param *p;
    need(P_LPAR, "(");
    n = call_args(a);
    for (cc = c; cc >= 0 && found < 0; cc = cls[cc].kind == CK_INTERFACE ? -1 : cls[cc].base)
        for (m = 0; m < nmem; m++)
            if (mem[m].cls == cc && mem[m].name == name && mem[m].kind == MK_METHOD && arg_ok(m, n, a)) {
                found = m;
                break;
            }
    if (found < 0) {
        if (find_member(c, name, 1 << MK_METHOD, 1) < 0)
            failn("no such method: ", name);
        failn("the arguments do not fit any method of this name: ", name);
    }
    m = found;
    if (is_static && !(mem[m].flags & MF_STATIC))
        failn("this needs an object (it is not static): ", name);
    for (i = n; i < mem[m].np; i++) {   // the values of the parameters that were left out
        int keep = tpos;
        p = &par[mem[m].p0 + i];
        tok_at(p->def);
        expr_to(a[i], p->type, "a default value");
        tok_at(keep);
    }
    n = mem[m].np;
    // the text: Name(obj, a, b) or the dispatch of a virtual method
    if (mem[m].flags & MF_STATIC)
        txt = af("@1(", mname(m, ""), 0, 0, 0);
    else if ((mem[m].flags & MF_VIRTUAL) && !is_base)
        txt = af("@1(@2", dispatch_name(m), obj, 0, 0);
    else
        txt = af("@1(@2", mname(m, ""), obj, 0, 0);
    for (i = 0; i < n; i++) {
        p = &par[mem[m].p0 + i];
        if (p->type == TY_BYTE && a[i].type != TY_BYTE)
            a[i].t = af("(@1)&255", a[i].t, 0, 0, 0);
        txt = afz((mem[m].flags & MF_STATIC) && i == 0 ? "@1@2" : "@1, @2", txt, a[i].t, 0, 0, txt);
    }
    txt = af("@1)", txt, 0, 0, 0);
    plain(e, txt, mem[m].type);
    save = save;
}

// ---- primary expressions ----
static void this_member(E &e, int name)         // a name that is not a variable: a member of this class or of the program
{
    int c = cur_class, m;
    for (c = cur_class; c >= 0; c = -1) {
        m = find_member(c, name, (1 << MK_FIELD) | (1 << MK_CONST) | (1 << MK_GET) | (1 << MK_SET) | (1 << MK_METHOD), 1);
        if (m >= 0) {
            int st = in_static || (mem[m].flags & MF_STATIC) || mem[m].kind == MK_CONST;
            if (in_static && !(mem[m].flags & MF_STATIC) && mem[m].kind != MK_CONST)
                failn("a static method cannot use what belongs to an object: ", name);
            member_of(e, c, name, st ? -1 : self_text(), 0);
            return;
        }
    }
    failn("there is no variable, field or method of this name: ", name);
}

static void type_ref(E &e, int c)
{
    plain(e, astr(""), 0);
    e.lv = LV_TYPE;
    e.val = c;
}

void primary(E &e)
{
    int l, c, len;
    char *s;
    e.cnst = 0;
    e.lv = LV_NONE;
    switch (tk) {
    case T_NUM:
        plain(e, anum(tv), TY_INT);
        e.cnst = 1;
        e.val = tv;
        if ((tv & 0xFFFF) == 0x8000 && 0)
            ;
        next();
        return;
    case T_CHR:
        plain(e, anum(tv), TY_CHAR);
        e.cnst = 1;
        e.val = tv;
        next();
        return;
    case T_STR:
        s = str_of(tv, &len);
        plain(e, c_string(s, len), TY_STRING);
        next();
        return;
    case T_ISTR:
        interp(e);
        return;
    case K_TRUE: case K_FALSE:
        plain(e, astr(tk == K_TRUE ? "1" : "0"), TY_BOOL);
        e.cnst = 1;
        e.val = tk == K_TRUE;
        next();
        return;
    case K_NULL:
        plain(e, astr("0"), TY_NULL);
        next();
        return;
    case K_THIS:
        if (in_static)
            fail("this, in a static method");
        plain(e, self_text(), TY_CLASS + cur_class);
        next();
        return;
    case K_BASE:
        if (in_static || cls[cur_class].base < 0)
            fail("base, where there is no class it extends");
        next();
        need(P_DOT, ".");
        if (tk != T_ID)
            fail("a name expected here");
        l = tv;
        next();
        if (tk == P_LPAR)
            args_call(e, cls[cur_class].base, l, self_text(), 0, 1);
        else
            member_of(e, cls[cur_class].base, l, self_text(), 1);
        return;
    case K_NEW:
        new_expr(e);
        return;
    case K_NAMEOF:
        next();
        need(P_LPAR, "(");
        while (tk == T_ID && peek(1) == P_DOT) {
            next();
            next();
        }
        if (tk != T_ID)
            fail("a name expected here");
        s = nm(tv);
        plain(e, c_string(s, strlen(s)), TY_STRING);
        next();
        need(P_RPAR, ")");
        return;
    case K_DEFAULT:
        next();
        if (take(P_LPAR)) {
            c = parse_type(1);
            need(P_RPAR, ")");
        } else
            c = want_type;
        plain(e, astr("0"), c ? c : TY_INT);
        if (!is_ref(e.type)) {
            e.cnst = 1;
            e.val = 0;
        }
        return;
    case K_STRING: case K_INT: case K_CHAR: case K_BOOL: case K_BYTE: case K_SHORT:
        type_ref(e, -1 - tk);          // string.Join, int.Parse, char.IsDigit ...
        next();
        return;
    case K_THROW:
        unsupported("throw as an expression");
    case P_LPAR:
        {                               // (a, b) => ...: a lambda
            int k = 1, deep = 1;
            while (deep > 0 && peek(k) != T_EOF) {
                if (peek(k) == P_LPAR)
                    deep++;
                else if (peek(k) == P_RPAR)
                    deep--;
                k++;
            }
            if (peek(k) == P_ARROW)
                unsupported("a lambda (=>)");
        }
        next();
        expression(e);
        need(P_RPAR, ")");
        e.t = af("(@1)", e.t, 0, 0, 0);
        if (e.lv == LV_VAR)
            ;
        return;
    case K_UNSUPPORTED:
        {
            char m[48];
            strcpy(m, nm(tv));
            unsupported(m);
        }
    case T_ID:
        l = find_local(tv);
        if (l >= 0) {
            if (loc[l].flags & (PF_REF | PF_OUT))
                e.t = af("(*(int*)l_@1)", astr(nm(tv)), 0, 0, 0);
            else
                e.t = af("l_@1", astr(nm(tv)), 0, 0, 0);
            e.type = loc[l].type;
            e.lv = LV_VAR;
            e.val = l;
            next();
            return;
        }
        if (cur_class >= 0 && find_member(cur_class, tv, (1 << MK_FIELD) | (1 << MK_CONST) | (1 << MK_GET) |
                                                         (1 << MK_SET) | (1 << MK_METHOD), 1) >= 0) {
            l = tv;
            next();
            this_member(e, l);
            return;
        }
        c = find_class(tv);
        if (c >= 0 || is_name(tv, "System")) {
            if (c < 0) {                    // System.Console ...
                next();
                need(P_DOT, ".");
                if (tk != T_ID)
                    fail("a name expected here");
                c = find_class(tv);
                if (c < 0) {
                    type_ref(e, -100);
                    e.a = tv;
                    next();
                    return;
                }
            }
            type_ref(e, c);
            next();
            return;
        }
        if (peek(1) == P_ARROW)
            unsupported("a lambda (=>)");
        if (peek(1) != P_DOT)
            failn("there is no variable, field or method of this name: ", tv);
        type_ref(e, -100);                  // Console, Math, Environment ...: bi.cpp knows them
        e.a = tv;
        next();
        return;
    }
    fail("an expression expected here");
}

// ---- after a primary: . [] () ++ -- ----
void postfix(E &e)
{
    int name, c, i;
    for (;;) {
        if (tk == P_DOT) {
            next();
            if (tk != T_ID)
                fail("a name expected after .");
            name = tv;
            next();
            if (e.lv == LV_TYPE) {
                if (e.val >= 0) {           // Class.Member
                    c = e.val;
                    if (cls[c].kind == CK_ENUM) {
                        i = find_member(c, name, 1 << MK_CONST, 0);
                        if (i < 0)
                            failn("no such value of the enum: ", name);
                        plain(e, anum(const_value(i)), TY_CLASS + c);
                        e.cnst = 1;
                        e.val = const_value(i);
                        e.t = anum(e.val);
                        continue;
                    }
                    if (tk == P_LPAR)
                        args_call(e, c, name, -1, 1, 0);
                    else
                        member_of(e, c, name, -1, 0);
                    continue;
                }
                if (!builtin_static(e, name))
                    failn("no such thing in csc's library: ", name);
                continue;
            }
            if (is_class(e.type)) {
                c = e.type - TY_CLASS;
                if (strcmp(at_(e.t), "self")) {
                    use_rt("rt_nn");
                    e.t = af("rt_nn(@1)", e.t, 0, 0, 0);
                }
                if (tk == P_LPAR && find_member(c, name, 1 << MK_METHOD, 1) >= 0)
                    args_call(e, c, name, e.t, 0, 0);
                else
                    member_of(e, c, name, e.t, 0);
                continue;
            }
            if (!builtin_member(e, name)) {
                char m[60];
                strcpy(m, "no such member of ");
                type_name(e.type, m + strlen(m));
                strcat(m, ": ");
                strcat(m, nm(name));
                fail(m);
            }
            continue;
        }
        if (tk == P_LBRACK) {
            E ix;
            int k = tkind(e.type);
            next();
            if (k == CT_DICTS || k == CT_DICTI) {
                expr_to(ix, k == CT_DICTS ? TY_STRING : TY_INT, "a key");
                need(P_RBRACK, "]");
                use_rt("rt_dget");
                e.a = e.t;
                e.b = ix.t;
                e.t = af("rt_dget(@1, @2)", e.a, e.b, 0, 0);
                e.type = telem(e.type);
                e.lv = LV_DICT;
                e.cnst = 0;
                continue;
            }
            expr_to(ix, TY_INT, "an index");
            need(P_RBRACK, "]");
            if (k == CT_ARRAY) {
                use_rt("rt_ix");
                e.t = af("((int*)@1)[rt_ix(@1, @2)]", e.t, ix.t, 0, 0);
                e.type = telem(e.type);
                e.lv = LV_VAR;
            } else if (k == CT_LIST) {
                use_rt("rt_lget");
                e.a = e.t;
                e.b = ix.t;
                e.t = af("rt_lget(@1, @2)", e.a, e.b, 0, 0);
                e.type = telem(e.type);
                e.lv = LV_LIST;
            } else if (e.type == TY_STRING) {
                use_rt("rt_sch");
                e.t = af("rt_sch(@1, @2)", e.t, ix.t, 0, 0);
                e.type = TY_CHAR;
                e.lv = LV_STRIDX;
            } else if (e.type == TY_SB) {
                use_rt("rt_sbch");
                e.t = af("rt_sbch(@1, @2)", e.t, ix.t, 0, 0);
                e.type = TY_CHAR;
                e.lv = LV_NONE;
            } else
                fail("[] on something that is not an array, a list, a dictionary or a string");
            e.cnst = 0;
            continue;
        }
        if (tk == P_LPAR && e.lv == LV_TYPE)
            failn("not a method: ", e.a);
        if (tk == P_INC || tk == P_DEC) {
            e.t = incdec(e, tk == P_INC, 1);
            next();
            continue;
        }
        return;
    }
}

// x++ or ++x (post: 1 for x++) on what can be assigned to
int incdec(E &e, int up, int post)
{
    int one = astr(up ? "+ 1" : "- 1");
    if (!is_intlike(e.type))
        fail("++ and -- need a number");
    if (e.lv == LV_VAR) {
        if (e.type == TY_BYTE)
            return af("(@1 = (@1 @2) & 255)", e.t, one, 0, 0);
        return af(post ? "@1@2" : "@2@1", e.t, astr(up ? "++" : "--"), 0, 0);
    }
    if (e.lv == LV_LIST) {
        use_rt("rt_lset");
        return af("rt_lset(@1, @2, rt_lget(@1, @2) @3)", e.a, e.b, one, 0);
    }
    if (e.lv == LV_DICT) {
        use_rt("rt_dset");
        return af("rt_dset(@1, @2, rt_dget(@1, @2) @3)", e.a, e.b, one, 0);
    }
    if (e.lv == LV_PROP && e.m >= 0)
        return af("@1(@2, @3 @4)", setter_name(e.m), e.a, e.t, one);
    fail("++ and -- need a variable, a field or an element");
    return 0;
}

// ---- unary ----
void unary(E &e)
{
    int op = tk, t, save;
    switch (tk) {
    case P_SUB:
        next();
        if (tk == T_NUM && (tv & 0xFFFF) == 0x8000) {
            next();
            plain(e, astr("(-32767-1)"), TY_INT);
            e.cnst = 1;
            e.val = -32768;
            postfix(e);
            return;
        }
        unary(e);
        need_int(e, "-");
        if (e.cnst) {
            e.val = -e.val;
            e.t = anum(e.val);
            if (e.val < 0)
                e.t = af("(@1)", e.t, 0, 0, 0);
        } else
            e.t = af("(-@1)", e.t, 0, 0, 0);
        e.type = TY_INT;
        e.lv = LV_NONE;
        return;
    case P_ADD:
        next();
        unary(e);
        need_int(e, "+");
        e.type = TY_INT;
        return;
    case P_NOT:
        next();
        unary(e);
        need_bool(e);
        e.t = af("(!@1)", e.t, 0, 0, 0);
        if (e.cnst)
            e.val = !e.val;
        e.lv = LV_NONE;
        return;
    case P_COM:
        next();
        unary(e);
        need_int(e, "~");
        e.t = af("(~@1)", e.t, 0, 0, 0);
        if (e.cnst)
            e.val = ~e.val;
        e.type = TY_INT;
        e.lv = LV_NONE;
        return;
    case P_INC: case P_DEC:
        next();
        unary(e);
        e.t = incdec(e, op == P_INC, 0);
        e.lv = LV_NONE;
        e.cnst = 0;
        return;
    case P_LPAR:                        // a cast?
        save = tpos;
        next();
        if (is_type_start() && (tk != T_ID || peek(1) == P_RPAR || peek(1) == P_LBRACK || peek(1) == P_LT ||
                                peek(1) == P_DOT)) {
            t = parse_type(0);
            if (t && tk == P_RPAR) {
                int nk = peek(1);
                if (nk != P_ADD && nk != P_SUB && nk != P_MUL && nk != P_DIV && nk != P_RPAR && nk != P_SEMI &&
                    nk != P_COMMA && nk != P_EQ && nk != P_NE && nk != P_LT && nk != P_GT && nk != P_QUEST &&
                    nk != P_COLON && nk != P_RBRACK && nk != P_AND && nk != P_OR && nk != P_LAND && nk != P_LOR &&
                    nk != P_DOT) {
                    next();
                    unary(e);
                    cast(e, t);
                    return;
                }
                if (nk == P_SUB || nk == P_ADD) {   // (int)-x is a cast; (a)-x would be a subtraction, but a is a type here
                    next();
                    unary(e);
                    cast(e, t);
                    return;
                }
            }
        }
        tok_at(save);
        break;
    }
    primary(e);
    postfix(e);
}

void cast(E &e, int t)                  // (t)e
{
    if (t == e.type)
        return;
    if (is_intlike(t) && is_intlike(e.type)) {
        if (t == TY_BYTE) {
            e.t = af("((@1) & 255)", e.t, 0, 0, 0);
            if (e.cnst)
                e.val &= 255;
        } else if (t == TY_CHAR && e.type != TY_BYTE && !e.cnst)
            e.t = af("((@1) & 255)", e.t, 0, 0, 0);     // (a char is a byte of a string here)
        else if (t == TY_CHAR && e.cnst)
            e.val &= 255;
        e.type = t;
        e.lv = LV_NONE;
        return;
    }
    if (is_class(t) && (is_class(e.type) || e.type == TY_NULL)) {
        if (e.type != TY_NULL && !assignable(t, e.type)) {     // down: checked
            use_rt("rt_cast");
            e.t = af("rt_cast(@1, @2)", e.t, anum(t - TY_CLASS + 1), 0, 0);
        }
        e.type = t;
        e.lv = LV_NONE;
        return;
    }
    if (assignable(t, e.type)) {
        e.type = t;
        return;
    }
    type_error(t, e.type, "a cast");
}

// ---- binary operators, by precedence ----
static int prec_of(int k)
{
    switch (k) {
    case P_COAL: return 1;
    case P_LOR: return 2;
    case P_LAND: return 3;
    case P_OR: return 4;
    case P_XOR: return 5;
    case P_AND: return 6;
    case P_EQ: case P_NE: return 7;
    case P_LT: case P_GT: case P_LE: case P_GE: case K_IS: case K_AS: return 8;
    case P_SHL: return 9;
    case P_ADD: case P_SUB: return 10;
    case P_MUL: case P_DIV: case P_MOD: return 11;
    }
    return 0;
}

static const char *op_text(int k)
{
    switch (k) {
    case P_LOR: return "||";
    case P_LAND: return "&&";
    case P_OR: return "|";
    case P_XOR: return "^";
    case P_AND: return "&";
    case P_EQ: return "==";
    case P_NE: return "!=";
    case P_LT: return "<";
    case P_GT: return ">";
    case P_LE: return "<=";
    case P_GE: return ">=";
    case P_SHL: return "<<";
    case P_SHR: return ">>";
    case P_ADD: return "+";
    case P_SUB: return "-";
    case P_MUL: return "*";
    case P_DIV: return "/";
    case P_MOD: return "%";
    }
    return "?";
}

static int fold(int op, int a, int b)
{
    switch (op) {
    case P_LOR: return a || b;
    case P_LAND: return a && b;
    case P_OR: return a | b;
    case P_XOR: return a ^ b;
    case P_AND: return a & b;
    case P_EQ: return a == b;
    case P_NE: return a != b;
    case P_LT: return a < b;
    case P_GT: return a > b;
    case P_LE: return a <= b;
    case P_GE: return a >= b;
    case P_SHL: return (short)(a << b);
    case P_SHR: return a >> b;
    case P_ADD: return (short)(a + b);
    case P_SUB: return (short)(a - b);
    case P_MUL: return (short)(a * b);
    case P_DIV: return a / b;
    case P_MOD: return a % b;
    }
    return 0;
}

// a + b with one of them a string: a new string. A piece that was made for
// this (a number written out, a string just joined) is freed once it is in.
int concat(E &a, E &b)
{
    int x = to_string(a), fx = temp_string || a.lv == 30, y = to_string(b), fy = temp_string;
    use_rt("rt_cat");
    return af("rt_cat(@1, @2, @3)", x, y, anum(fx + 2 * fy), 0);
}

void binary(E &e, int prec)             // operators of this precedence and above
{
    int op, p, t;
    E r;
    unary(e);
    for (;;) {
        op = tk;
        if (op == P_GT && peek(1) == P_GT)  // (the lexer writes >> as two >)
            op = P_SHR;
        p = op == P_SHR ? 9 : prec_of(op);
        if (!p || p < prec)
            return;
        next();
        if (op == P_SHR)
            next();
        if (op == K_IS) {
            t = parse_type(1);
            if (!is_class(t) || cls[t - TY_CLASS].kind == CK_INTERFACE)
                unsupported("is with a type that is not a class");
            use_rt("rt_is");
            if (tk == T_ID) {               // x is Circle c
                int l = add_local(tv, t, 0);
                int k = new_temp();
                pending[npending - 1] = -1 - l;
                k = k;
                next();
                e.t = af("(rt_is(@1, @2) && ((l_@3 = @1), 1))", e.t, anum(t - TY_CLASS + 1), astr(nm(loc[l].name)), 0);
            } else
                e.t = af("rt_is(@1, @2)", e.t, anum(t - TY_CLASS + 1), 0, 0);
            e.type = TY_BOOL;
            e.lv = LV_NONE;
            e.cnst = 0;
            continue;
        }
        if (op == K_AS) {
            t = parse_type(1);
            if (!is_class(t) || cls[t - TY_CLASS].kind == CK_INTERFACE)
                unsupported("as with a type that is not a class");
            use_rt("rt_as");
            e.t = af("rt_as(@1, @2)", e.t, anum(t - TY_CLASS + 1), 0, 0);
            e.type = t;
            e.lv = LV_NONE;
            continue;
        }
        if (op == P_COAL) {                 // a ?? b
            int k;
            binary(r, p);                   // (?? goes to the right, but a ?? b ?? c comes out the same)
            if (!is_ref(e.type))
                fail("?? needs something that may be null");
            k = new_temp();
            e.t = af("((@1 = @2) ? @1 : @3)", tname(k), e.t, r.t, 0);
            if (e.type == TY_NULL)
                e.type = r.type;
            e.lv = LV_NONE;
            continue;
        }
        binary(r, p + 1);
        if ((op == P_ADD) && (e.type == TY_STRING || r.type == TY_STRING)) {
            int floor = e.t;
            e.t = concat(e, r);
            e.t = afz("@1", e.t, 0, 0, 0, floor);
            e.type = TY_STRING;
            e.lv = 30;                      // (a new string: the next + may free it)
            e.cnst = 0;
            continue;
        }
        if (op == P_EQ || op == P_NE) {
            if ((e.type == TY_STRING || e.type == TY_NULL) && (r.type == TY_STRING || r.type == TY_NULL) &&
                !(e.type == TY_NULL || r.type == TY_NULL)) {
                use_rt("rt_seq");
                e.t = af(op == P_EQ ? "rt_seq(@1, @2)" : "(!rt_seq(@1, @2))", e.t, r.t, 0, 0);
            } else {
                if (!(assignable(e.type, r.type) || assignable(r.type, e.type) ||
                      (is_intlike(e.type) && is_intlike(r.type))))
                    type_error(e.type, r.type, "a comparison");
                e.t = af("(@1 @2 @3)", e.t, astr(op_text(op)), r.t, 0);
            }
            if (e.cnst && r.cnst)
                e.val = fold(op, e.val, r.val);
            else
                e.cnst = 0;
            e.type = TY_BOOL;
            e.lv = LV_NONE;
            continue;
        }
        if (op == P_LAND || op == P_LOR) {
            need_bool(e);
            need_bool(r);
            e.t = af("(@1 @2 @3)", e.t, astr(op_text(op)), r.t, 0);
            e.cnst = e.cnst && r.cnst;
            if (e.cnst)
                e.val = fold(op, e.val, r.val);
            e.lv = LV_NONE;
            continue;
        }
        if ((op == P_AND || op == P_OR || op == P_XOR) && e.type == TY_BOOL && r.type == TY_BOOL) {
            e.t = af("(@1 @2 @3)", e.t, astr(op_text(op)), r.t, 0);
            e.cnst = e.cnst && r.cnst;
            if (e.cnst)
                e.val = fold(op, e.val, r.val);
            e.lv = LV_NONE;
            continue;
        }
        need_int(e, op_text(op));
        need_int(r, op_text(op));
        if ((op == P_DIV || op == P_MOD) && !(r.cnst && r.val)) {
            use_rt(op == P_DIV ? "rt_div" : "rt_mod");
            e.t = af(op == P_DIV ? "rt_div(@1, @2)" : "rt_mod(@1, @2)", e.t, r.t, 0, 0);
            e.cnst = 0;
        } else {
            if (e.cnst && r.cnst)
                e.val = fold(op, e.val, r.val);
            else
                e.cnst = 0;
            e.t = e.cnst ? (e.val < 0 ? af("(@1)", anum(e.val), 0, 0, 0) : anum(e.val))
                         : afz("(@1 @2 @3)", e.t, astr(op_text(op)), r.t, 0, e.t);
        }
        if (op >= P_LT && op <= P_GE)
            e.type = TY_BOOL;
        else if ((op == P_AND || op == P_OR || op == P_XOR) && is_enum(e.type) && e.type == r.type)
            ;                               // flags of an enum stay the enum
        else
            e.type = TY_INT;
        e.lv = LV_NONE;
    }
}

// ---- ?: and assignment ----
static void conditional(E &e)
{
    E a, b;
    binary(e, 1);
    if (tk != P_QUEST)
        return;
    next();
    need_bool(e);
    expression(a);
    need(P_COLON, ":");
    conditional(b);
    if (a.type == TY_NULL)
        a.type = b.type;
    if (b.type == TY_NULL)
        b.type = a.type;
    if (!assignable(a.type, b.type) && !assignable(b.type, a.type) && !(is_intlike(a.type) && is_intlike(b.type)))
        type_error(a.type, b.type, "the two sides of ?:");
    e.t = af("(@1 ? @2 : @3)", e.t, a.t, b.t, 0);
    e.type = assignable(a.type, b.type) ? a.type : b.type;
    if (e.cnst && a.cnst && b.cnst)
        e.val = e.val ? a.val : b.val;
    else
        e.cnst = 0;
    e.lv = LV_NONE;
}

int setter_name(int m)
{
    if (mem[m].flags & MF_VIRTUAL)
        return dispatch_name(m);
    return mname(m, "set_");
}

static int assign_text(E &e, int value)         // e = value, by the kind of e
{
    switch (e.lv) {
    case LV_VAR:
        return af("(@1 = @2)", e.t, value, 0, 0);
    case LV_LIST:
        use_rt("rt_lset");
        return af("rt_lset(@1, @2, @3)", e.a, e.b, value, 0);
    case LV_DICT:
        use_rt("rt_dset");
        return af("rt_dset(@1, @2, @3)", e.a, e.b, value, 0);
    case LV_PROP:
        if (e.m < 0)
            fail("this property has no set");
        if (mem[e.m].flags & MF_STATIC)
            return af("@1(@2)", setter_name(e.m), value, 0, 0);
        return af("@1(@2, @3)", setter_name(e.m), e.a, value, 0);
    case LV_STRIDX:
        fail("a string cannot be changed: make a new one (or use a StringBuilder or a char[])");
    }
    fail("this cannot be assigned to");
    return 0;
}

void expression(E &e)
{
    int op, rt, t;
    E r;
    conditional(e);
    op = tk;
    if (op == P_ASSIGN) {
        next();
        if (e.lv == LV_VAR && e.type >= 0 && 0)
            ;
        expr_to(r, e.type, "an assignment");
        t = r.t;
        if (e.type == TY_BYTE && r.type != TY_BYTE)
            t = af("(@1) & 255", t, 0, 0, 0);
        e.t = assign_text(e, t);
        e.lv = LV_NONE;
        e.cnst = 0;
        return;
    }
    if (op < P_ADDA || op > P_COALA)
        return;
    next();
    if (op == P_COALA) {
        expr_to(r, e.type, "??=");
        e.t = assign_text(e, af("(@1 ? @1 : @2)", e.t, r.t, 0, 0));
        e.lv = LV_NONE;
        return;
    }
    expression(r);
    if (op == P_ADDA && e.type == TY_STRING) {
        e.lv = e.lv == 30 ? LV_NONE : e.lv;
        {
            E l = e;
            l.lv = LV_NONE;
            t = concat(l, r);
        }
        e.t = assign_text(e, t);
        e.lv = LV_NONE;
        return;
    }
    if (e.type == TY_BOOL && r.type == TY_BOOL && (op == P_ANDA || op == P_ORA || op == P_XORA))
        ;
    else {
        need_int(e, "op=");
        need_int(r, "op=");
    }
    rt = op == P_ADDA ? P_ADD : op == P_SUBA ? P_SUB : op == P_MULA ? P_MUL : op == P_DIVA ? P_DIV : op == P_MODA ? P_MOD :
         op == P_ANDA ? P_AND : op == P_ORA ? P_OR : op == P_XORA ? P_XOR : op == P_SHLA ? P_SHL : P_SHR;
    if (rt == P_DIV || rt == P_MOD) {
        use_rt(rt == P_DIV ? "rt_div" : "rt_mod");
        t = af(rt == P_DIV ? "rt_div(@1, @2)" : "rt_mod(@1, @2)", e.t, r.t, 0, 0);
    } else
        t = af("(@1 @2 @3)", e.t, astr(op_text(rt)), r.t, 0);
    if (e.type == TY_BYTE)
        t = af("(@1 & 255)", t, 0, 0, 0);
    if (e.lv == LV_VAR && e.type != TY_BYTE && rt != P_DIV && rt != P_MOD)
        e.t = af("(@1 @2= @3)", e.t, astr(op_text(rt)), r.t, 0);
    else
        e.t = assign_text(e, t);
    e.lv = LV_NONE;
    e.cnst = 0;
}

// An expression with nothing but postfix operators: what out and ref take.
void postfix_only(E &e)
{
    primary(e);
    postfix(e);
}
