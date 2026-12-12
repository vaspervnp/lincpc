// decl.cpp - the first pass: the classes, their members, and the types.
//
// The bodies of methods are skipped here (their first token is noted); the
// second pass translates them, and by then it knows every class, field and
// method of the program, wherever in the sources it is declared.
#include "csc.h"

Class cls[NCLASS];
Mem mem[NMEM];
Param par[NPARAM];
int ncls, nmem, npar;
CType ctype[NCTYPE];
int nctype;
int top_file = -1, top_pos = -1;        // where the top-level statements begin
int main_member = -1;                   // a static Main
int program_class = -1;                 // the class of the top-level statements and their local functions

// ---- types ----
int mk_type(int kind, int elem)
{
    int i;
    for (i = 0; i < nctype; i++)
        if (ctype[i].kind == kind && ctype[i].elem == elem)
            return 256 + i;
    if (nctype == NCTYPE)
        fail("too many kinds of arrays and collections");
    ctype[nctype].kind = kind;
    ctype[nctype].elem = elem;
    return 256 + nctype++;
}

int tkind(int t)
{
    return t >= 256 ? ctype[t - 256].kind : 0;
}

int telem(int t)
{
    return t >= 256 ? ctype[t - 256].elem : 0;
}

int is_class(int t)
{
    return t >= TY_CLASS && t < 256 && cls[t - TY_CLASS].kind != CK_ENUM;
}

int is_enum(int t)
{
    return t >= TY_CLASS && t < 256 && cls[t - TY_CLASS].kind == CK_ENUM;
}

int is_ref(int t)
{
    return t == TY_STRING || t == TY_NULL || t == TY_SB || t == TY_RANDOM || is_class(t) ||
           (t >= 256 && tkind(t) <= CT_DICTI);
}

int is_intlike(int t)
{
    return t == TY_INT || t == TY_CHAR || t == TY_BYTE || is_enum(t);
}

int find_class(int name)
{
    int i;
    for (i = 0; i < ncls; i++)
        if (cls[i].name == name)
            return i;
    return -1;
}

int subclass_of(int c, int of)          // c is `of` or extends it
{
    while (c >= 0) {
        if (c == of)
            return 1;
        c = cls[c].base;
    }
    return 0;
}

int implements(int c, int i)            // the class c (or a class it extends) names the interface i
{
    int k;
    while (c >= 0) {
        for (k = 0; k < NIFACE; k++)
            if (cls[c].ifc[k] == i)
                return 1;
        c = cls[c].base;
    }
    return 0;
}

static int skip_names()                 // System.Collections.Generic.List: the last of them
{
    int id = tv;
    while (tk == T_ID && peek(1) == P_DOT && peek(2) == T_ID &&
           (is_name(tv, "System") || is_name(tv, "Collections") || is_name(tv, "Generic") || is_name(tv, "Text"))) {
        next();
        next();
        id = tv;
    }
    return id;
}

static int gt()                         // the > that ends a list of type arguments
{
    if (tk == P_GT) {
        next();
        return 1;
    }
    return 0;
}

int is_type_start()
{
    int k;
    if (tk == K_INT || tk == K_SHORT || tk == K_CHAR || tk == K_BOOL || tk == K_BYTE || tk == K_STRING ||
        tk == K_VOID || tk == K_VAR)
        return 1;
    if (tk != T_ID)
        return 0;
    if (find_class(tv) >= 0)
        return 1;
    k = tv;
    return is_name(k, "List") || is_name(k, "Dictionary") || is_name(k, "StringBuilder") || is_name(k, "Random") ||
           is_name(k, "System");
}

