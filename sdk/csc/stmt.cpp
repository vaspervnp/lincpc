// stmt.cpp - statements, and the bodies of methods.
//
// A statement is read whole before its C++ is written: the temporaries its
// expressions need are declared in front of it (flush_temps), and the C++
// of its parts is in the arena until then. A statement that holds others
// (if, while, for) writes its head, and the statements inside it write
// themselves after it.
#include "csc.h"

int af(const char *pat, int a, int b, int c, int d);
int anum(int v);
int tname(int n);
int mname(int m, const char *what);
int write_text(E &e);
extern int pending[];
extern int npending;
extern int program_class, top_pos;
extern int temp_string;
int ret_type;                           // what the method being translated returns
int in_main;                            // the statements of main(): return ends the program
int loop_depth, switch_depth;

static void end_scope(int d)            // the variables of deeper blocks are out of sight
{
    while (nloc > 0 && loc[nloc - 1].depth > d)
        nloc--;
}

static void write_line(int t)           // a C++ statement: the temporaries it needs, then itself
{
    flush_temps();
    outs(at_(t));
    outs(";\n");
}

static void cond(E &e)                  // ( a condition )
{
    need(P_LPAR, "(");
    expr_to(e, TY_BOOL, "a condition");
    need(P_RPAR, ")");
}

static void sub_statement()             // the statement inside an if, a loop: always in braces in the C++
{
    int keep = nloc;
    depth++;
    outs("{\n");
    statement();
    outs("}\n");
    depth--;
    end_scope(depth);
    nloc = keep < nloc ? keep : nloc;
}

void block()                            // { statements }
{
    need(P_LBRACE, "{");
    depth++;
    outs("{\n");
    while (tk != P_RBRACE) {
        if (tk == T_EOF)
            fail("} expected");
        statement();
    }
    next();
    outs("}\n");
    depth--;
    end_scope(depth);
}

// int x = 1, y; var s = "a"; int[] a = { 1, 2 };
static void declaration(int type)
{
    E e;
    int l, t;
    for (;;) {
        if (tk != T_ID)
            fail("the name of a variable expected here");
        int name = tv;
        next();
        if (take(P_ASSIGN)) {
            if (tk == P_LBRACE && tkind(type) == CT_ARRAY) {
                int tmp = new_temp();
                e.t = elements_array(type, tmp);
                e.type = type;
            } else {
                expr_to(e, type == TY_VAR ? 0 : type, "the value of a variable");
                if (type == TY_VAR) {
                    if (e.type == TY_NULL || e.type == TY_VOID)
                        fail("var needs a value whose type is clear");
                    type = e.type;
                }
            }
            t = e.t;
            if (type == TY_BYTE && e.type != TY_BYTE)
                t = af("(@1) & 255", t, 0, 0, 0);
            l = add_local(name, type, 0);
            flush_temps();
            outs("int l_");
            outs(nm(loc[l].name));
            outs(" = ");
            outs(at_(t));
            outs(";\n");
        } else {
            if (type == TY_VAR)
                fail("var needs a value");
            l = add_local(name, type, 0);
            flush_temps();
            outs("int l_");
            outs(nm(loc[l].name));
            outs(" = 0;\n");
        }
        if (!take(P_COMMA))
            break;
    }
    need(P_SEMI, ";");
}

static int is_declaration()             // what is here begins with a type and a name
{
    int save = tpos, t, r = 0;
    if (tk == K_CONST) {
        next();
        save = tpos;
    }
    if (!is_type_start())
        return 0;
    t = parse_type(0);
    if (t && tk == T_ID && (peek(1) == P_ASSIGN || peek(1) == P_SEMI || peek(1) == P_COMMA))
        r = 1;
    tok_at(save);
    return r;
}

