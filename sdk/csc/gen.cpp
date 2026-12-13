// gen.cpp - the C++ file: its order, the virtual calls, the runtime.
//
//   the static fields, cs_base (what class each class extends: for is, as and casts)
//   the constructors, methods, getters and setters of every class
//   cs_init (the first values of the static fields), main
//   the dispatch of every virtual method that is called: a switch on the
//     class of the object; cs_str (ToString), the names of enum values
//   the functions of the runtime that the program uses
//
// The functions are not declared before they are called: in cc a function
// that is not declared returns an int, and every function here does.
#include "csc.h"

int af(const char *pat, int a, int b, int c, int d);
int anum(int v);
int mname(int m, const char *what);
int c_string(const char *s, int n);
void method_body(int m);
void ctor_body(int c, int m);
void static_inits();
void main_body(int main_member);
extern int main_member, str_fn_used;

// ---- output ----
char obuf[128];
char olast = '\n';                      // the last character written before obuf
int ofd = -1, on;

void out_open(const char *path)
{
    ofd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (ofd < 0)
        fail("cannot write the C++ file");
}

static void oflush()
{
    if (on && write(ofd, obuf, on) != on)
        fail("the disc is full: the C++ file cannot be written");
    if (on)
        olast = obuf[on - 1];
    on = 0;
}

// For the map that cc writes beside the program: "#line N "file.cs"" before the C++ of a
// statement, and "#line 0" behind it (the lines that follow are the C++ file's own again).
void line_mark(int n)
{
    if ((on ? obuf[on - 1] : olast) != '\n')
        outs("\n");
    if (!n) {
        outs("#line 0\n");
        return;
    }
    outs("#line ");
    outi(n);
    outs(" \"");
    outs(nm(files[fileno_]));
    outs("\"\n");
}

void outn(const char *s, int n)
{
    int k;
    while (n > 0) {
        if (on == 128)
            oflush();
        k = 128 - on;
        if (k > n)
            k = n;
        memcpy(obuf + on, s, k);
        on += k;
        s += k;
        n -= k;
    }
}

// (outs is in every part of the program, and so is the text it is given:
// it copies the text itself, as outn in another part could not read it.)
void outs(const char *s)
{
    while (*s) {
        if (on == 128)
            oflush();
        obuf[on++] = *s++;
    }
}

void outi(int v)
{
    char b[8];
    itoa(v, b);
    outs(b);
}

void out_close()
{
    oflush();
    close(ofd);
}

// ---- the runtime ----
enum { NRT = 90 };
short rt_used[NRT];                     // the names, in the pool
int nrt;

void use_rt(const char *name)
{
    char own[16];                       // (a copy: intern is in another part, and cannot read the name where it is)
    int i, id;
    copyn(own, name, 16);
    id = intern(own, strlen(own));
    for (i = 0; i < nrt; i++)
        if (rt_used[i] == id)
            return;
    if (nrt == NRT)
        fail("the program uses too much of the runtime");
    rt_used[nrt++] = id;
}

static int is_used(const char *name, int n)
{
    int i;
    for (i = 0; i < nrt; i++)
        if ((int)strlen(nm(rt_used[i])) == n && !memcmp(nm(rt_used[i]), name, n))
            return 1;
    return 0;
}

// The runtime file, a line at a time: a line //@ name needs... begins a
// section. Twice through it: first what the sections that are used need
// (until that adds nothing), then the sections that are used, copied.
#define rl xbuf
#define rbuf iobuf
static int rfd, rlen, rpos;

unsigned idx_pos;                       // where in the file the next read of the index begins

static int read_line()                  // the next line into rl: its length, or -1 at the end
{
    int n = 0, c;
    for (;;) {
        if (rpos == rlen) {
            rlen = read(rfd, rbuf, 128);
            if (rlen > 0)
                idx_pos += rlen;
            rpos = 0;
            if (rlen <= 0) {
                rlen = 0;
                return n ? n : -1;
            }
        }
        c = rbuf[rpos++];
        if (c == '\n')
            break;
        if (n < 258)
            rl[n++] = c;
    }
    rl[n] = 0;
    return n;
}

static void rewind_rt(const char *path)
{
    if (rfd > 0)
        close(rfd);
    rfd = open(path, O_RDONLY, 0);
    if (rfd < 0)
        fail("the runtime of csc is missing (csc.rt)");
    rlen = rpos = 0;
    idx_pos = 0;
}

