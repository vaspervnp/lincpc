// docx.cpp - docx: a document (.docx, Office Open XML) as Markdown, and back (plan item 97; Document,
// docedit.cpp, opens and saves through it)
//
//      docx file.docx [text.md]        the document as Markdown, to text.md or the output
//      docx -w text.md file.docx       a document from Markdown
//
//      on the PC:   tools/lcc.py sdk/desk/docx.cpp -o DOCX --pages 40
//
// Each paragraph of the document is a line of the Markdown, as in Markdown's page (markdown.cpp):
//   a heading (heading 1-6, Title, Subtitle)    # .. ######        a rule (a border under)   ---
//   an item of a list with bullets              - (2 spaces a level deeper)
//   an item of a numbered list                  1. 2. ...
//   a quote (a style named so)                  > text
//   code (a style Code, Source Code, Preformatted Text ...)        between ``` lines
//   bold, italic, a monospaced font             **strong**, *em*, `code`
//   a hyperlink                                 [text](url)
// A break in a line starts a new one; a tab is a space; the marks of Markdown in the text are kept
// with a \ before them. Left aside: tables (their paragraphs come one after the other), pictures,
// text boxes, headers and footers, footnotes, fonts, sizes and colours. The text is UTF-8, as the
// document's, both ways.
//
// Read: word/_rels/document.xml.rels (the links), word/styles.xml (what each style is, by its name),
// word/numbering.xml (which lists have bullets) and word/document.xml, inflated as they are read
// (ooxml.h). Written: a document of the parts it needs, stored, with its own styles (Heading1-6,
// Quote, Code, Hyperlink) and lists, which Word and LibreOffice open.
#define OO_TARGET
#include "ooxml.h"
#ifdef __LINCPC__
#pragma everypart zs os oc fail attr ec msync style relationship ctype pstyle has pre
#endif

Entry g_doc, g_sty, g_numb, g_rels;

void found(const char *name, Entry *e)
{
    if (!strcmp(name, "word/document.xml"))
        g_doc = *e;
    else if (!strcmp(name, "word/styles.xml"))
        g_sty = *e;
    else if (!strcmp(name, "word/numbering.xml"))
        g_numb = *e;
    else if (!strcmp(name, "word/_rels/document.xml.rels"))
        g_rels = *e;
}

// ---------------------------------------------------------------- what a style is
enum { K_NONE, K_H1, K_H2, K_H3, K_H4, K_H5, K_H6, K_QUOTE, K_CODE, K_LBUL, K_LNUM, K_STRONG,
       K_EM };

int has(const char *s, const char *p)   // p in s
{
    for (; *s; s++)
        if (pre(s, p))
            return 1;
    return 0;
}

int kind_of(const char *name)           // by its name (or id: either may be cut to 15 characters)
{
    char b[24];
    int n = 0;
    for (const char *p = name; *p && n < 23; p++)
        if (*p != ' ' && *p != '-' && *p != '_')
            b[n++] = *p >= 'A' && *p <= 'Z' ? *p + 32 : *p;
    b[n] = 0;
    if (pre(b, "heading") && b[7] >= '1' && b[7] <= '9')
        return b[7] > '6' ? K_H6 : K_H1 + b[7] - '1';
    if (!strcmp(b, "title"))
        return K_H1;
    if (!strcmp(b, "subtitle"))
        return K_H2;
    if (has(b, "quot"))
        return K_QUOTE;
    if (has(b, "code") || has(b, "preformat") || has(b, "verbatim"))
        return K_CODE;
    if (pre(b, "listbullet"))
        return K_LBUL;
    if (pre(b, "listnumber"))
        return K_LNUM;
    if (!strcmp(b, "strong"))
        return K_STRONG;
    if (!strcmp(b, "emphasis"))
        return K_EM;
    return K_NONE;
}

enum { NST = 32 };
char g_sid[NST][16];                    // the styles: their ids, what each is
char g_skind[NST];
int g_nst;

int style_kind(const char *id)
{
    for (int i = 0; i < g_nst; i++)
        if (!strcmp(g_sid[i], id))
            return g_skind[i];
    return kind_of(id);
}