// A type, if there is one here: what it is, the tokens behind it. 0 (and the
// place as it was) if there is none and need_it is 0.
int parse_type(int need_it)
{
    int start = tpos, t = 0, id, k, v;
    if (tk == K_UNSUPPORTED) {
        char m[48];
        strcpy(m, "the type ");
        strcat(m, nm(tv));
        unsupported(m);
    }
    switch (tk) {
    case K_INT: case K_SHORT: t = TY_INT; break;
    case K_CHAR: t = TY_CHAR; break;
    case K_BOOL: t = TY_BOOL; break;
    case K_BYTE: t = TY_BYTE; break;
    case K_STRING: t = TY_STRING; break;
    case K_VOID: t = TY_VOID; break;
    case K_VAR: t = TY_VAR; break;
    case T_ID:
        id = skip_names();
        if ((k = find_class(id)) >= 0) {
            t = TY_CLASS + k;
            if (peek(1) == P_LT)
                unsupported("a class with type parameters (generics of your own)");
        } else if (is_name(id, "StringBuilder"))
            t = TY_SB;
        else if (is_name(id, "Random"))
            t = TY_RANDOM;
        else if ((is_name(id, "List") || is_name(id, "Dictionary")) && peek(1) == P_LT) {
            next();
            next();
            if (is_name(id, "List")) {
                v = parse_type(1);
                if (!gt())
                    fail("> expected after the type of the list");
                t = mk_type(CT_LIST, v);
            } else {
                k = parse_type(1);
                need(P_COMMA, ",");
                v = parse_type(1);
                if (!gt())
                    fail("> expected after the types of the dictionary");
                if (k == TY_STRING)
                    t = mk_type(CT_DICTS, v);
                else if (is_intlike(k))
                    t = mk_type(CT_DICTI, v);
                else
                    unsupported("a dictionary whose keys are not strings, ints, chars or enums");
            }
            tpos--;                     // (the switch below steps over the last token)
            tok_at(tpos);
        } else
            break;
        break;
    }
    if (!t) {
        tok_at(start);
        if (need_it)
            fail("a type expected here");
        return 0;
    }
    next();
    for (;;) {
        if (tk == P_LBRACK && peek(1) == P_RBRACK) {
            next();
            next();
            t = mk_type(CT_ARRAY, t);
        } else if (tk == P_LBRACK && peek(1) == P_COMMA) {
            unsupported("an array of several dimensions ([,]): use an array of arrays");
        } else if (tk == P_QUEST && (peek(1) == T_ID || peek(1) == P_LBRACK) && is_ref(t)) {
            next();                     // string? : what may be null says nothing here
        } else if (tk == P_QUEST && peek(1) == T_ID && !is_ref(t)) {
            unsupported("a value type that may be null (int?)");
        } else
            break;
    }
    return t;
}

// ---- skipping ----
static void skip_balanced()             // from an opening ( [ { to behind its partner
{
    int deep = 0;
    do {
        if (tk == P_LPAR || tk == P_LBRACK || tk == P_LBRACE || tk == T_HOLE)
            deep++;
        else if (tk == P_RPAR || tk == P_RBRACK || tk == P_RBRACE || tk == T_HEND)
            deep--;
        else if (tk == T_EOF)
            fail("the end of the file before a } or a ) that closes what is open");
        next();
    } while (deep > 0);
}

static void skip_to_semi()              // to behind the ; that ends this, at this depth
{
    while (tk != P_SEMI) {
        if (tk == T_EOF)
            fail("; expected");
        if (tk == P_LPAR || tk == P_LBRACK || tk == P_LBRACE)
            skip_balanced();
        else
            next();
    }
    next();
}

static void skip_attributes()
{
    while (tk == P_LBRACK)
        skip_balanced();
}

// ---- modifiers ----
enum { M_STATIC = 1, M_ABSTRACT = 2, M_VIRTUAL = 4, M_OVERRIDE = 8, M_CONST = 16, M_READONLY = 32 };

static int modifiers()
{
    int m = 0;
    for (;;) {
        skip_attributes();
        switch (tk) {
        case K_PUBLIC: case K_PRIVATE: case K_PROTECTED: case K_INTERNAL: case K_SEALED: case K_PARTIAL: break;
        case K_STATIC: m |= M_STATIC; break;
        case K_ABSTRACT: m |= M_ABSTRACT; break;
        case K_VIRTUAL: m |= M_VIRTUAL; break;
        case K_OVERRIDE: m |= M_OVERRIDE; break;
        case K_CONST: m |= M_CONST | M_STATIC; break;
        case K_READONLY: m |= M_READONLY; break;
        case K_NEW:
            if (peek(1) == P_LPAR || peek(1) == P_LBRACK)
                return m;
            break;
        case T_ID:
            if (is_name(tv, "async"))
                unsupported("async");
            if (is_name(tv, "record"))
                unsupported("records");
            return m;
        default:
            return m;
        }
        next();
    }
}