// The runtime (made by tools/mkcscrt.py) begins with an index: a line
// "//@index N", then a line "name offset length needs..." for each section.
// First through the index, until the sections the program uses add nothing
// that they need; then each used section is copied, in the order of the file.
static int word_at(char *p, char **end)     // the length of the word at p; *end behind it and its blanks
{
    int k = 0;
    while (p[k] && p[k] != ' ')
        k++;
    *end = p + k;
    while (**end == ' ')
        (*end)++;
    return k;
}

void write_runtime(const char *path)
{
    int more = 1, n, i, k, total;
    unsigned off, len;
    char *p, *q;
    use_rt("rt_core");
    while (more) {
        more = 0;
        rewind_rt(path);
        if (read_line() < 0 || memcmp(rl, "//@index ", 9))
            fail("the runtime of csc is not one that tools/mkcscrt.py made");
        total = atoi(rl + 9);
        for (i = 0; i < total; i++) {
            read_line();
            k = word_at(rl, &p);
            if (!is_used(rl, k))
                continue;
            word_at(p, &p);             // (the offset and the length)
            word_at(p, &p);
            while (*p) {
                k = word_at(p, &q);
                if (!is_used(p, k)) {
                    char name_[14];
                    copyn(name_, p, k + 1 < 14 ? k + 1 : 14);
                    use_rt(name_);
                    more = 1;
                }
                p = q;
            }
        }
    }
    rewind_rt(path);
    read_line();
    for (i = 0; i < total; i++) {
        unsigned save;
        read_line();
        k = word_at(rl, &p);
        if (!is_used(rl, k))
            continue;
        off = atoi(p);
        word_at(p, &p);
        len = atoi(p);
        save = rpos;                    // (the place in the index: the section is read from elsewhere)
        {
            char keep[128];
            int keepn = rlen;
            memcpy(keep, rbuf, rlen);
            lseek_to(rfd, off);
            while (len > 0) {
                n = read(rfd, rbuf, len > 128 ? 128 : len);
                if (n <= 0)
                    fail("the runtime of csc is damaged");
                outn(rbuf, n);
                len -= n;
            }
            lseek_to(rfd, idx_pos);
            memcpy(rbuf, keep, keepn);
            rlen = keepn;
            rpos = save;
        }
    }
    close(rfd);
    rfd = 0;
}

// ---- virtual calls ----
int root_of(int m);

int dispatch_name(int m)                // Class__v_Name: the call of the method that the object's class has
{
    int r = mem[m].kind == MK_METHOD || mem[m].kind == MK_GET || mem[m].kind == MK_SET ? root_of(m) : m;
    mem[r].flags |= MF_DISPATCH;
    return mname(r, mem[r].kind == MK_GET ? "vg_" : mem[r].kind == MK_SET ? "vs_" : "v_");
}

// The member that class c has for the root member r: its own, or that of a
// class it extends. A field can stand for a property ({ get; set; }).
static int impl_of(int c, int r)
{
    int i, kind = mem[r].kind;
    for (; c >= 0; c = cls[c].base)
        for (i = 0; i < nmem; i++)
            if (mem[i].cls == c && mem[i].name == mem[r].name) {
                if (mem[i].kind == kind && mem[i].np == mem[r].np && !(mem[i].flags & MF_ABSTRACT) && mem[i].pos >= 0)
                    return i;
                if (mem[i].kind == MK_FIELD && (kind == MK_GET || kind == MK_SET))
                    return i;
            }
    return -1;
}

static void dispatch(int r)
{
    int c, i, k, rc = mem[r].cls, iface = cls[rc].kind == CK_INTERFACE;
    int args = mem[r].np + (mem[r].kind == MK_SET);
    outs("int ");
    outs(at_(dispatch_name(r)));
    outs("(int self");
    for (i = 0; i < args; i++) {
        outs(", int a");
        outi(i);
    }
    outs(")\n{\nswitch (((int*)rt_nn(self))[0]) {\n");
    use_rt("rt_nn");
    for (c = 0; c < ncls; c++) {
        if (cls[c].kind != CK_CLASS || (iface ? !implements(c, rc) : !subclass_of(c, rc)))
            continue;
        k = impl_of(c, r);
        if (k < 0)
            continue;
        outs("case ");
        outi(c + 1);
        outs(": return ");
        if (mem[k].kind == MK_FIELD) {
            if (mem[r].kind == MK_SET) {
                outs("((int*)self)[");
                outi(mem[k].slot);
                outs("] = a0;\n");
            } else {
                outs("((int*)self)[");
                outi(mem[k].slot);
                outs("];\n");
            }
            continue;
        }
        outs(at_(mname(k, mem[k].kind == MK_GET ? "get_" : mem[k].kind == MK_SET ? "set_" : "")));
        outs("(self");
        for (i = 0; i < args; i++) {
            outs(", a");
            outi(i);
        }
        outs(");\n");
    }
    outs("}\nreturn 0;\n}\n");
}

