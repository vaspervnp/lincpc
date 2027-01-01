// drivers.h - the printers lpr knows (plan item 233): a line of cells becomes ESC/P, PCL 5 or PDF
//
// A cell is a character (its Unicode number) and its style. All of it is in columns of one width, as a printer's
// Courier has them: 80 on a line, 132 small ones (-c), and for headings as many as the printer's large letters allow.
// What a printer has no letter for (Greek, Polish...) is drawn from the 8x8 letters of the language packs, which
// tools/mklpfont.py puts into /usr/share/lp/glyphs.
//
// The CPC's printer cable has seven lines for a byte. So an ESC/P printer gets no byte over 127: letters it is sent
// as pictures come in rows of seven dots, and no length has its bit 7 set.
#ifndef PRINT_DRIVERS_H
#define PRINT_DRIVERS_H

enum { WIDE = 136, S_BOLD = 1, S_ITALIC = 2, S_LINE = 4 };
enum { ESC = 27, FF = 12, NGLYPH = 200, NPAGE = 100 };
#ifdef __LINCPC__
const char *GLYPHS = "/usr/share/lp/glyphs";
#else
const char *GLYPHS = getenv("LP_GLYPHS");
#endif

int d_small;                            // -c: 132 columns
int d_st;                               // the style the printer is in

// ---- letters as dots ---------------------------------------------------------------------------
char *g_file;                           // the glyphs' file: how many, their characters in order, 8 bytes each
int g_ng;

const char *glyph(unsigned c)           // its 8 rows, or 0
{
    int lo = 0, hi, k, n, fd;
    unsigned v;
    struct stat st;
    if (!g_file) {
        g_ng = 0;
        g_file = "";
        fd = open(GLYPHS, O_RDONLY, 0);
        if (fd >= 0) {
            if (!stat(GLYPHS, &st)) {
                g_file = (char *)malloc(st.st_size);
                for (n = 0; n < (int)st.st_size; n += k) {
                    k = read(fd, g_file + n, st.st_size - n);
                    if (k <= 0)
                        break;
                }
                g_ng = n == (int)st.st_size ? (g_file[0] & 255) | (g_file[1] & 255) << 8 : 0;
            }
            close(fd);
        }
    }
    hi = g_ng;
    while (lo < hi) {
        k = (lo + hi) >> 1;
        v = (g_file[2 + 2 * k] & 255) | (unsigned)(g_file[3 + 2 * k] & 255) << 8;
        if (v == c)
            return g_file + 2 + 2 * g_ng + 8 * k;
        if (v < c)
            lo = k + 1;
        else
            hi = k;
    }
    return 0;
}

int plain(unsigned c)                   // a character that is a picture, as near as ASCII comes
{
    if (c == 0x2018 || c == 0x2019) return '\'';
    if (c == 0x201C || c == 0x201D) return '"';
    if (c == 0x2013 || c == 0x2014) return '-';
    if (c == 0x2022 || c == 0xB7) return '*';
    if (c == 0xA0) return ' ';
    return '?';
}

int ansi(unsigned c)                    // its place in Windows' Latin letters, which PCL and PDF have, or 0
{
    if (c < 127 || (c >= 0xA0 && c < 0x100)) return c;
    if (c == 0x20AC) return 0x80;
    if (c == 0x2026) return 0x85;
    if (c == 0x2018) return 0x91;
    if (c == 0x2019) return 0x92;
    if (c == 0x201C) return 0x93;
    if (c == 0x201D) return 0x94;
    if (c == 0x2022) return 0x95;
    if (c == 0x2013) return 0x96;
    if (c == 0x2014) return 0x97;
    return 0;
}

int cells(unsigned *ch, int n, int all)         // what no letter of the printer's nor of the packs' is: ?
{
    int i, pics = 0;
    for (i = 0; i < n; i++) {
        if (ch[i] < 127 || (all && ansi(ch[i])))
            continue;
        if (glyph(ch[i]))
            pics++;
        else
            ch[i] = plain(ch[i]);
    }
    return pics;
}

// ---- ESC/P: Epson's, and what follows them, the Amstrad DMP 2000 and 3000 too -------------------
void e_cmd(int c, int n)
{
    o_ch(ESC);
    o_ch(c);
    if (n >= 0)
        o_ch(n);
}

void e_style(int st)
{
    if ((st ^ d_st) & S_BOLD)
        e_cmd(st & S_BOLD ? 'E' : 'F', -1);
    if ((st ^ d_st) & S_ITALIC)
        e_cmd(st & S_ITALIC ? '4' : '5', -1);
    if ((st ^ d_st) & S_LINE)
        e_cmd('-', (st & S_LINE) != 0);
    d_st = st;
}