// ---- members ----
static int add_member(int c, int name, int kind, int flags, int type)
{
    Mem *m;
    if (nmem == NMEM)
        fail("too many fields and methods: the program is too large for csc");
    m = &mem[nmem];
    m->cls = c;
    m->name = name;
    m->kind = kind;
    m->flags = flags;
    m->type = type;
    m->np = 0;
    m->p0 = npar;
    m->pos = -1;
    m->slot = -1;
    m->over = 0;
    return nmem++;
}

static void params(int m)
{
    Param *p;
    int f;
    need(P_LPAR, "(");
    while (tk != P_RPAR) {
        skip_attributes();
        f = 0;
        if (tk == K_REF) {
            f = PF_REF;
            next();
        } else if (tk == K_OUT) {
            f = PF_OUT;
            next();
        } else if (tk == K_THIS)
            unsupported("extension methods");
        if (npar == NPARAM)
            fail("too many parameters: the program is too large for csc");
        p = &par[npar++];
        p->flags = f;
        p->type = parse_type(1);
        if (p->type == TY_VAR || p->type == TY_VOID)
            fail("a parameter needs a type");
        if (tk != T_ID)
            fail("the name of a parameter expected here");
        p->name = tv;
        next();
        p->def = -1;
        if (take(P_ASSIGN)) {
            p->def = tpos;
            while (tk != P_COMMA && tk != P_RPAR)
                if (tk == P_LPAR)
                    skip_balanced();
                else
                    next();
        }
        mem[m].np++;
        if (tk != P_RPAR)
            need(P_COMMA, ", or )");
    }
    next();
}

static void body(int m)                 // { ... }, => ...;, or ; (nothing)
{
    if (tk == P_LBRACE) {
        mem[m].pos = tpos;
        skip_balanced();
    } else if (tk == P_ARROW) {
        next();
        mem[m].pos = tpos;
        mem[m].flags |= MF_ARROW;
        skip_to_semi();
    } else {
        need(P_SEMI, "{ or ;");
        if (!(mem[m].flags & MF_ABSTRACT))
            fail("a method needs a body: { ... }");
    }
}

static int mflags(int mods, int c)
{
    int f = 0;
    if (mods & M_STATIC)
        f |= MF_STATIC;
    if (mods & M_ABSTRACT)
        f |= MF_ABSTRACT | MF_VIRTUAL;
    if (mods & M_VIRTUAL)
        f |= MF_VIRTUAL;
    if (mods & M_OVERRIDE)
        f |= MF_OVERRIDE | MF_VIRTUAL;
    if (cls[c].kind == CK_INTERFACE && !(mods & M_STATIC))
        f |= MF_VIRTUAL | MF_ABSTRACT;
    return f;
}

static void class_decl(int outer);

static void property(int c, int name, int type, int f)     // after the name, at {
{
    int get = -1, set = -1, m, auto_ = 1, haveset = 0;
    next();
    while (tk != P_RBRACE) {
        modifiers();
        if (tk != T_ID || !(is_name(tv, "get") || is_name(tv, "set") || is_name(tv, "init")))
            fail("get or set expected here");
        if (is_name(tv, "get")) {
            next();
            m = get = add_member(c, name, MK_GET, f, type);
        } else {
            next();
            haveset = 1;
            m = set = add_member(c, name, MK_SET, f, TY_VOID);
        }
        if (tk == P_LBRACE || tk == P_ARROW) {
            auto_ = 0;
            body(m);
        } else {
            need(P_SEMI, "; or a body");
            if (f & MF_ABSTRACT)
                ;
            else if (!auto_)
                fail("an automatic accessor beside one with a body: give both a body");
        }
    }
    next();
    if (auto_ && !(f & MF_ABSTRACT)) {          // { get; set; }: a field
        if (get >= 0)
            mem[get].kind = MK_FIELD;
        if (set >= 0) {
            if (get < 0)
                fail("a property with set and no get");
            mem[set].kind = MK_FIELD;           // (the second entry is not used: it has the name of the first)
            mem[set].name = 0;
        }
        if (take(P_ASSIGN)) {
            mem[get].pos = tpos;
            skip_to_semi();
        }
    } else if (!auto_ && get < 0 && set >= 0)
        ;                                       // (a property that can only be set: allowed)
    if (!haveset && auto_ && get >= 0)
        ;                                       // { get; }: a field that only the constructor sets
}