// cs_str(o): ToString of an object, by its class: its own ToString, or its name.
static void str_fn()
{
    int c, k, i, nmid = intern("ToString", 8);
    outs("int cs_str(int o)\n{\nif (!o)\nreturn (int)\"\";\nswitch (((int*)o)[0]) {\n");
    for (c = 0; c < ncls; c++) {
        if (cls[c].kind != CK_CLASS)
            continue;
        k = -1;
        for (i = c; i >= 0 && k < 0; i = cls[i].base) {
            int m;
            for (m = 0; m < nmem; m++)
                if (mem[m].cls == i && mem[m].name == nmid && mem[m].kind == MK_METHOD && mem[m].np == 0 &&
                    !(mem[m].flags & MF_STATIC))
                    k = m;
        }
        outs("case ");
        outi(c + 1);
        outs(": return ");
        if (k >= 0) {
            outs(at_(mname(k, "")));
            outs("(o);\n");
        } else {
            outs(at_(c_string(nm(cls[c].name), strlen(nm(cls[c].name)))));
            outs(";\n");
        }
    }
    outs("}\nreturn 0;\n}\n");
}

char enum_used[NCLASS];

int enum_name_fn(int c)
{
    char b[48];
    enum_used[c] = 1;
    strcpy(b, nm(cls[c].name));
    strcat(b, "__nm");
    return intern(b, strlen(b));
}

int const_value(int m);

static void enum_fn(int c)              // Enum__nm(v): the name of the value, or the number
{
    int m;
    outs("int ");
    outs(nm(enum_name_fn(c)));
    outs("(int v)\n{\nswitch (v) {\n");
    for (m = 0; m < nmem; m++)
        if (mem[m].cls == c && mem[m].kind == MK_CONST) {
            int v = const_value(m), k, dup = 0;
            for (k = 0; k < m; k++)     // (two names of one value: the first)
                if (mem[k].cls == c && mem[k].kind == MK_CONST && const_value(k) == v)
                    dup = 1;
            if (dup)
                continue;
            outs("case ");
            outi(v);
            outs(": return ");
            outs(at_(c_string(nm(mem[m].name), strlen(nm(mem[m].name)))));
            outs(";\n");
        }
    outs("}\nreturn rt_its(v);\n}\n");
    use_rt("rt_its");
}

// ---- the whole program ----
void gen_program()
{
    int i, c, any, keep;
    outs("/* written by csc from C# */\n");
    for (i = 0; i < nmem; i++)          // the static fields
        if (mem[i].kind == MK_FIELD && (mem[i].flags & MF_STATIC) && mem[i].name) {
            outs("int ");
            outs(at_(mname(i, "")));
            outs(";\n");
        }
    outs("int cs_base[] = { 0");        // what class each class extends (its number + 1, 0: none)
    for (c = 0; c < ncls; c++) {
        outs(", ");
        outi(cls[c].base + 1);
    }
    outs(" };\n");
    for (c = 0; c < ncls; c++) {
        keep = atop;
        if (cls[c].kind == CK_CLASS && !(cls[c].flags & CF_STATIC)) {
            any = 0;
            for (i = 0; i < nmem; i++)
                if (mem[i].cls == c && mem[i].kind == MK_CTOR) {
                    ctor_body(c, i);
                    any = 1;
                }
            if (!any)
                ctor_body(c, -1);
        }
        for (i = 0; i < nmem; i++)
            if (mem[i].cls == c && (mem[i].kind == MK_METHOD || mem[i].kind == MK_GET || mem[i].kind == MK_SET) &&
                mem[i].pos >= 0)
                method_body(i);
        atop = keep;
    }
    static_inits();
    main_body(main_member);
    for (i = 0; i < nmem; i++)
        if (mem[i].flags & MF_DISPATCH)
            dispatch(i);
    if (str_fn_used)
        str_fn();
    for (c = 0; c < ncls; c++)
        if (enum_used[c])
            enum_fn(c);
    // the names of the classes, for the message of a cast that fails
    outs("int cs_cname(int id)\n{\nswitch (id) {\n");
    for (c = 0; c < ncls; c++) {
        outs("case ");
        outi(c + 1);
        outs(": return ");
        outs(at_(c_string(nm(cls[c].name), strlen(nm(cls[c].name)))));
        outs(";\n");
    }
    outs("}\nreturn 0;\n}\n");
}