static int is_local_function()          // static int F(...) { inside the top-level statements
{
    int save = tpos, t, r = 0;
    while (tk == K_STATIC)
        next();
    if (is_type_start() && (t = parse_type(0)) != 0 && tk == T_ID && peek(1) == P_LPAR)
        r = 1;
    tok_at(save);
    return r;
}

static void skip_local_function()
{
    int deep = 0;
    while (tk != P_LBRACE && tk != P_ARROW)
        next();
    if (tk == P_ARROW) {
        while (tk != P_SEMI)
            next();
        next();
        return;
    }
    do {
        if (tk == P_LBRACE)
            deep++;
        else if (tk == P_RBRACE)
            deep--;
        next();
    } while (deep > 0);
}

static void foreach_()
{
    E coll;
    int type, name, k, tc, ti, tn, el, l;
    char b[8];
    next();
    need(P_LPAR, "(");
    if (tk == K_VAR && peek(1) == P_LPAR)
        unsupported("foreach (var (a, b) in ...)");
    type = parse_type(1);
    if (tk != T_ID)
        fail("the name of a variable expected here");
    name = tv;
    next();
    need(K_IN, "in");
    expression(coll);
    need(P_RPAR, ")");
    k = tkind(coll.type);
    tc = new_temp();
    ti = new_temp();
    tn = new_temp();
    flush_temps();
    depth++;
    outs("{\n");
    outs(at_(af("t@1 = @2;\n", anum(tc), coll.t, 0, 0)));
    b[0] = 0;
    if (k == CT_ARRAY) {
        use_rt("rt_alen");
        el = telem(coll.type);
        outs(at_(af("t@1 = rt_alen(t@2);\nfor (t@3 = 0; t@3 < t@1; t@3++) {\n", anum(tn), anum(tc), anum(ti), 0)));
    } else if (coll.type == TY_STRING) {
        use_rt("rt_slen");
        el = TY_CHAR;
        outs(at_(af("t@1 = rt_slen(t@2);\nfor (t@3 = 0; t@3 < t@1; t@3++) {\n", anum(tn), anum(tc), anum(ti), 0)));
    } else if (k == CT_LIST || k == CT_DICTS || k == CT_DICTI) {
        use_rt("rt_lcount");
        el = telem(coll.type);
        outs(at_(af("for (t@1 = 0; t@1 < rt_lcount(t@2); t@1++) {\n", anum(ti), anum(tc), 0, 0)));
    } else {
        fail("foreach over something that is not an array, a list, a dictionary or a string");
        el = 0;
    }
    if (k == CT_DICTS || k == CT_DICTI) {       // the variable is the index; .Key and .Value read the dictionary
        if (type != TY_VAR)
            unsupported("foreach over a dictionary with a type other than var");
        l = add_local(name, mk_type(k == CT_DICTS ? 5 : 6, el), 0);
        loc[l].aux = tc;
        outs(at_(af("int l_@1 = t@2;\n", astr(nm(name)), anum(ti), 0, 0)));
    } else {
        if (type == TY_VAR)
            type = el;
        else if (!assignable(type, el) && !(type == TY_INT && is_intlike(el)))
            type_error(type, el, "the variable of a foreach");
        l = add_local(name, type, 0);
        if (k == CT_ARRAY)
            outs(at_(af("int l_@1 = ((int*)t@2)[t@3];\n", astr(nm(name)), anum(tc), anum(ti), 0)));
        else if (k == CT_LIST)
            outs(at_(af("int l_@1 = ((int*)((int*)t@2)[2])[t@3];\n", astr(nm(name)), anum(tc), anum(ti), 0)));
        else
            outs(at_(af("int l_@1 = ((char*)t@2)[t@3];\n", astr(nm(name)), anum(tc), anum(ti), 0)));
    }
    loop_depth++;
    sub_statement();
    loop_depth--;
    outs("}\n}\n");
    depth--;
    end_scope(depth);
}