static void member_decl(int c)
{
    int mods, type, name, m, f;
    skip_attributes();
    mods = modifiers();
    if (tk == K_CLASS || tk == K_INTERFACE || tk == K_ENUM) {
        class_decl(c);
        return;
    }
    if (tk == P_COM)
        unsupported("a destructor (~Name)");
    if (tk == K_UNSUPPORTED) {
        char msg[48];
        strcpy(msg, nm(tv));
        unsupported(msg);
    }
    f = mflags(mods, c);
    if (tk == T_ID && tv == cls[c].name && peek(1) == P_LPAR) {      // a constructor
        if (mods & M_STATIC)
            unsupported("a static constructor");
        next();
        m = add_member(c, cls[c].name, MK_CTOR, 0, TY_VOID);
        params(m);
        if (tk == P_COLON) {            // : base(...) or : this(...)
            next();
            if (tk != K_BASE && tk != K_THIS)
                fail("base or this expected here");
            mem[m].slot = tpos;
            next();
            if (tk != P_LPAR)
                fail("( expected here");
            skip_balanced();
        }
        body(m);
        return;
    }
    type = parse_type(1);
    if (tk == K_THIS)
        unsupported("an indexer (this[...])");
    if (tk != T_ID)
        fail("the name of a member expected here");
    name = tv;
    next();
    if (tk == P_LT)
        unsupported("a method with type parameters (generics of your own)");
    if (tk == P_LPAR) {                 // a method
        if (type == TY_VAR)
            fail("a method needs a return type");
        m = add_member(c, name, MK_METHOD, f, type);
        params(m);
        body(m);
        if (is_name(name, "Main") && (f & MF_STATIC))
            main_member = m;
        return;
    }
    if (tk == P_LBRACE) {
        property(c, name, type, f);
        return;
    }
    if (tk == P_ARROW) {                // int X => ...;
        m = add_member(c, name, MK_GET, f, type);
        body(m);
        return;
    }
    if (type == TY_VAR)
        fail("a field needs a type");
    for (;;) {                          // fields, or constants
        m = add_member(c, name, (mods & M_CONST) ? MK_CONST : MK_FIELD, f, type);
        if (take(P_ASSIGN)) {
            mem[m].pos = tpos;
            while (tk != P_COMMA && tk != P_SEMI)
                if (tk == P_LPAR || tk == P_LBRACK || tk == P_LBRACE)
                    skip_balanced();
                else if (tk == T_EOF)
                    fail("; expected");
                else
                    next();
        } else if (mods & M_CONST)
            fail("a constant needs a value");
        if (take(P_SEMI))
            return;
        need(P_COMMA, ", or ;");
        if (tk != T_ID)
            fail("the name of a field expected here");
        name = tv;
        next();
    }
}

static int new_class(int name, int kind)
{
    int c = find_class(name);
    if (c < 0)
        fail("csc lost a class");       // (pass 0 found them all)
    return c;
}