// the letters that are pictures, their rows from..from+6 on the wires 6 to 0 (pins 2 to 8), 12 dots a letter
void e_dots(unsigned *ch, int n, int from, int big)
{
    int i, k, r, c, b, last = -1, w = big ? 24 : d_small ? 7 : 12;
    const char *g;
    for (i = 0; i < n; i++)
        if (ch[i] >= 127)
            last = i;
    for (i = 0; i <= last; i++) {
        if (ch[i] < 127) {
            o_ch(' ');
            continue;
        }
        g = glyph(ch[i]);
        e_cmd('L', w);
        o_ch(0);
        for (k = 0; k < w; k++) {
            c = 128 >> k * 8 / w;
            b = 0;
            for (r = 0; r < 7; r++) {
                b <<= 1;
                if (from + r < 8 && g[from + r] & c)
                    b |= 1;
            }
            o_ch(b);
        }
    }
    o_ch('\r');
}

int e_line(unsigned *ch, char *st, int n, int big)
{
    int i, low = 0, pics = cells(ch, n, 0);
    if (big)
        e_cmd('W', 1);
    if (pics) {
        e_style(0);
        e_dots(ch, n, 0, big);          // (a dot above the letters: they use the pins 1 to 7)
        e_cmd('J', 3);
        for (i = 0; i < n; i++)
            if (ch[i] >= 127 && glyph(ch[i])[7])
                low = 1;
    }
    for (i = 0; i < n; i++) {
        if (st[i] != d_st)
            e_style(st[i]);
        o_ch(ch[i] < 127 ? ch[i] : ' ');
    }
    e_style(0);
    o_ch('\r');
    if (low) {
        e_cmd('J', 18);
        e_dots(ch, n, 7, big);
    }
    if (big)
        e_cmd('W', 0);
    e_cmd('J', low ? 15 : pics ? 33 : 36);      // (36/216 inch: six lines an inch)
    return 1;
}

// ---- PCL 5: laser printers -----------------------------------------------------------------------
int d_row;                              // the line of the page that comes next

void p_cmd(const char *s, int n, int c)
{
    o_ch(ESC);
    o_text(s);
    o_int(n);
    o_ch(c);
}

void p_font(int st, int big)
{
    o_text(big ? "\033(s0p8h15v" : d_small ? "\033(s0p20h6v" : "\033(s0p12h10v");
    o_text(st & S_ITALIC ? "1s" : "0s");
    o_text(st & S_BOLD ? "3b4099T" : "0b4099T");
    o_text(st & S_LINE ? "\033&d0D" : "\033&d@");
    d_st = st;
}

int p_line(unsigned *ch, char *st, int n, int big)
{
    int i, k, r, m, x, y = 220 + d_row * 50, left = p_letter ? 200 : 169, ten = big ? 375 : d_small ? 150 : 250;
    cells(ch, n, 1);
    if (big)
        y += 30;
    p_font(0, big);
    for (i = 0; i < n; i = k) {
        x = left + (int)((long)i * ten / 10);
        if (ansi(ch[i])) {
            p_cmd("*p", x, 'x');
            o_int(y);
            o_ch('Y');
            for (k = i; k < n && ansi(ch[k]); k++) {
                if (st[k] != d_st)
                    p_font(st[k], big);
                o_ch(ansi(ch[k]));
            }
            continue;
        }
        m = d_small || big ? 1 : 8;     // (8 letters of 24 dots on places of 25)
        for (k = i; k < n && k - i < m && !ansi(ch[k]); k++)
            ;
        p_cmd("*p", x, 'x');
        o_int(y - (big ? 28 : d_small ? 14 : 21));
        o_ch('Y');
        p_cmd("*t", big ? 75 : d_small ? 150 : 100, 'R');
        o_text("\033*r1A");
        for (r = 0; r < 8; r++) {
            p_cmd("*b", k - i, 'W');
            for (m = i; m < k; m++)
                o_ch(glyph(ch[m])[r]);
        }
        o_text("\033*rB");
    }
    return big ? 2 : 1;
}

// ---- PDF -----------------------------------------------------------------------------------------
// Written from its beginning to its end, as a printer or a pipe wants it. Objects 1 the catalogue, 2 the pages'
// list, 3 to 6 Courier in its four styles, 7 the letters that are pictures (a Type 3 font); then as they come.
enum { NOBJ = 520 };
unsigned long *f_off;                   // where each object begins
int f_no;                               // the last number given
int *f_page, f_np;                      // the pages' objects
unsigned *f_cp;                         // the letters used that are pictures: their codes are 1, 2, 3...
int f_nc;
unsigned long f_begin;                  // where the stream of the page begins
int f_cont;                             // its object; its length is the next
int f_pic;                              // the picture on this page: its object, or 0

int f_new() { return ++f_no; }