// switch: on a number, a char or an enum a switch of C++; on a string the
// same, on the number of the case that matches (0: none).
static void switch_()
{
    E sel;
    int str, save, n, t, v, deep, seen_default;
    next();
    need(P_LPAR, "(");
    expression(sel);
    need(P_RPAR, ")");
    str = sel.type == TY_STRING;
    if (!str && !is_intlike(sel.type) && sel.type != TY_BOOL)
        unsupported("switch on something that is not a number, a char, a string or an enum");
    if (str) {                          // the case labels first, to know what to compare with
        int tmp = new_temp(), chain = -1, keep;
        save = tpos;
        need(P_LBRACE, "{");
        n = 0;
        deep = 0;
        while (!(deep == 0 && tk == P_RBRACE)) {
            if (tk == T_EOF)
                fail("} expected");
            if (deep == 0 && tk == K_CASE) {
                E c;
                next();
                expr_to(c, TY_STRING, "a case");
                need(P_COLON, ":");
                n++;
                keep = af("rt_seq(t@1, @2) ? @3 : ", anum(tmp), c.t, anum(n), 0);
                chain = chain < 0 ? keep : af("@1@2", chain, keep, 0, 0);
                continue;
            }
            if (tk == P_LBRACE || tk == P_LPAR)
                deep++;
            else if (tk == P_RBRACE || tk == P_RPAR)
                deep--;
            next();
        }
        use_rt("rt_seq");
        tok_at(save);
        t = af("(t@1 = @2, @3 0)", anum(tmp), sel.t, chain < 0 ? astr("") : chain, 0);
    } else
        t = sel.t;
    flush_temps();
    outs("switch (");
    outs(at_(t));
    outs(") {\n");
    need(P_LBRACE, "{");
    n = 0;
    seen_default = 0;
    switch_depth++;
    depth++;
    while (tk != P_RBRACE) {
        if (tk == K_CASE) {
            next();
            if (str) {
                E c;
                expr_to(c, TY_STRING, "a case");
                n++;
                outs("case ");
                outi(n);
            } else {
                if (!constant_int(&v))
                    unsupported("a case that is not a constant (patterns, when)");
                outs("case ");
                outi(v);
            }
            if (tk == T_ID && is_name(tv, "when"))
                unsupported("case ... when");
            need(P_COLON, ":");
            outs(":\n");
            continue;
        }
        if (tk == K_DEFAULT) {
            next();
            need(P_COLON, ":");
            outs("default:\n");
            seen_default = 1;
            continue;
        }
        if (tk == T_EOF)
            fail("} expected");
        statement();
    }
    next();
    outs("}\n");
    depth--;
    end_scope(depth);
    switch_depth--;
    seen_default = seen_default;
}

// throw new SomeException("text"): nothing catches it in a program of csc,
// so it ends the program with what .NET says about such an exception.
static void throw_()
{
    E m;
    int name, t;
    char full[64];
    next();
    if (tk == P_SEMI)
        unsupported("throw; (there is no catch)");
    need(K_NEW, "new");
    while (tk == T_ID && peek(1) == P_DOT && (is_name(tv, "System") || is_name(tv, "Collections") || is_name(tv, "Generic") ||
                                              is_name(tv, "IO"))) {
        next();
        next();
    }
    if (tk != T_ID)
        fail("an exception expected here");
    name = tv;
    next();
    strcpy(full, is_name(name, "KeyNotFoundException") ? "System.Collections.Generic." : "System.");
    strcat(full, nm(name));
    need(P_LPAR, "(");
    if (tk == P_RPAR) {
        t = af("rt_throw(@1, @2)", c_string(full, strlen(full)), af("(int)\"Exception of type '@1' was thrown.\"",
                                                                    astr(full), 0, 0, 0), 0, 0);
    } else {
        expr_to(m, TY_STRING, "the message of an exception");
        t = af("rt_throw(@1, @2)", c_string(full, strlen(full)), m.t, 0, 0);
        if (tk == P_COMMA)
            unsupported("an exception with more than its message");
    }
    need(P_RPAR, ")");
    need(P_SEMI, ";");
    use_rt("rt_core");
    write_line(t);
}