static void class_decl(int outer)       // at class, interface or enum
{
    int kind = tk == K_CLASS ? CK_CLASS : tk == K_INTERFACE ? CK_INTERFACE : CK_ENUM;
    int c, k, b, ni = 0, m, prev = -1;
    next();
    if (tk != T_ID)
        fail("a name expected here");
    c = new_class(tv, kind);
    if (cls[c].flags & CF_DONE) {
        if (kind == CK_CLASS)           // (a partial class: the members of each part)
            ;
        else
            failn("declared twice: ", tv);
    }
    next();
    if (tk == P_LT)
        unsupported("a class with type parameters (generics of your own)");
    if (take(P_COLON)) {
        do {
            if (kind == CK_ENUM) {
                parse_type(1);
                continue;
            }
            if (tk != T_ID)
                fail("the name of a class or an interface expected here");
            b = find_class(skip_names());
            if (b < 0) {
                if (is_name(tv, "Exception"))
                    unsupported("exceptions of your own");
                failn("no such class or interface: ", tv);
            }
            if (cls[b].kind == CK_INTERFACE) {
                if (ni == NIFACE)
                    unsupported("a class that names more than three interfaces");
                cls[c].ifc[ni++] = b;
            } else if (cls[b].kind == CK_CLASS && kind == CK_CLASS) {
                if (cls[c].base >= 0 && cls[c].base != b)
                    fail("a class can extend only one class");
                if (subclass_of(b, c))
                    fail("a class that extends itself");
                cls[c].base = b;
            } else
                unsupported("an interface that extends another");
            next();
        } while (take(P_COMMA));
    }
    if (tk == K_UNSUPPORTED || (tk == T_ID && is_name(tv, "where")))
        unsupported("constraints (where)");
    need(P_LBRACE, "{");
    cls[c].flags |= CF_DONE;
    if (kind == CK_ENUM) {
        while (tk != P_RBRACE) {
            skip_attributes();
            if (tk != T_ID)
                fail("the name of a value of the enum expected here");
            m = add_member(c, tv, MK_CONST, MF_STATIC, TY_CLASS + c);
            next();
            mem[m].slot = prev;         // (an enum value without = is the one before it, plus 1)
            if (take(P_ASSIGN)) {
                mem[m].pos = tpos;
                while (tk != P_COMMA && tk != P_RBRACE)
                    next();
            }
            prev = m;
            if (!take(P_COMMA))
                break;
        }
        need(P_RBRACE, "}");
        return;
    }
    while (tk != P_RBRACE) {
        if (tk == T_EOF)
            fail("} expected at the end of the class");
        member_decl(c);
    }
    next();
    take(P_SEMI);
}

// ---- the program ----
static int program()                    // the class of the top-level statements
{
    if (program_class < 0) {
        if (ncls == NCLASS)
            fail("too many classes");
        program_class = ncls++;
        cls[program_class].name = intern("Program", 7);
        cls[program_class].base = -1;
        cls[program_class].ifc[0] = cls[program_class].ifc[1] = cls[program_class].ifc[2] = -1;
        cls[program_class].kind = CK_CLASS;
        cls[program_class].flags = CF_STATIC | CF_PROGRAM | CF_DONE;
    }
    return program_class;
}

// Top-level statements: they are skipped here, all but the local functions
// among them, which become static methods of the program. They end where a
// type or a namespace is declared.
static void top_level()
{
    int deep = 0, start = 1, save, type, m, kind;
    top_file = fileno_;
    top_pos = tpos;
    program();
    for (;;) {
        if (tk == T_EOF)
            return;
        if (deep == 0 && start) {
            save = tpos;
            kind = modifiers();
            if (tk == K_CLASS || tk == K_INTERFACE || tk == K_ENUM || tk == K_NAMESPACE) {
                tok_at(save);
                return;
            }
            if (is_type_start() && (type = parse_type(0)) != 0 && tk == T_ID && peek(1) == P_LPAR) {
                m = add_member(program_class, tv, MK_METHOD, MF_STATIC, type);
                next();
                params(m);
                body(m);
                continue;
            }
            tok_at(save);
        }
        start = 0;
        if (tk == P_LBRACE)
            deep++;
        else if (tk == P_RBRACE) {
            deep--;
            if (deep == 0)
                start = 1;
        } else if (tk == P_SEMI && deep == 0)
            start = 1;
        next();
    }
}

void stage(const char *what);