void styles()
{
    open_entry(&g_sty);
    int cur = -1;
    while (next(0, 0)) {
        if (!strcmp(g_tag, "style")) {
            cur = -1;
            if (g_nst < NST) {
                cur = g_nst++;
                strcpy(g_sid[cur], attr("styleId"));
                g_skind[cur] = kind_of(g_sid[cur]);
            }
        } else if (!strcmp(g_tag, "/style"))
            cur = -1;
        else if (cur >= 0 && !strcmp(g_tag, "name")) {
            int k = kind_of(attr("val"));
            if (k)
                g_skind[cur] = k;
        } else if (cur >= 0 && !strcmp(g_tag, "basedOn") && !g_skind[cur]) {
            int k = style_kind(attr("val"));    // (the one it is based on came first, mostly)
            if (k != K_STRONG && k != K_EM)
                g_skind[cur] = k;
        }
    }
}

// ---------------------------------------------------------------- which lists have bullets
enum { NAB = 16, NNUM = 32 };
int g_absid[NAB], g_nab;
char g_abul[NAB];                       // 1: its first level has bullets
int g_numid[NNUM], g_numabs[NNUM], g_nnum;
char g_numrst[NNUM];                    // 1: it starts its list again (a startOverride)

void numbering()
{
    open_entry(&g_numb);
    int ab = -1, nm = -1, lvl = 0;
    while (next(0, 0)) {
        if (!strcmp(g_tag, "abstractNum")) {
            ab = -1;
            if (g_nab < NAB) {
                ab = g_nab++;
                g_absid[ab] = atoi(attr("abstractNumId"));
                g_abul[ab] = 0;
            }
        } else if (!strcmp(g_tag, "/abstractNum"))
            ab = -1;
        else if (!strcmp(g_tag, "lvl"))
            lvl = atoi(attr("ilvl"));
        else if (ab >= 0 && lvl == 0 && !strcmp(g_tag, "numFmt"))
            g_abul[ab] = !strcmp(attr("val"), "bullet");
        else if (!strcmp(g_tag, "num")) {
            nm = -1;
            if (g_nnum < NNUM) {
                nm = g_nnum++;
                g_numid[nm] = atoi(attr("numId"));
                g_numabs[nm] = -1;
                g_numrst[nm] = 0;
            }
        } else if (!strcmp(g_tag, "/num"))
            nm = -1;
        else if (nm >= 0 && !strcmp(g_tag, "abstractNumId"))
            g_numabs[nm] = atoi(attr("val"));
        else if (nm >= 0 && !strcmp(g_tag, "startOverride"))
            g_numrst[nm] = 1;
    }
}

int num_at(int num)                     // where list num is in g_numid (-1: not there)
{
    for (int i = 0; i < g_nnum; i++)
        if (g_numid[i] == num)
            return i;
    return -1;
}

int bullets(int num)                    // list num has bullets (when not known: yes)
{
    int i = num_at(num);
    if (i >= 0)
        for (int k = 0; k < g_nab; k++)
            if (g_absid[k] == g_numabs[i])
                return g_abul[k];
    return 1;
}