void statement()
{
    line_mark(line);
    statement_();
    line_mark(0);
}

void statement_()
{
    E e;
    int keep = atop, t, save;
    switch (tk) {
    case P_LBRACE:
        block();
        break;
    case P_SEMI:
        next();
        break;
    case K_IF:
        next();
        cond(e);
        flush_temps();
        outs("if (");
        outs(at_(e.t));
        outs(") ");
        atop = keep;
        sub_statement();
        if (take(K_ELSE)) {
            outs("else ");
            sub_statement();
        }
        break;
    case K_WHILE:
        next();
        cond(e);
        flush_temps();
        outs("while (");
        outs(at_(e.t));
        outs(") ");
        atop = keep;
        loop_depth++;
        sub_statement();
        loop_depth--;
        break;
    case K_DO:
        next();
        outs("do ");
        loop_depth++;
        sub_statement();
        loop_depth--;
        need(K_WHILE, "while");
        cond(e);
        need(P_SEMI, ";");
        if (npending)
            fail("the condition of this do-while is too complex for csc: compute it into a variable");
        outs("while (");
        outs(at_(e.t));
        outs(");\n");
        break;
    case K_FOR:
        next();
        need(P_LPAR, "(");
        depth++;
        outs("{\n");
        if (tk != P_SEMI) {             // the start: a declaration, or expressions
            if (is_declaration()) {
                t = parse_type(1);
                declaration(t);
            } else {
                for (;;) {
                    expression(e);
                    write_line(e.t);
                    if (!take(P_COMMA))
                        break;
                }
                need(P_SEMI, ";");
            }
        } else
            next();
        {
            E c;
            int step = -1;
            if (tk != P_SEMI)
                expr_to(c, TY_BOOL, "the condition of for");
            else
                c.t = astr("1");
            need(P_SEMI, ";");
            while (tk != P_RPAR) {
                expression(e);
                step = step < 0 ? e.t : af("@1, @2", step, e.t, 0, 0);
                if (!take(P_COMMA))
                    break;
            }
            need(P_RPAR, ")");
            flush_temps();
            outs("for (; ");
            outs(at_(c.t));
            outs("; ");
            if (step >= 0)
                outs(at_(step));
            outs(") ");
        }
        loop_depth++;
        sub_statement();
        loop_depth--;
        outs("}\n");
        depth--;
        end_scope(depth);
        break;
    case K_FOREACH:
        foreach_();
        break;
    case K_SWITCH:
        switch_();
        break;
    case K_BREAK:
        next();
        need(P_SEMI, ";");
        if (!loop_depth && !switch_depth)
            fail("break outside a loop or a switch");
        outs("break;\n");
        break;
    case K_CONTINUE:
        next();
        need(P_SEMI, ";");
        if (!loop_depth)
            fail("continue outside a loop");
        outs("continue;\n");
        break;
    case K_RETURN:
        next();
        if (tk == P_SEMI) {
            if (ret_type != TY_VOID)
                fail("return needs a value here");
            next();
            outs(in_main ? "return rt_end(0);\n" : "return 0;\n");
            break;
        }
        if (ret_type == TY_VOID && !in_main)
            fail("a void method returns no value");
        expr_to(e, in_main ? TY_INT : ret_type, "the value of return");
        need(P_SEMI, ";");
        t = e.t;
        if (ret_type == TY_BYTE && e.type != TY_BYTE)
            t = af("(@1) & 255", t, 0, 0, 0);
        write_line(af(in_main ? "return rt_end(@1)" : "return @1", t, 0, 0, 0));
        break;
    case K_THROW:
        throw_();
        break;
    case K_CONST:
        next();
        t = parse_type(1);
        declaration(t);
        break;
    case K_USING:
        unsupported("using as a statement");
    case K_UNSUPPORTED:
        {
            char m[48];
            strcpy(m, nm(tv));
            unsupported(m);
        }
    default:
        if (in_main && cur_class == program_class && depth == 1 && is_local_function()) {
            skip_local_function();
            break;
        }
        if (is_declaration()) {
            t = parse_type(1);
            declaration(t);
            break;
        }
        if (tk == T_ID && peek(1) == P_COLON)
            unsupported("labels");
        save = tpos;
        expression(e);
        need(P_SEMI, ";");
        save = save;
        write_line(e.t);
        break;
    }
    atop = keep;
}