void declarations()
{
    int i, k;
    // pass 0: the names of the classes, wherever they are
    tok_at(0);
    while (tk != T_EOF) {
        if ((tk == K_CLASS || tk == K_INTERFACE || tk == K_ENUM) && peek(1) == T_ID) {
            k = tk;
            next();
            if (find_class(tv) < 0) {
                if (ncls == NCLASS - 1)
                    fail("too many classes: 30 at most");
                cls[ncls].name = tv;
                cls[ncls].base = -1;
                cls[ncls].ifc[0] = cls[ncls].ifc[1] = cls[ncls].ifc[2] = -1;
                cls[ncls].kind = k == K_CLASS ? CK_CLASS : k == K_INTERFACE ? CK_INTERFACE : CK_ENUM;
                cls[ncls].flags = 0;
                cls[ncls].file = fileno_;
                cls[ncls].line = line;
                if (is_name(tv, "Program"))
                    program_class = ncls;
                ncls++;
            }
        }
        next();
    }
    if (program_class >= 0)
        cls[program_class].flags |= CF_PROGRAM;
    stage("pass 0");
    // pass 1: the members
    tok_at(0);
    while (tk != T_EOF) {
        k = tpos;
        modifiers();
        if (tk == K_USING) {
            skip_to_semi();
            continue;
        }
        if (tk == K_NAMESPACE) {
            next();
            while (tk == T_ID || tk == P_DOT)
                next();
            if (!take(P_SEMI))
                need(P_LBRACE, "{ or ;");       // (its } is passed over below)
            continue;
        }
        if (tk == P_RBRACE) {
            next();
            continue;
        }
        if (tk == K_CLASS || tk == K_INTERFACE || tk == K_ENUM) {
            class_decl(-1);
            continue;
        }
        if (top_pos >= 0)
            fail("top-level statements in two places");
        tok_at(k);
        top_level();
    }
    if (top_pos < 0 && main_member < 0)
        fail("no Main and no top-level statements: nothing to run");
    if (top_pos >= 0 && main_member >= 0)
        fail("a Main beside top-level statements");
    for (i = 0; i < nmem; i++)            // methods of one name in one class: numbered, for the names in C++
        if (mem[i].kind == MK_METHOD || mem[i].kind == MK_CTOR)
            for (k = 0, mem[i].over = 0; k < nmem; k++)
                if (mem[k].cls == mem[i].cls && mem[k].name == mem[i].name && mem[k].kind == mem[i].kind && k != i) {
                    int n = 1, j;
                    for (j = 0; j < i; j++)
                        if (mem[j].cls == mem[i].cls && mem[j].name == mem[i].name && mem[j].kind == mem[i].kind)
                            n++;
                    mem[i].over = n;
                    break;
                }
    layout();
}

// The words of an object: the first says what class it is, the fields of the
// class it extends come next, its own after them.
static void lay(int c)
{
    int i, n;
    if (cls[c].size)
        return;
    n = 1;
    if (cls[c].base >= 0) {
        lay(cls[c].base);
        n = cls[cls[c].base].size;
    }
    for (i = 0; i < nmem; i++)
        if (mem[i].cls == c && mem[i].kind == MK_FIELD && !(mem[i].flags & MF_STATIC) && mem[i].name)
            mem[i].slot = n++;
    cls[c].size = n;
    if (n > 120)
        fail("a class with more than 120 fields");
}

void layout()
{
    int i;
    for (i = 0; i < ncls; i++)
        lay(i);
}

// The member of class c (or a class it extends, if with_bases) with this
// name whose kind is in kind_mask (bits 1 << MK_*): the first of them, or -1.
int find_member(int c, int name, int kind_mask, int with_bases)
{
    int i, k;
    while (c >= 0) {
        for (i = 0; i < nmem; i++)
            if (mem[i].cls == c && mem[i].name == name && ((1 << mem[i].kind) & kind_mask))
                return i;
        if (!with_bases)
            break;
        if (cls[c].kind == CK_INTERFACE)
            break;
        k = cls[c].base;
        c = k;
    }
    return -1;
}