// ---------------------------------------------------------------- the links: Id TAB url, in g_tmp[1]
void rels()
{
    open_entry(&g_rels);
    int fd = open(g_tmp[1], O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        fail("cannot write", g_tmp[1]);
    while (next(0, 0))
        if (!strcmp(g_tag, "Relationship") && !strcmp(attr("TargetMode"), "External")) {
            const char *id = attr("Id");
            write(fd, id, strlen(id));
            write(fd, "\t", 1);
            write(fd, g_target, strlen(g_target));
            write(fd, "\n", 1);
        }
    close(fd);
}

void link_url(const char *id)           // the url of link id, to the output
{
    int fd = open(g_tmp[1], O_RDONLY, 0);
    if (fd < 0)
        return;
    char b[64];
    int n, k = 0, st = 0;               // st 0: matching the id (k of it), 1: another line, 2: the url
    while ((n = read(fd, b, 64)) > 0)
        for (int i = 0; i < n; i++) {
            int c = b[i] & 255;
            if (st == 2) {
                if (c == '\n') {
                    close(fd);
                    return;
                }
                oc(c);
            } else if (c == '\n') {
                st = 0;
                k = 0;
            } else if (st == 0) {
                if (c == '\t' && !id[k])
                    st = 2;
                else if (c == id[k])
                    k++;
                else
                    st = 1;
            }
        }
    close(fd);
}

// ---------------------------------------------------------------- the document as Markdown
int g_inppr, g_inrpr, g_skip;           // in a paragraph's properties, a run's; in a text box (depth)
int g_inbdr;                            // in a paragraph's borders
int p_kind, p_num, p_ilvl, p_bdr;       // the paragraph: its style's kind, list, level, a border under
int p_started, p_any, p_code, p_first;  // its mark written; text came; code; at its first character
int p_dig;                              // the digits it starts with (-1: it does not)
int r_want, r_cur;                      // a run's marks (1 strong, 2 em, 4 code), and those open
int g_fence;                            // inside ``` .. ```
int g_lastnum = -1, g_lastabs = -1;     // the numbered list: which, its kind (abstractNum),
int g_cnt[4];                           // its counts by level
char g_lid[16];                         // the link being read: its id ("": none)
int g_inlink;

int on()                                // <w:b/>, <w:b w:val="0">
{
    const char *v = attr("val");
    return !(!strcmp(v, "0") || !strcmp(v, "false") || !strcmp(v, "off"));
}

int mono(const char *f)                 // a monospaced font
{
    char b[16];
    int n = 0;
    for (; *f && n < 15; f++)
        b[n++] = *f >= 'A' && *f <= 'Z' ? *f + 32 : *f;
    b[n] = 0;
    return has(b, "courier") || has(b, "mono") || has(b, "consolas") || has(b, "typewriter")
        || has(b, "code");
}

const char c_mark[3][3] = { "**", "*", "`" };

int g_sp;                               // spaces not yet written: marks close before them, open after

void msync()                             // the marks open as the run wants them
{
    int l = 0;                          // the first level that changes (strong, em, code)
    while (l < 3 && ((r_cur ^ r_want) >> l & 1) == 0)
        l++;
    for (int k = 2; k >= l; k--)
        if (r_cur >> k & 1)
            os(c_mark[k]);
    for (; g_sp; g_sp--)
        oc(' ');
    for (int k = l; k <= 2; k++)
        if (r_want >> k & 1)
            os(c_mark[k]);
    r_cur = r_want;
}

void close_marks()
{
    int w = r_want;
    r_want = 0;
    msync();
    r_want = w;
}

void para_start()                       // the paragraph's mark, before its text
{
    if (p_started)
        return;
    p_started = 1;
    int k = p_kind;
    if (p_num > 0)
        k = bullets(p_num) ? K_LBUL : K_LNUM;
    if (k == K_CODE && !g_fence) {
        os("```\n");
        g_fence = 1;
    } else if (k != K_CODE && g_fence) {
        os("```\n");
        g_fence = 0;
    }
    p_code = k == K_CODE;
    p_first = 0;
    p_dig = -1;
    int lv = p_ilvl < 0 ? 0 : p_ilvl > 3 ? 3 : p_ilvl;
    if (k >= K_H1 && k <= K_H6) {
        for (int i = K_H1; i <= k; i++)
            oc('#');
        oc(' ');
    } else if (k == K_QUOTE)
        os("> ");
    else if (k == K_LBUL || k == K_LNUM) {
        for (int i = 0; i < lv; i++)
            os("  ");
        if (k == K_LBUL)
            os("- ");
        else {
            if (p_num != g_lastnum) {   // another list: counted again, unless it is
                int i = num_at(p_num);  // of the same kind and does not start again
                int ab = i >= 0 ? g_numabs[i] : -1 - p_num;
                if (ab != g_lastabs || (i >= 0 && g_numrst[i]))
                    for (int k = 0; k < 4; k++)
                        g_cnt[k] = 0;
                g_lastnum = p_num;
                g_lastabs = ab;
            }
            g_cnt[lv]++;
            for (int i = lv + 1; i < 4; i++)
                g_cnt[i] = 0;
            char nb[8];
            os(num(g_cnt[lv], nb));
            os(". ");
        }
    } else if (!p_code) {
        p_first = 1;
        p_dig = 0;
    }
}

void ec(int c)                          // a character of the text, its marks before it
{
    para_start();
    p_any = 1;
    if (p_code) {
        oc(c);
        return;
    }
    if (c == ' ' && !(r_cur & 4)) {     // (*em* holds no space after its first *)
        g_sp++;
        if (!p_first)
            p_dig = -1;
        return;
    }
    msync();
    if (!(r_cur & 4)) {
        if (c == '\\' || c == '`' || c == '*' || c == '_' || c == '[' || c == ']' || c == '<')
            oc('\\');
        else if (p_first && (c == '#' || c == '>' || c == '-' || c == '+'))
            oc('\\');
        else if (p_dig > 0 && (c == '.' || c == ')'))   // (1. would be an item)
            oc('\\');
    }
    p_dig = p_dig >= 0 && c >= '0' && c <= '9' ? p_dig + 1 : -1;
    if (c != ' ')
        p_first = 0;
    oc(c);
}

void tchar(int c)
{
    if (!g_skip)
        ec(c);
}

void para_end()
{
    para_start();
    if (p_bdr && !p_any && !p_code)
        os("---");
    close_marks();
    oc('\n');
}

void document()
{
    open_entry(&g_doc);
    while (next(0, 0)) {
        const char *t = g_tag;
        if (!strcmp(t, "txbxContent") || !strcmp(t, "Fallback")) {
            if (!g_empty)
                g_skip++;
            continue;
        }
        if (!strcmp(t, "/txbxContent") || !strcmp(t, "/Fallback")) {
            g_skip--;
            continue;
        }
        if (g_skip)
            continue;
        if (!strcmp(t, "t"))
            g_emit = !g_empty;
        else if (!strcmp(t, "/t"))
            g_emit = 0;
        else if (!strcmp(t, "p")) {
            p_kind = p_num = p_ilvl = p_bdr = p_started = p_any = 0;
            r_want = r_cur = 0;
            g_inlink = 0;
            if (g_empty)
                para_end();
        } else if (!strcmp(t, "/p"))
            para_end();
        else if (!strcmp(t, "pPr"))
            g_inppr = !g_empty;
        else if (!strcmp(t, "/pPr")) {
            g_inppr = 0;
            para_start();
        } else if (g_inppr) {
            if (!strcmp(t, "pStyle"))
                p_kind = style_kind(attr("val"));
            else if (!strcmp(t, "numId"))
                p_num = atoi(attr("val"));
            else if (!strcmp(t, "ilvl"))
                p_ilvl = atoi(attr("val"));
            else if (!strcmp(t, "pBdr"))
                g_inbdr = !g_empty;
            else if (!strcmp(t, "/pBdr"))
                g_inbdr = 0;
            else if (g_inbdr && !strcmp(t, "bottom"))
                p_bdr = strcmp(attr("val"), "none") && strcmp(attr("val"), "nil");
        } else if (!strcmp(t, "r"))
            r_want = 0;
        else if (!strcmp(t, "rPr"))
            g_inrpr = !g_empty;
        else if (!strcmp(t, "/rPr"))
            g_inrpr = 0;
        else if (g_inrpr) {
            int m = 0, set = 0;
            if (!strcmp(t, "b")) {
                m = 1;
                set = on();
            } else if (!strcmp(t, "i")) {
                m = 2;
                set = on();
            } else if (!strcmp(t, "rFonts")) {
                m = 4;
                set = mono(attr("ascii")) || mono(attr("hAnsi"));
            } else if (!strcmp(t, "rStyle")) {
                int k = style_kind(attr("val"));
                set = 1;
                m = k == K_STRONG ? 1 : k == K_EM ? 2 : k == K_CODE ? 4 : 0;
            }
            if (m)
                r_want = set ? r_want | m : r_want & ~m;
        } else if (!strcmp(t, "tab"))
            ec(' ');
        else if (!strcmp(t, "noBreakHyphen"))
            ec('-');
        else if (!strcmp(t, "br")) {
            if (strcmp(attr("type"), "page")) {     // a new line: as a new paragraph
                close_marks();
                oc('\n');
                p_started = p_any = 0;
                if (p_num > 0 || (p_kind != K_CODE && p_kind != K_NONE)) {
                    p_kind = K_NONE;    // (its mark once)
                    p_num = 0;
                }
            }
        } else if (!strcmp(t, "hyperlink")) {
            const char *id = attr("id");
            g_inlink = *id != 0;
            if (g_inlink) {
                strcpy(g_lid, id);
                para_start();
                close_marks();
                p_first = 0;
                p_dig = -1;
                if (!p_code)
                    oc('[');
            }
        } else if (!strcmp(t, "/hyperlink") && g_inlink) {
            g_inlink = 0;
            close_marks();
            if (!p_code) {
                os("](");
                link_url(g_lid);
                oc(')');
            }
        }
    }
    g_emit = 0;
    if (g_fence)
        os("```\n");
}

int readdoc(const char *file, const char *to)
{
    g_file = file;
    g_zfd = open(file, O_RDONLY, 0);
    if (g_zfd < 0)
        fail("cannot open", file);
    g_doc.method = g_sty.method = g_numb.method = g_rels.method = -1;
    directory();
    if (g_doc.method == -1)
        fail("not a document", "no word/document.xml");
    if (g_rels.method != -1)
        rels();
    if (g_sty.method != -1)
        styles();
    if (g_numb.method != -1)
        numbering();
    if (to) {
        g_ofd = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (g_ofd < 0)
            fail("cannot write", to);
    }
    document();
    close(g_zfd);
    if (g_xfd >= 0)
        close(g_xfd);
    g_stream = 0;
    oflush();
    if (to)
        close(g_ofd);
    for (int i = 0; i < 3; i++)
        unlink(g_tmp[i]);
    return 0;
}

// ---------------------------------------------------------------- Markdown as a document
#define c_w "http:/" "/schemas.openxmlformats.org/wordprocessingml/2006/main"
#define c_wml "officedocument.wordprocessingml."

#define g_line g_win                    // (writing: the window is free)

int line()                              // a line of the Markdown into g_line: 0 at the end
{
    int n = 0, c;
    while ((c = rbyte()) >= 0 && c != '\n')
        if (c != '\r' && n < WIN - 1)
            g_line[n++] = c;
    g_line[n] = 0;
    return c >= 0 || n;
}

int g_rf = -1;                          // the run open: its marks (1 strong, 2 em, 4 code, 8 link)
int g_nlink, g_lfd;                     // links written, the file of their urls
int g_nlist, g_listed;                  // numbered lists; the paragraph before was in one

void run_end()
{
    if (g_rf >= 0)
        zs("</w:t></w:r>");
    g_rf = -1;
}

void wc(int c, int f)                   // a character of a run with marks f
{
    if (f != g_rf) {
        run_end();
        zs("<w:r>");
        if (f) {
            zs("<w:rPr>");
            if (f & 8)
                zs("<w:rStyle w:val=\"Hyperlink\"/>");
            if (f & 4)
                zs("<w:rFonts w:ascii=\"Courier New\" w:hAnsi=\"Courier New\"/>");
            if (f & 1)
                zs("<w:b/>");
            if (f & 2)
                zs("<w:i/>");
            zs("</w:rPr>");
        }
        zs("<w:t xml:space=\"preserve\">");
        g_rf = f;
    }
    if (c == '\t')
        zs("</w:t><w:tab/><w:t xml:space=\"preserve\">");
    else if (c == '&')
        zs("&amp;");
    else if (c == '<')
        zs("&lt;");
    else if (c == '>')
        zs("&gt;");
    else
        zc(c);
}

int find(const char *s, int from, int n, int c)        // c in s[from..n), or -1
{
    for (int i = from; i < n; i++)
        if (s[i] == c)
            return i;
    return -1;
}

int find2(const char *s, int from, int n, int c)       // cc in s[from..n), or -1
{
    for (int i = from; i + 1 < n; i++)
        if (s[i] == c && s[i + 1] == c)
            return i;
    return -1;
}

int alnum(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

void link_start(const char *s, int n)   // <w:hyperlink> to the url s[0..n)
{
    char nb[8];
    run_end();
    zs("<w:hyperlink r:id=\"rId");
    zs(num(10 + g_nlink++, nb));
    zs("\">");
    write(g_lfd, s, n);
    write(g_lfd, "\n", 1);
}

// the text of a line, s[0..n), with its marks, as runs (as markdown.cpp's inl reads them)
void inl(const char *s, int n)
{
    int strong = 0, em = 0;
    for (int i = 0; i < n;) {
        int c = s[i] & 255;
        int f = (strong ? 1 : 0) | (em ? 2 : 0);
        if (c == '\\' && i + 1 < n && strchr("\\`*_[]()#+-.!<>|", s[i + 1])) {
            wc(s[i + 1], f);
            i += 2;
            continue;
        }
        if (c == '`') {                         // `code`
            int e = find(s, i + 1, n, '`');
            if (e > i) {
                for (int k = i + 1; k < e; k++)
                    wc(s[k], f | 4);
                i = e + 1;
                continue;
            }
        }
        if ((c == '*' || c == '_') && i + 1 < n && s[i + 1] == c
            && (strong || find2(s, i + 2, n, c) > i + 2)) {    // **strong**
            strong = !strong;
            i += 2;
            continue;
        }
        if (c == '*' || c == '_') {             // *em*: _ only at the edges of words
            int edge = c == '*' || (em ? i + 1 >= n || !alnum(s[i + 1]) : i == 0 || !alnum(s[i - 1]));
            if (edge && (em || (i + 1 < n && s[i + 1] != ' ' && find(s, i + 1, n, c) > i + 1))) {
                em = !em;
                i++;
                continue;
            }
        }
        if (c == '[' || (c == '!' && i + 1 < n && s[i + 1] == '[')) {     // [text](url), ![alt](url)
            int t = i + (c == '!' ? 2 : 1), e = find(s, t, n, ']');
            if (e > 0 && e + 1 < n && s[e + 1] == '(') {
                int u = find(s, e + 2, n, ')');
                if (u > 0) {
                    if (c == '!') {             // a picture: its words, in italics
                        for (int k = t; k < e; k++)
                            wc(s[k], f | 2);
                    } else {
                        link_start(s + e + 2, u - e - 2);
                        for (int k = t; k < e; k++)
                            wc(s[k], f | 8);
                        run_end();
                        zs("</w:hyperlink>");
                    }
                    i = u + 1;
                    continue;
                }
            }
        }
        if (c == '<' && i + 4 < n && (pre(s + i + 1, "http") || pre(s + i + 1, "mailto"))) {
            int e = find(s, i + 1, n, '>');     // <url>
            if (e > 0) {
                link_start(s + i + 1, e - i - 1);
                for (int k = i + 1; k < e; k++)
                    wc(s[k], 8);
                run_end();
                zs("</w:hyperlink>");
                i = e + 1;
                continue;
            }
        }
        wc(c, f);
        i++;
    }
    run_end();
}

int rule(const char *s, int n)          // --- *** ___ (spaces between allowed)
{
    int k = 0, c = 0;
    for (int i = 0; i < n; i++) {
        if (s[i] == ' ')
            continue;
        if (s[i] != '-' && s[i] != '*' && s[i] != '_')
            return 0;
        if (c && s[i] != c)
            return 0;
        c = s[i];
        k++;
    }
    return k >= 3;
}

void pstyle(const char *st)             // <w:p> with a style
{
    zs("<w:p><w:pPr><w:pStyle w:val=\"");
    zs(st);
    zs("\"/></w:pPr>");
}

void plist(int list, int lvl)
{
    char nb[8];
    zs("<w:p><w:pPr><w:pStyle w:val=\"ListParagraph\"/><w:numPr><w:ilvl w:val=\"");
    zs(num(lvl, nb));
    zs("\"/><w:numId w:val=\"");
    zs(num(list, nb));
    zs("\"/></w:numPr></w:pPr>");
}

void body(const char *from)             // document.xml from the lines of from
{
    g_rfd = open(from, O_RDONLY, 0);
    if (g_rfd < 0)
        fail("cannot open", from);
    g_lfd = open(g_tmp[1], O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (g_lfd < 0)
        fail("cannot write", g_tmp[1]);
    g_rp = g_rn = 0;
    zs(c_xml);
    zs("<w:document xmlns:w=\"");
    zs(c_w);
    zs("\" xmlns:r=\"");
    zs(c_rel);
    zs("\"><w:body>");
    int code = 0;
    while (line()) {
        char *s = g_line;
        int n = strlen(s);
        if (pre(s, "```")) {
            code = !code;
            continue;
        }
        int listed = 0;
        if (code) {
            pstyle("Code");
            if (n) {
                for (int i = 0; i < n; i++)
                    wc(s[i], 0);
                run_end();
            }
            zs("</w:p>");
            g_listed = 0;
            continue;
        }
        int sp = 0;
        while (sp < n && s[sp] == ' ')
            sp++;
        char *t = s + sp;
        int m = n - sp, h = 0;
        while (h < m && t[h] == '#')
            h++;
        int d = 0;
        while (d < m && t[d] >= '0' && t[d] <= '9')
            d++;
        if (h > 0 && h <= 6 && (h == m || t[h] == ' ')) {      // # a heading
            int b = h, e = m;
            while (b < m && t[b] == ' ')
                b++;
            while (e > b && (t[e - 1] == '#' || t[e - 1] == ' '))
                e--;
            char st[10];
            strcpy(st, "Heading1");
            st[7] = '0' + h;
            pstyle(st);
            inl(t + b, e - b);
        } else if (m > 0 && rule(t, m))
            zs("<w:p><w:pPr><w:pBdr><w:bottom w:val=\"single\" w:sz=\"6\" w:space=\"1\" "
               "w:color=\"auto\"/></w:pBdr></w:pPr>");
        else if (m > 0 && t[0] == '>') {        // > a quote
            int b = 1;
            if (b < m && t[b] == ' ')
                b++;
            pstyle("Quote");
            inl(t + b, m - b);
        } else if (m > 1 && (t[0] == '-' || t[0] == '*' || t[0] == '+') && t[1] == ' ') {
            plist(1, sp / 2 > 2 ? 2 : sp / 2);  // - an item
            inl(t + 2, m - 2);
        } else if (d > 0 && d < 4 && d + 1 < m && (t[d] == '.' || t[d] == ')') && t[d + 1] == ' ') {
            if (!g_listed)                      // 1. an item: a new list, counted from 1
                g_nlist++;
            listed = 1;
            plist(1 + g_nlist, sp / 2 > 2 ? 2 : sp / 2);
            inl(t + d + 2, m - d - 2);
        } else {
            zs("<w:p>");
            inl(s, n);
        }
        zs("</w:p>");
        g_listed = listed;
    }
    zs("<w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/><w:pgMar w:top=\"1440\" w:right=\"1440\" "
       "w:bottom=\"1440\" w:left=\"1440\" w:header=\"708\" w:footer=\"708\" w:gutter=\"0\"/>"
       "</w:sectPr></w:body></w:document>");
    close(g_rfd);
    close(g_lfd);
}

void style(const char *id, const char *name, const char *ppr, const char *rpr)
{
    zs("<w:style w:type=\"paragraph\" w:styleId=\"");
    zs(id);
    zs("\"><w:name w:val=\"");
    zs(name);
    zs("\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/><w:qFormat/><w:pPr>");
    zs(ppr);
    zs("</w:pPr><w:rPr>");
    zs(rpr);
    zs("</w:rPr></w:style>");
}

const char c_hsz[6][3] = { "32", "28", "26", "24", "22", "22" };

void stylesxml()
{
    zs(c_xml);
    zs("<w:styles xmlns:w=\"");
    zs(c_w);
    zs("\"><w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"Calibri\" w:hAnsi=\"Calibri\" "
       "w:eastAsia=\"Calibri\" w:cs=\"Calibri\"/><w:sz w:val=\"22\"/><w:szCs w:val=\"22\"/></w:rPr>"
       "</w:rPrDefault><w:pPrDefault><w:pPr><w:spacing w:after=\"160\" w:line=\"259\" "
       "w:lineRule=\"auto\"/></w:pPr></w:pPrDefault></w:docDefaults>"
       "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/>"
       "<w:qFormat/></w:style>");
    char id[10], name[12], ppr[100], rpr[60];
    for (int h = 1; h <= 6; h++) {
        strcpy(id, "Heading1");
        id[7] = '0' + h;
        strcpy(name, "heading 1");
        name[8] = '0' + h;
        strcpy(ppr, "<w:keepNext/><w:spacing w:before=\"240\" w:after=\"80\"/><w:outlineLvl w:val=\"0\"/>");
        ppr[strlen(ppr) - 4] = '0' + h - 1;
        strcpy(rpr, "<w:b/><w:color w:val=\"1F3864\"/><w:sz w:val=\"");
        strcat(rpr, c_hsz[h - 1]);
        strcat(rpr, "\"/>");
        style(id, name, ppr, rpr);
    }
    style("Quote", "Quote", "<w:ind w:left=\"720\" w:right=\"720\"/>",
          "<w:i/><w:color w:val=\"595959\"/>");
    style("Code", "Code", "<w:spacing w:after=\"0\"/><w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"F2F2F2\"/>",
          "<w:rFonts w:ascii=\"Courier New\" w:hAnsi=\"Courier New\"/><w:sz w:val=\"20\"/>");
    style("ListParagraph", "List Paragraph", "<w:ind w:left=\"720\"/><w:contextualSpacing/>", "");
    zs("<w:style w:type=\"character\" w:styleId=\"Hyperlink\"><w:name w:val=\"Hyperlink\"/>"
       "<w:rPr><w:color w:val=\"0563C1\"/><w:u w:val=\"single\"/></w:rPr></w:style></w:styles>");
}

void levels(int bullet)                 // three levels of a list
{
    char nb[8];
    for (int l = 0; l < 3; l++) {
        zs("<w:lvl w:ilvl=\"");
        zs(num(l, nb));
        zs("\"><w:start w:val=\"1\"/><w:numFmt w:val=\"");
        zs(bullet ? "bullet" : "decimal");
        zs("\"/><w:lvlText w:val=\"");
        if (bullet)
            zs(l == 1 ? "o" : "&#8226;");
        else {
            zc('%');
            zc('1' + l);
            zc('.');
        }
        zs("\"/><w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"");
        zs(num(720 * (l + 1), nb));
        zs("\" w:hanging=\"360\"/></w:pPr></w:lvl>");
    }
}

void numberingxml()
{
    char nb[8];
    zs(c_xml);
    zs("<w:numbering xmlns:w=\"");
    zs(c_w);
    zs("\"><w:abstractNum w:abstractNumId=\"0\"><w:multiLevelType w:val=\"hybridMultilevel\"/>");
    levels(1);
    zs("</w:abstractNum><w:abstractNum w:abstractNumId=\"1\"><w:multiLevelType w:val=\"hybridMultilevel\"/>");
    levels(0);
    zs("</w:abstractNum><w:num w:numId=\"1\"><w:abstractNumId w:val=\"0\"/></w:num>");
    for (int k = 1; k <= g_nlist; k++) {        // each numbered list from 1
        zs("<w:num w:numId=\"");
        zs(num(1 + k, nb));
        zs("\"><w:abstractNumId w:val=\"1\"/><w:lvlOverride w:ilvl=\"0\"><w:startOverride w:val=\"1\"/>"
           "</w:lvlOverride></w:num>");
    }
    zs("</w:numbering>");
}

void relationship(const char *id, const char *type, const char *target)
{
    zs("<Relationship Id=\"");
    zs(id);
    zs("\" Type=\"");
    zs(c_rel);
    zs(type);
    zs("\" Target=\"");
    zs(target);
    zs("\"/>");
}

void docrels()                          // styles, numbering and the links (their urls from g_tmp[1])
{
    zs(c_xml);
    zs("<Relationships xmlns=\"");
    zs(c_pkg);
    zs("relationships\">");
    relationship("rId1", "/styles", "styles.xml");
    relationship("rId2", "/numbering", "numbering.xml");
    g_rfd = open(g_tmp[1], O_RDONLY, 0);
    g_rp = g_rn = 0;
    char nb[8];
    for (int k = 0; k < g_nlink && g_rfd >= 0 && line(); k++) {
        zs("<Relationship Id=\"rId");
        zs(num(10 + k, nb));
        zs("\" Type=\"");
        zs(c_rel);
        zs("/hyperlink\" Target=\"");
        zesc(g_line);
        zs("\" TargetMode=\"External\"/>");
    }
    if (g_rfd >= 0)
        close(g_rfd);
    zs("</Relationships>");
}

void ctype(const char *part, const char *type)
{
    zs("<Override PartName=\"");
    zs(part);
    zs("\" ContentType=\"");
    zs(c_ct);
    zs(c_wml);
    zs(type);
    zs("+xml\"/>");
}

int writedoc(const char *from, const char *file)
{
    zip_open(file);
    begin(0, "[Content_Types].xml");
    zs(c_xml);
    zs("<Types xmlns=\"");
    zs(c_pkg);
    zs("content-types\"><Default Extension=\"rels\" ContentType=\"");
    zs(c_ct);
    zs("package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>");
    ctype("/word/document.xml", "document.main");
    ctype("/word/styles.xml", "styles");
    ctype("/word/numbering.xml", "numbering");
    zs("</Types>");
    end(0);
    begin(1, "_rels/.rels");
    zs(c_xml);
    zs("<Relationships xmlns=\"");
    zs(c_pkg);
    zs("relationships\">");
    relationship("rId1", "/officeDocument", "word/document.xml");
    zs("</Relationships>");
    end(1);
    begin(2, "word/document.xml");
    body(from);
    end(2);
    begin(3, "word/styles.xml");
    stylesxml();
    end(3);
    begin(4, "word/numbering.xml");
    numberingxml();
    end(4);
    begin(5, "word/_rels/document.xml.rels");
    docrels();
    end(5);
    zip_close(6);
    unlink(g_tmp[1]);
    return 0;
}

int main(int argc, char **argv)
{
    for (int i = 0; i < 3; i++) {
        strcpy(g_tmp[i], "/tmp/docx");
        num(getpid(), g_tmp[i] + 9);
        strcat(g_tmp[i], i == 0 ? ".x" : i == 1 ? ".l" : ".o");
    }
    g_prog = "docx";
    g_notzip = "not a document";
    if (argc == 4 && !strcmp(argv[1], "-w"))
        return writedoc(argv[2], argv[3]);
    if (argc == 2 || argc == 3)
        return readdoc(argv[1], argc == 3 ? argv[2] : 0);
    fail("docx file.docx [text.md]  or  docx -w text.md file.docx", 0);
    return 1;
}