// ---- bodies ----
static void head(int m, const char *what)       // int Class__name(int self, int l_a, ...) {
{
    int i;
    Param *p;
    outs("int ");
    outs(at_(mname(m, what)));
    outs("(");
    if (!(mem[m].flags & MF_STATIC)) {
        outs("int self");
        if (mem[m].np || mem[m].kind == MK_SET)
            outs(", ");
    }
    for (i = 0; i < mem[m].np; i++) {
        p = &par[mem[m].p0 + i];
        add_local(p->name, p->type, p->flags);
        outs("int l_");
        outs(nm(p->name));
        if (i + 1 < mem[m].np)
            outs(", ");
    }
    if (mem[m].kind == MK_SET) {
        int g = find_member(mem[m].cls, mem[m].name, 1 << MK_GET, 1);
        add_local(intern("value", 5), g >= 0 ? mem[g].type : TY_INT, 0);
        outs("int l_value");
    }
    outs(")\n{\n");
}

static void begin(int m)
{
    cur_class = mem[m].cls;
    cur_member = m;
    in_static = (mem[m].flags & MF_STATIC) != 0;
    nloc = 0;
    depth = 1;
    npending = 0;
    loop_depth = switch_depth = 0;
    in_main = 0;
}

static void body_of(int m)              // the block, or => expression;
{
    E e;
    int keep = atop;
    tok_at(mem[m].pos);
    if (mem[m].flags & MF_ARROW) {
        line_mark(line);                // (its line for the map, as a statement has)
        if (ret_type == TY_VOID) {
            expression(e);
            write_line(e.t);
        } else {
            expr_to(e, ret_type, "the value of =>");
            write_line(af("return @1", e.t, 0, 0, 0));
        }
        line_mark(0);
        atop = keep;
        return;
    }
    need(P_LBRACE, "{");
    while (tk != P_RBRACE) {
        if (tk == T_EOF)
            fail("} expected");
        statement();
    }
}

void method_body(int m)                 // a method, a getter or a setter
{
    begin(m);
    ret_type = mem[m].kind == MK_GET ? mem[m].type : mem[m].kind == MK_SET ? TY_VOID : mem[m].type;
    head(m, mem[m].kind == MK_GET ? "get_" : mem[m].kind == MK_SET ? "set_" : "");
    body_of(m);
    outs("return 0;\n}\n");
}