void f_obj(int k)
{
    f_off[k] = o_all;
    o_int(k);
    o_text(" 0 obj\n");
}

void f_ref(int k)
{
    o_int(k);
    o_text(" 0 R ");
}

void f_ten(int n)                       // a tenth of a point
{
    o_int(n / 10);
    o_ch('.');
    o_ch('0' + n % 10);
    o_ch(' ');
}

void f_start()
{
    int i;
    f_off = (unsigned long *)malloc(NOBJ * 4);
    f_page = (int *)malloc(NPAGE * sizeof(int));
    f_cp = (unsigned *)malloc(NGLYPH * sizeof(int));
    f_no = 7;
    f_np = f_nc = 0;
    o_text("%PDF-1.4\n%\342\343\317\323\n");
    f_obj(1);
    o_text("<</Type/Catalog/Pages 2 0 R>>endobj\n");
    for (i = 0; i < 4; i++) {
        f_obj(3 + i);
        o_text("<</Type/Font/Subtype/Type1/BaseFont/Courier");
        o_text(i == 0 ? "" : i == 1 ? "-Bold" : i == 2 ? "-Oblique" : "-BoldOblique");
        o_text("/Encoding/WinAnsiEncoding>>endobj\n");
    }
}

void f_begin_page()
{
    int k = f_new();
    f_page[f_np++] = k;
    f_cont = f_new();
    f_new();                            // (its length)
    f_obj(k);
    o_text("<</Type/Page/Parent 2 0 R/MediaBox[0 0 ");
    o_text(p_letter ? "612 792" : "595 842");
    o_text("]/Resources<</Font<</F0 3 0 R/F1 4 0 R/F2 5 0 R/F3 6 0 R/G 7 0 R>>");
    if (f_pic) {
        o_text("/XObject<</X ");
        f_ref(f_pic);
        o_text(">>");
    }
    o_text(">>/Contents ");
    f_ref(f_cont);
    o_text(">>endobj\n");
    f_obj(f_cont);
    o_text("<</Length ");
    f_ref(f_cont + 1);
    o_text(">>stream\n");
    f_begin = o_all;
}

void f_end_page()
{
    unsigned long n = o_all - f_begin;
    o_text("endstream endobj\n");
    f_obj(f_cont + 1);
    o_long(n, 1);
    o_text(" endobj\n");
}

int f_code(unsigned c)                  // the code of a letter that is a picture
{
    int i;
    for (i = 0; i < f_nc; i++)
        if (f_cp[i] == c)
            return i + 1;
    if (f_nc == NGLYPH)
        return 0;
    f_cp[f_nc] = c;
    return ++f_nc;
}

int f_y() { return (p_letter ? 7920 : 8420) - 590 - d_row * 120; }
int f_x() { return p_letter ? 660 : 575; }

int f_line(unsigned *ch, char *st, int n, int big)
{
    int i, k, c, y = f_y(), size = big ? 15 : d_small ? 6 : 10, cell = big ? 90 : d_small ? 36 : 60;
    if (big)
        y -= 80;
    cells(ch, n, 1);
    while (n && ch[n - 1] == ' ' && !(st[n - 1] & S_LINE))
        n--;
    if (n) {
        o_text("BT ");
        f_ten(f_x());
        f_ten(y);
        o_text("Td");
        for (i = 0; i < n; i = k) {
            if (ansi(ch[i])) {
                o_text(" /F");
                o_ch('0' + (st[i] & 3));
                o_ch(' ');
                o_int(size);
                o_text(" Tf (");
                for (k = i; k < n && (st[k] & 3) == (st[i] & 3) && (c = ansi(ch[k])) != 0; k++) {
                    if (c == '(' || c == ')' || c == '\\')
                        o_ch('\\');
                    o_ch(c);
                }
                o_text(") Tj");
            } else {
                o_text(" /G ");
                o_int(size);
                o_text(" Tf <");
                for (k = i; k < n && !ansi(ch[k]); k++)
                    o_hex(f_code(ch[k]));
                o_text("> Tj");
            }
        }
        o_text(" ET\n");
        for (i = 0; i < n; i = k + 1) {
            for (k = i; k < n && st[k] & S_LINE; k++)
                ;
            if (k > i) {
                f_ten(f_x() + i * cell);
                f_ten(y - 15);
                f_ten((k - i) * cell);
                o_text("0.5 re f\n");
            }
        }
    }
    return big ? 2 : 1;
}