// A constructor (m), or the one a class without constructors has (m -1):
//   Class__new(args): a new object, given to Class__init
//   Class__init(self, args): the fields' first values, the constructor of
//   the class it extends, the body. (base(...) and this(...) say which.)
static int base_init(int b, int pos, int *text) // the call of the base class's constructor
{
    E a[6];
    int n = 0, m, i, k, found = -1;
    Param *p;
    if (pos >= 0) {
        tok_at(pos);
        next();
        need(P_LPAR, "(");
        n = call_args(a);
    }
    for (m = 0; m < nmem; m++)
        if (mem[m].cls == b && mem[m].kind == MK_CTOR && n <= mem[m].np) {
            for (i = 0; i < mem[m].np; i++) {
                p = &par[mem[m].p0 + i];
                if (i >= n ? p->def < 0 : !assignable(p->type, a[i].type))
                    break;
            }
            if (i == mem[m].np) {
                found = m;
                break;
            }
        }
    if (found < 0) {
        for (m = 0; m < nmem; m++)
            if (mem[m].cls == b && mem[m].kind == MK_CTOR)
                fail("the constructor of the class it extends needs arguments: : base(...)");
        if (n)
            fail("the class it extends has no constructor that takes arguments");
        *text = af("@1__init(self)", astr(nm(cls[b].name)), 0, 0, 0);
        return 0;
    }
    for (i = n; i < mem[found].np; i++) {
        int keep = tpos;
        tok_at(par[mem[found].p0 + i].def);
        expr_to(a[i], par[mem[found].p0 + i].type, "a default value");
        tok_at(keep);
    }
    k = af("@1(self", mname(found, "init"), 0, 0, 0);
    for (i = 0; i < mem[found].np; i++)
        k = af("@1, @2", k, a[i].t, 0, 0);
    *text = af("@1)", k, 0, 0, 0);
    return 0;
}

static void field_inits(int c)          // the first values of the fields of class c
{
    E e;
    int i, keep;
    for (i = 0; i < nmem; i++)
        if (mem[i].cls == c && mem[i].kind == MK_FIELD && !(mem[i].flags & MF_STATIC) && mem[i].pos >= 0 && mem[i].name) {
            keep = atop;
            tok_at(mem[i].pos);
            if (tk == P_LBRACE && tkind(mem[i].type) == CT_ARRAY) {
                int tmp = new_temp();
                e.t = elements_array(mem[i].type, tmp);
            } else
                expr_to(e, mem[i].type, "the first value of a field");
            write_line(af("((int*)self)[@1] = @2", anum(mem[i].slot), e.t, 0, 0));
            atop = keep;
        }
}

void ctor_body(int c, int m)
{
    int i, text = -1, this_call = 0, keep = atop;
    E a[6];
    if (m >= 0)
        begin(m);
    else {
        cur_class = c;
        cur_member = -1;
        in_static = 0;
        nloc = 0;
        depth = 1;
        npending = 0;
        loop_depth = switch_depth = 0;
        in_main = 0;
    }
    ret_type = TY_VOID;
    // Class__new
    outs("int ");
    outs(m >= 0 ? at_(mname(m, "new")) : at_(af("@1__new", astr(nm(cls[c].name)), 0, 0, 0)));
    outs("(");
    for (i = 0; m >= 0 && i < mem[m].np; i++) {
        outs(i ? ", int l_" : "int l_");
        outs(nm(par[mem[m].p0 + i].name));
    }
    outs(")\n{\nint self = rt_obj(");
    outi(c + 1);
    outs(", ");
    outi(cls[c].size);
    outs(");\n");
    outs(m >= 0 ? at_(mname(m, "init")) : at_(af("@1__init", astr(nm(cls[c].name)), 0, 0, 0)));
    outs("(self");
    for (i = 0; m >= 0 && i < mem[m].np; i++) {
        outs(", l_");
        outs(nm(par[mem[m].p0 + i].name));
    }
    outs(");\nreturn self;\n}\n");
    use_rt("rt_core");
    // Class__init
    if (m >= 0)
        head(m, "init");
    else {
        outs("int ");
        outs(nm(cls[c].name));
        outs("__init(int self)\n{\n");
    }
    if (m >= 0 && mem[m].slot >= 0) {   // : base(...) or : this(...)
        tok_at(mem[m].slot);
        this_call = tk == K_THIS;
    }
    if (this_call) {                    // : this(...): that constructor does the rest
        int found = -1, n, k;
        tok_at(mem[m].slot);
        next();
        need(P_LPAR, "(");
        n = call_args(a);
        for (k = 0; k < nmem && found < 0; k++)
            if (mem[k].cls == c && mem[k].kind == MK_CTOR && k != m && mem[k].np >= n) {
                int j;
                for (j = 0; j < mem[k].np; j++)
                    if (j >= n ? par[mem[k].p0 + j].def < 0 : !assignable(par[mem[k].p0 + j].type, a[j].type))
                        break;
                if (j == mem[k].np)
                    found = k;
            }
        if (found < 0)
            fail("no constructor of this class takes these arguments");
        for (i = n; i < mem[found].np; i++) {
            int kk = tpos;
            tok_at(par[mem[found].p0 + i].def);
            expr_to(a[i], par[mem[found].p0 + i].type, "a default value");
            tok_at(kk);
        }
        text = af("@1(self", mname(found, "init"), 0, 0, 0);
        for (i = 0; i < mem[found].np; i++)
            text = af("@1, @2", text, a[i].t, 0, 0);
        write_line(af("@1)", text, 0, 0, 0));
    } else {
        field_inits(c);
        if (cls[c].base >= 0) {
            base_init(cls[c].base, m >= 0 ? mem[m].slot : -1, &text);
            write_line(text);
        }
    }
    if (m >= 0 && mem[m].pos >= 0)
        body_of(m);
    outs("return 0;\n}\n");
    atop = keep;
}