void f_unicode()                        // what a reader copies when it copies such letters
{
    int i, k;
    o_text("/CIDInit/ProcSet findresource begin 12 dict begin begincmap/CMapName/U def/CMapType 2 def\n"
           "1 begincodespacerange<00><FF>endcodespacerange\n");
    for (i = 0; i < f_nc; i += 100) {
        k = f_nc - i;
        o_int(k > 100 ? 100 : k);
        o_text(" beginbfchar\n");
        for (k = i; k < f_nc && k < i + 100; k++) {
            o_ch('<');
            o_hex(k + 1);
            o_text("><");
            o_hex(f_cp[k] >> 8);
            o_hex(f_cp[k]);
            o_text(">\n");
        }
        o_text("endbfchar\n");
    }
    o_text("endcmap end end\n");
}

void f_finish()
{
    int i, r, first, uni, len;
    unsigned long at;
    const char *g, *head = "600 0 0 -80 600 560 d1 q 600 0 0 640 0 -80 cm BI/W 8/H 8/IM true/D[1 0]/F/AHx ID ";
    first = f_no + 1;
    f_no += f_nc;
    for (i = 0; i < f_nc; i++) {
        f_obj(first + i);
        o_text("<</Length ");
        o_int(strlen(head) + 16 + 7);
        o_text(">>stream\n");
        o_text(head);
        g = glyph(f_cp[i]);
        for (r = 0; r < 8; r++)
            o_hex(g[r]);
        o_text("> EI Q\nendstream endobj\n");
    }
    uni = f_new();
    len = f_new();
    f_obj(uni);
    o_text("<</Length ");
    f_ref(len);
    o_text(">>stream\n");
    at = o_all;
    f_unicode();
    at = o_all - at;
    o_text("endstream endobj\n");
    f_obj(len);
    o_long(at, 1);
    o_text(" endobj\n");
    f_obj(7);
    o_text("<</Type/Font/Subtype/Type3/FontBBox[0 -80 600 560]/FontMatrix[.001 0 0 .001 0 0]/Resources<<>>/FirstChar 1/LastChar ");
    o_int(f_nc ? f_nc : 1);
    o_text("/Widths[600");
    for (i = 1; i < f_nc; i++)
        o_text(" 600");
    o_text("]/ToUnicode ");
    f_ref(uni);
    o_text("/Encoding<</Differences[1");
    for (i = 1; i <= f_nc; i++) {
        o_text("/g");
        o_int(i);
    }
    o_text("]>>/CharProcs<<");
    for (i = 0; i < f_nc; i++) {
        o_text("/g");
        o_int(i + 1);
        o_ch(' ');
        f_ref(first + i);
    }
    o_text(">>>>endobj\n");
    f_obj(2);
    o_text("<</Type/Pages/Kids[");
    for (i = 0; i < f_np; i++)
        f_ref(f_page[i]);
    o_text("]/Count ");
    o_int(f_np);
    o_text(">>endobj\n");
    at = o_all;
    o_text("xref\n0 ");
    o_int(f_no + 1);
    o_text("\n0000000000 65535 f \n");
    for (i = 1; i <= f_no; i++) {
        o_long(f_off[i], 10);
        o_text(" 00000 n \n");
    }
    o_text("trailer<</Size ");
    o_int(f_no + 1);
    o_text("/Root 1 0 R>>\nstartxref\n");
    o_long(at, 1);
    o_text("\n%%EOF\n");
}

// ---- whichever it is ------------------------------------------------------------------------------
int d_cols(int big)
{
    if (big)
        return p_type == T_EPSON ? (d_small ? 66 : 40) : p_type == T_TEXT ? 80 : 53;
    return d_small ? 132 : 80;
}

int d_rows() { return p_letter ? 58 : 62; }

void d_start()
{
    d_st = 0;
    if (p_type == T_EPSON) {
        e_cmd('@', -1);
        e_cmd('C', p_letter ? 66 : 70);
        if (d_small)
            o_ch(15);
    } else if (p_type == T_PCL) {
        o_text("\033E\033&l");
        o_text(p_letter ? "2A" : "26A");
        o_text("\033&l0O\033&l0E\033(19U");
    } else if (p_type == T_PDF)
        f_start();
}

void d_page_begin()
{
    d_row = 0;
    if (p_type == T_PDF)
        f_begin_page();
}

void d_page_end()
{
    if (p_type == T_PDF)
        f_end_page();
    else
        o_ch(FF);
}

int d_line(unsigned *ch, char *st, int n, int big)
{
    int i;
    if (p_type == T_EPSON)
        return e_line(ch, st, n, big);
    if (p_type == T_PCL)
        return p_line(ch, st, n, big);
    if (p_type == T_PDF)
        return f_line(ch, st, n, big);
    for (i = 0; i < n; i++)
        o_ch(ch[i] < 127 ? ch[i] : plain(ch[i]));
    o_text("\r\n");
    return 1;
}

void d_finish()
{
    if (p_type == T_EPSON)
        e_cmd('@', -1);
    else if (p_type == T_PCL)
        o_text("\033E");
    else if (p_type == T_PDF)
        f_finish();
}
#endif