void static_inits()                     // int cs_init(): the first values of the static fields
{
    E e;
    int i, keep;
    outs("int cs_init()\n{\n");
    nloc = 0;
    depth = 1;
    in_main = 0;
    for (i = 0; i < nmem; i++)
        if (mem[i].kind == MK_FIELD && (mem[i].flags & MF_STATIC) && mem[i].pos >= 0 && mem[i].name) {
            keep = atop;
            cur_class = mem[i].cls;
            in_static = 1;
            tok_at(mem[i].pos);
            if (tk == P_LBRACE && tkind(mem[i].type) == CT_ARRAY) {
                int tmp = new_temp();
                e.t = elements_array(mem[i].type, tmp);
            } else
                expr_to(e, mem[i].type, "the first value of a field");
            write_line(af("@1 = @2", mname(i, ""), e.t, 0, 0));
            atop = keep;
        }
    outs("return 0;\n}\n");
}

// main(): the top-level statements, or a call of Main.
void main_body(int main_member)
{
    E e;
    outs("int main(int argc, char **argv)\n{\ncs_init();\n");
    use_rt("rt_args");
    use_rt("rt_core");
    nloc = 0;
    depth = 1;
    npending = 0;
    loop_depth = switch_depth = 0;
    if (main_member >= 0) {
        int args = mem[main_member].np == 1;
        outs(mem[main_member].type == TY_VOID ? "" : "return rt_end(");
        outs(at_(mname(main_member, "")));
        outs(args ? "(rt_args(argc, (int)argv))" : "()");
        outs(mem[main_member].type == TY_VOID ? ";\nreturn rt_end(0);\n}\n" : ");\n}\n");
        return;
    }
    cur_class = program_class;
    cur_member = -1;
    in_static = 1;
    in_main = 1;
    ret_type = TY_INT;
    add_local(intern("args", 4), mk_type(CT_ARRAY, TY_STRING), 0);
    outs("int l_args = rt_args(argc, (int)argv);\n");
    tok_at(top_pos);
    for (;;) {
        int save = tpos;
        while (tk == K_PUBLIC || tk == K_INTERNAL || tk == K_STATIC || tk == K_ABSTRACT || tk == K_SEALED ||
               tk == K_PARTIAL || tk == P_LBRACK) {
            if (tk == P_LBRACK)
                while (tk != P_RBRACK)
                    next();
            next();
        }
        if (tk == T_EOF || tk == K_CLASS || tk == K_INTERFACE || tk == K_ENUM || tk == K_NAMESPACE)
            break;
        tok_at(save);
        statement();
    }
    outs("return rt_end(0);\n}\n");
    e.t = 0;
}
