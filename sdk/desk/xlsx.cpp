// xlsx.cpp - xlsx: the cells of a spreadsheet (.xlsx, Office Open XML) as lines of text, and back
// (plan item 96; Spreadsheet, calc.cpp, opens and saves through it)
//
//      xlsx file.xlsx [cells]          the first sheet's cells, one a line, to cells or the output
//      xlsx -w cells file.xlsx         a workbook of one sheet from such lines
//
//      on the PC:   tools/lcc.py sdk/desk/xlsx.cpp -o XLSX --pages 44
//
// A line is the cell's name, a TAB, and what was typed into it: a number (12.5), a formula
// (=SUM(A1:A3)), or text; text that would read as one of those starts with ' ('=x, '12). A formula
// may have a third field, its value, which the workbook keeps beside it: read when the workbook has
// it, written when the line has it (a reader that does not compute shows that; Excel and LibreOffice
// compute again, calcPr fullCalcOnLoad).
//
// Read: the zip's directory, then xl/sharedStrings.xml and the first sheet, each inflated into a
// file of /tmp (a window of 4K here; a copy from further back reads the file) and read from there as
// XML: strings (<si>, their <t>, rich text or not), cells (<c r t>, <f>, <v>, <is>). What is left
// aside: styles, dates (they are numbers), more sheets, merged cells; a shared formula's other cells
// keep their values. Written: the parts a workbook needs and nothing more, stored (not compressed).
//
// Charts (plan item 207; chart.h): a line
//      @ TAB kind TAB cells TAB x TAB y TAB w TAB h [TAB what are names]
// kind 1 columns, 2 bars, 3 lines, 4 a pie; A1:C6; its place and size in letters (nine a column) and rows;
// 1 the first row has the series' names, 2 the first column the points', 4 the series are rows. Written
// they are charts of the workbook's, as other programs have them. Read: the first sheet's first three, of
// these kinds, with all the cells they name as their cells (a line without the last field).
#define OO_PARTS 11
#include "ooxml.h"
#ifdef __LINCPC__
#pragma everypart zs os fail attr text_out val
#endif

Entry g_ss, g_sheet;                    // xl/sharedStrings.xml and the sheet (method -1: none)
char g_sheetname[64];

enum { NCH = 3 };
Entry g_drawing, g_chart[NCH];          // xl/drawings/drawing1.xml, xl/charts/chart1.xml ...

void found(const char *name, Entry *e)
{
    if (!strcmp(name, "xl/drawings/drawing1.xml"))
        g_drawing = *e;
    else if (pre(name, "xl/charts/chart") && name[15] >= '1' && name[15] <= '0' + NCH && name[16] == '.')
        g_chart[name[15] - '1'] = *e;
    if (!strcmp(name, "xl/sharedStrings.xml"))
        g_ss = *e;
    else if (pre(name, "xl/worksheets/sheet") && !strchr(name + 14, '/')) {
        // the first sheet: sheet1.xml, or the lowest number
        if (g_sheet.method == -1 || atoi(name + 19) < atoi(g_sheetname + 19)) {
            g_sheet = *e;
            strcpy(g_sheetname, name);
        }
    }
}

void tchar(int c)
{
}

// ---------------------------------------------------------------- reading a workbook
enum { TMAX = 128 };
int g_ns;
char g_t[TMAX], g_f[TMAX], g_v[TMAX];

void strings()                          // sharedStrings.xml: each <si>'s text, one after the other
{
    open_entry(&g_ss);
    int sfd = open(g_tmp[1], O_WRONLY | O_CREAT | O_TRUNC, 0600);
    int ofd = open(g_tmp[2], O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (sfd < 0 || ofd < 0)
        fail("cannot write", g_tmp[1]);
    char w[2];
    g_ofd = sfd;
    unsigned at = 0;
    int in_t = 0, in_ph = 0;
    while (next(g_t, TMAX)) {
        if (in_t && !in_ph) {           // the text of a <t>
            for (char *p = g_t; *p; p++, at++)
                oc(*p);
        }
        if (!strcmp(g_tag, "si")) {
            put2(w, at);
            write(ofd, w, 2);
            g_ns++;
        } else if (!strcmp(g_tag, "t"))
            in_t = !g_empty;
        else if (!strcmp(g_tag, "/t"))
            in_t = 0;
        else if (!strcmp(g_tag, "rPh"))
            in_ph = 1;
        else if (!strcmp(g_tag, "/rPh"))
            in_ph = 0;
    }
    put2(w, at);
    write(ofd, w, 2);
    close(ofd);
    oflush();
    close(sfd);
    g_ofd = 1;
}

void shared(int i, char *s)             // shared string i into s (TMAX)
{
    s[0] = 0;
    if (i < 0 || i >= g_ns)
        return;
    char w[4];
    int fd = open(g_tmp[2], O_RDONLY, 0);
    if (fd < 0)
        return;
    SEEK(fd, 2 * i);
    read(fd, w, 4);
    close(fd);
    unsigned n = get2(w + 2) - get2(w);
    if (n > TMAX - 1)
        n = TMAX - 1;
    fd = open(g_tmp[1], O_RDONLY, 0);
    if (fd < 0)
        return;
    SEEK(fd, get2(w));
    n = read(fd, s, n);
    s[n > 0 ? n : 0] = 0;
    close(fd);
}

int number(const char *s)               // the whole of s is a number
{
    const char *p = s;
    if (*p == '-' || *p == '+')
        p++;
    int d = 0;
    while (*p >= '0' && *p <= '9')
        p++, d++;
    if (*p == '.')
        for (p++; *p >= '0' && *p <= '9'; p++)
            d++;
    if (!d)
        return 0;
    if (*p == 'e' || *p == 'E') {
        p++;
        if (*p == '-' || *p == '+')
            p++;
        if (*p < '0' || *p > '9')
            return 0;
        while (*p >= '0' && *p <= '9')
            p++;
    }
    return !*p;
}

void text_out(const char *s)            // text as a cell's input: ' before what would read otherwise
{
    if (*s == '=' || *s == '\'' || number(s) || !strcmp(s, "TRUE") || !strcmp(s, "FALSE"))
        oc('\'');
    os(s);
}

void sheet()
{
    open_entry(&g_sheet);
    char ref[16], type[16];
    int row = 0, col = 0;
    int where = 0;                      // 1 <f>, 2 <v>, 3 <t> of <is>
    g_f[0] = g_v[0] = g_t[0] = 0;
    char *buf = g_t;
    while (next(buf, TMAX)) {
        if (where == 1)
            strcpy(g_f, g_t);
        else if (where == 2)
            strcpy(g_v, g_t);
        else if (where == 3 && strlen(g_v) + strlen(g_t) < TMAX)
            strcat(g_v, g_t);
        where = 0;
        if (!strcmp(g_tag, "row")) {
            const char *r = attr("r");
            row = *r ? atoi(r) : row + 1;
            col = 0;
        } else if (!strcmp(g_tag, "c")) {
            strcpy(ref, attr("r"));
            strcpy(type, attr("t"));
            if (!ref[0]) {              // no name: the one after the last
                ref[0] = 'A' + col;
                ref[1] = 0;
                if (col > 25) {
                    ref[0] = 'A' + col / 26 - 1;
                    ref[1] = 'A' + col % 26;
                    ref[2] = 0;
                }
                num(row, ref + strlen(ref));
            }
            {
                int c = 0;
                for (char *p = ref; *p >= 'A' && *p <= 'Z'; p++)
                    c = c * 26 + *p - 'A' + 1;
                col = c;
            }
            g_f[0] = g_v[0] = 0;
            if (g_empty)
                continue;
        } else if (!strcmp(g_tag, "f"))
            where = g_empty ? 0 : 1;
        else if (!strcmp(g_tag, "v"))
            where = g_empty ? 0 : 2;
        else if (!strcmp(g_tag, "t"))
            where = g_empty ? 0 : 3;
        else if (!strcmp(g_tag, "/c")) {
            const char *in = g_v;       // what goes out: a formula, a value, text (' before)
            int text = 0;
            if (g_f[0])
                in = 0;
            else if (!strcmp(type, "s")) {
                shared(atoi(g_v), g_t);
                in = g_t;
                text = 1;
            } else if (!strcmp(type, "b"))
                in = atoi(g_v) ? "TRUE" : "FALSE";
            else if (!strcmp(type, "inlineStr") || !strcmp(type, "str") || !strcmp(type, "e"))
                text = 1;
            if (!in || *in) {
                os(ref);
                oc('\t');
                if (!in) {
                    oc('=');
                    os(g_f);
                    if (g_v[0]) {       // its value, as the workbook keeps it
                        oc('\t');
                        os(!strcmp(type, "b") ? (atoi(g_v) ? "TRUE" : "FALSE") : g_v);
                    }
                } else if (text)
                    text_out(in);
                else
                    os(in);
                oc('\n');
            }
            g_f[0] = g_v[0] = 0;
        }
    }
}

int g_r0, g_c0, g_r1, g_c1;             // the cells a chart names, all of them

void span(const char *s)                // Sheet1!$A$2:$A$6: they belong to it
{
    const char *p = strchr(s, '!');
    if (p)
        s = p + 1;
    while (*s) {
        int c = 0, r;
        while (*s == '$' || *s == ':')
            s++;
        while (*s >= 'A' && *s <= 'Z')
            c = c * 26 + *s++ - 'A' + 1;
        if (*s == '$')
            s++;
        r = atoi(s);
        while (*s >= '0' && *s <= '9')
            s++;
        if (!c || r < 1 || (*s && *s != ':'))
            return;
        if (r < g_r0) g_r0 = r;
        if (r > g_r1) g_r1 = r;
        if (c < g_c0) g_c0 = c;
        if (c > g_c1) g_c1 = c;
    }
}

int kind(int k)                         // chart k is read: its kind (0: none of ours), its cells in g_r0 ...
{
    int is = 0;
    g_r0 = g_c0 = 9999;
    g_r1 = g_c1 = 0;
    if (g_chart[k].method == -1)
        return 0;
    open_entry(&g_chart[k]);
    while (next(g_t, TMAX)) {
        if (!strcmp(g_tag, "/f"))
            span(g_t);
        else if (!strcmp(g_tag, "barChart"))
            is = 1;
        else if (!strcmp(g_tag, "barDir") && !strcmp(attr("val"), "bar"))
            is = 2;
        else if (!strcmp(g_tag, "lineChart"))
            is = 3;
        else if (!strcmp(g_tag, "pieChart"))
            is = 4;
    }
    return g_r1 && g_c1 <= 26 ? is : 0;
}

void charts()                           // the lines of the first sheet's
{
    int n = 0, id[NCH], at[NCH][4], v[8], in = 0, what = -1;
    if (g_drawing.method == -1)
        return;
    open_entry(&g_drawing);
    memset((char *)v, 0, sizeof v);
    while (next(g_t, TMAX) && n < NCH) {
        if (what >= 0)                  // the text of a <col>, <colOff>, <row>, <rowOff>: of <from>, of <to>
            v[in + what] = what == 1 ? (int)((atol(g_t) * 9 + 304800) / 609600)         // (a column is 64 pixels,
                           : what == 3 ? atol(g_t) > 95250 : atoi(g_t);                 // a row 20)
        what = -1;
        if (!strcmp(g_tag, "from"))
            in = 0;
        else if (!strcmp(g_tag, "to"))
            in = 4;
        else if (!strcmp(g_tag, "col"))
            what = 0;
        else if (!strcmp(g_tag, "colOff"))
            what = 1;
        else if (!strcmp(g_tag, "row"))
            what = 2;
        else if (!strcmp(g_tag, "rowOff"))
            what = 3;
        else if (!strcmp(g_tag, "chart")) {
            id[n] = atoi(attr("id") + 3) - 1;   // (rId1 is chart1.xml)
            at[n][0] = v[0] * 9 + v[1];
            at[n][1] = v[2] + v[3];
            at[n][2] = v[4] * 9 + v[5] - at[n][0];
            at[n][3] = v[6] + v[7] - at[n][1];
            n++;
        }
    }
    for (int k = 0; k < n; k++) {
        char b[8];
        int is = id[k] >= 0 && id[k] < NCH ? kind(id[k]) : 0;
        if (!is)
            continue;
        os("@\t");
        oc('0' + is);
        oc('\t');
        oc('A' + g_c0 - 1);
        os(num(g_r0, b));
        oc(':');
        oc('A' + g_c1 - 1);
        os(num(g_r1, b));
        for (int i = 0; i < 4; i++) {
            oc('\t');
            os(num(at[k][i] < 0 ? 0 : at[k][i], b));
        }
        oc('\n');
    }
}

int readbook(const char *file, const char *to)
{
    g_file = file;
    g_zfd = open(file, O_RDONLY, 0);
    if (g_zfd < 0)
        fail("cannot open", file);
    g_ss.method = g_sheet.method = g_drawing.method = -1;
    for (int k = 0; k < NCH; k++)
        g_chart[k].method = -1;
    directory();
    if (g_sheet.method == -1)
        fail("no sheet in the workbook", 0);
    if (to) {
        g_ofd = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (g_ofd < 0)
            fail("cannot write", to);
    }
    if (g_ss.method != -1) {
        int o = g_ofd;
        strings();
        g_ofd = o;
    }
    sheet();
    charts();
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

// ---------------------------------------------------------------- writing a workbook
#define c_main "http:/" "/schemas.openxmlformats.org/spreadsheetml/2006/main"

#define g_line g_win                     // (writing: the window is free)

int line(int fd)                        // a line of the cells into g_line: 0 at the end
{
    int n = 0, c;
    while ((c = rbyte()) >= 0 && c != '\n')
        if (c != '\r' && n < 299)
            g_line[n++] = c;
    g_line[n] = 0;
    return c >= 0 || n;
}

char g_ch[NCH][32];                     // the charts' lines

void cells(const char *from)            // sheet1.xml from the lines of from
{
    int nch = 0;
    g_rfd = open(from, O_RDONLY, 0);
    if (g_rfd < 0)
        fail("cannot open", from);
    g_rp = g_rn = 0;
    zs(c_xml);
    zs("<worksheet xmlns=\"");
    zs(c_main);
    zs("\" xmlns:r=\"");
    zs(c_rel);
    zs("\"><sheetData>");
    int row = 0;
    char nb[8];
    while (line(g_rfd)) {
        char *in = strchr(g_line, '\t');
        if (!in || in == g_line)
            continue;
        if (g_line[0] == '@') {
            if (nch < NCH && strlen(in) < 32)
                strcpy(g_ch[nch++], in + 1);
            continue;
        }
        *in++ = 0;
        char *val = strchr(in, '\t');
        if (val)
            *val++ = 0;
        char *p = g_line;
        while (*p >= 'A' && *p <= 'Z')
            p++;
        int r = atoi(p);
        if (p == g_line || r <= 0)
            continue;
        if (r != row) {
            if (row)
                zs("</row>");
            row = r;
            zs("<row r=\"");
            zs(num(r, nb));
            zs("\">");
        }
        zs("<c r=\"");
        zs(g_line);
        if (*in == '=') {               // a formula, with its value if it came
            if (val && *val && !number(val))
                zs(*val == '#' ? "\" t=\"e" : "\" t=\"str");
            zs("\"><f>");
            zesc(in + 1);
            zs("</f>");
            if (val && *val) {
                zs("<v>");
                zesc(val);
                zs("</v>");
            }
        } else if (number(in)) {
            zs("\"><v>");
            zs(in);
            zs("</v>");
        } else if (!strcmp(in, "TRUE") || !strcmp(in, "FALSE")) {
            zs("\" t=\"b\"><v>");
            zs(*in == 'T' ? "1" : "0");
            zs("</v>");
        } else {
            if (*in == '\'')
                in++;
            zs("\" t=\"inlineStr\"><is><t xml:space=\"preserve\">");
            zesc(in);
            zs("</t></is>");
        }
        zs("</c>");
    }
    if (row)
        zs("</row>");
    zs("</sheetData>");
    if (nch)
        zs("<drawing r:id=\"rId1\"/>");
    zs("</worksheet>");
    close(g_rfd);
}

#define c_dr "http:/" "/schemas.openxmlformats.org/drawingml/2006/"

int g_f1[8];                            // a chart's line: kind, r0, c0, r1, c1, what are names; and x, y, w, h
int g_at[4];

void fields(const char *s)              // "1\tA1:C6\t0\t7\t36\t11\t3" into them
{
    g_f1[0] = atoi(s);
    s = strchr(s, '\t');
    for (int k = 0; k < 2 && s; k++) {
        g_f1[2 + k + k] = *++s - 'A';
        g_f1[1 + k + k] = atoi(s + 1);
        if (!k)
            s = strchr(s, ':');
    }
    for (int k = 0; k < 5; k++) {
        s = s ? strchr(s, '\t') : 0;
        int v = s ? atoi(++s) : 0;
        if (k < 4)
            g_at[k] = v;
        else
            g_f1[5] = v;
    }
}

void val(const char *tag, const char *v)        // <c:tag val="v"/>
{
    zs("<c:");
    zs(tag);
    zs(" val=\"");
    zs(v);
    zs("\"/>");
}

void cref(int r0, int c0, int r1, int c1)       // <c:f> with those cells
{
    char b[8];
    zs("<c:f>Sheet1!$");
    zc('A' + c0);
    zc('$');
    zs(num(r0, b));
    if (r0 != r1 || c0 != c1) {
        zs(":$");
        zc('A' + c1);
        zc('$');
        zs(num(r1, b));
    }
    zs("</c:f>");
}

void corner(int x, int y)               // a corner of a chart: the column, how far into it, the row
{
    char b[12];
    zs("<xdr:col>");
    zs(num(x / 9, b));
    zs("</xdr:col><xdr:colOff>");
    long off = (long)(x % 9) * 67734;   // (609600 a column of 64 pixels; a little over a ninth: read back it is that)
    char d[10];
    int k = 9;
    d[9] = 0;
    do {
        d[--k] = '0' + (int)(off % 10);
        off = off / 10;
    } while (off);
    zs(d + k);
    zs("</xdr:colOff><xdr:row>");
    zs(num(y, b));
    zs("</xdr:row><xdr:rowOff>0</xdr:rowOff>");
}

void drawing(int n)                     // where the charts are
{
    char b[8];
    zs(c_xml);
    zs("<xdr:wsDr xmlns:xdr=\"");
    zs(c_dr);
    zs("spreadsheetDrawing\" xmlns:a=\"");
    zs(c_dr);
    zs("main\">");
    for (int k = 0; k < n; k++) {
        fields(g_ch[k]);
        zs("<xdr:twoCellAnchor><xdr:from>");
        corner(g_at[0], g_at[1]);
        zs("</xdr:from><xdr:to>");
        corner(g_at[0] + g_at[2], g_at[1] + g_at[3]);
        zs("</xdr:to><xdr:graphicFrame macro=\"\"><xdr:nvGraphicFramePr><xdr:cNvPr id=\"");
        zs(num(k + 2, b));
        zs("\" name=\"Chart ");
        zs(num(k + 1, b));
        zs("\"/><xdr:cNvGraphicFramePr/></xdr:nvGraphicFramePr><xdr:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"0\" cy=\"0\"/>"
           "</xdr:xfrm><a:graphic><a:graphicData uri=\"");
        zs(c_dr);
        zs("chart\"><c:chart xmlns:c=\"");
        zs(c_dr);
        zs("chart\" xmlns:r=\"");
        zs(c_rel);
        zs("\" r:id=\"rId");
        zs(num(k + 1, b));
        zs("\"/></a:graphicData></a:graphic></xdr:graphicFrame><xdr:clientData/></xdr:twoCellAnchor>");
    }
    zs("</xdr:wsDr>");
}

void axis(const char *id, const char *other, const char *side, int numbers)
{
    zs(numbers ? "<c:valAx>" : "<c:catAx>");
    val("axId", id);
    zs("<c:scaling>");
    val("orientation", "minMax");
    zs("</c:scaling>");
    val("delete", "0");
    val("axPos", side);
    if (numbers)
        zs("<c:majorGridlines/>");
    val("crossAx", other);
    zs(numbers ? "</c:valAx>" : "</c:catAx>");
}

void colour(int k, int line)            // series or slice k: the colours are in the file (there is no theme for them)
{
    zs(line ? "<c:spPr><a:ln w=\"28575\"><a:solidFill><a:srgbClr val=\"" : "<c:spPr><a:solidFill><a:srgbClr val=\"");
    k = k % 6;
    zs(k == 0 ? "F08020" : k == 1 ? "2030E0" : k == 2 ? "202020" : k == 3 ? "20A040" : k == 4 ? "D02020" : "A040C0");
    zs(line ? "\"/></a:solidFill></a:ln></c:spPr>" : "\"/></a:solidFill></c:spPr>");
}

void chart(const char *l)               // one of them
{
    char b[8];
    fields(l);
    int is = g_f1[0], hd = g_f1[5] & 1, lb = g_f1[5] >> 1 & 1, tr = g_f1[5] >> 2, bar = is == 2;
    int r0 = g_f1[1] + hd, c0 = g_f1[2] + lb, r1 = g_f1[3], c1 = g_f1[4], n = tr ? r1 - r0 + 1 : c1 - c0 + 1;
    zs(c_xml);
    zs("<c:chartSpace xmlns:c=\"");
    zs(c_dr);
    zs("chart\" xmlns:a=\"");
    zs(c_dr);
    zs("main\" xmlns:r=\"");
    zs(c_rel);
    zs("\"><c:chart><c:plotArea><c:layout/>");
    zs(is == 4 ? "<c:pieChart>" : is == 3 ? "<c:lineChart>" : "<c:barChart>");
    if (is < 3)
        val("barDir", bar ? "bar" : "col");
    if (is != 4)
        val("grouping", is == 3 ? "standard" : "clustered");
    val("varyColors", is == 4 ? "1" : "0");
    for (int s = 0; s < n && (s < 1 || is != 4); s++) {
        zs("<c:ser>");
        num(s, b);
        val("idx", b);
        val("order", b);
        if (tr ? lb : hd) {
            zs("<c:tx><c:strRef>");
            if (tr)
                cref(r0 + s, c0 - 1, r0 + s, c0 - 1);
            else
                cref(r0 - 1, c0 + s, r0 - 1, c0 + s);
            zs("</c:strRef></c:tx>");
        }
        if (is != 4)
            colour(s, is == 3);
        else
            for (int k = 0; k < (tr ? c1 - c0 : r1 - r0) + 1 && k < 24; k++) {
                zs("<c:dPt>");
                num(k, b);
                val("idx", b);
                colour(k, 0);
                zs("</c:dPt>");
            }
        if (tr ? hd : lb) {
            zs("<c:cat><c:strRef>");
            if (tr)
                cref(r0 - 1, c0, r0 - 1, c1);
            else
                cref(r0, c0 - 1, r1, c0 - 1);
            zs("</c:strRef></c:cat>");
        }
        zs("<c:val><c:numRef>");
        if (tr)
            cref(r0 + s, c0, r0 + s, c1);
        else
            cref(r0, c0 + s, r1, c0 + s);
        zs("</c:numRef></c:val>");
        if (is == 3)
            val("smooth", "0");
        zs("</c:ser>");
    }
    if (is != 4) {
        val("axId", "1");
        val("axId", "2");
    }
    zs(is == 4 ? "</c:pieChart>" : is == 3 ? "</c:lineChart>" : "</c:barChart>");
    if (is != 4) {
        axis("1", "2", bar ? "l" : "b", 0);
        axis("2", "1", bar ? "b" : "l", 1);
    }
    zs("</c:plotArea>");
    if (n > 1 || is == 4) {
        zs("<c:legend>");
        val("legendPos", is == 4 ? "r" : "t");
        zs("</c:legend>");
    }
    val("plotVisOnly", "1");
    zs("</c:chart></c:chartSpace>");
}

const char *g_cname[NCH] = {"xl/charts/chart1.xml", "xl/charts/chart2.xml", "xl/charts/chart3.xml"};

void rel(int id, const char *type, const char *name, const char *end)   // a relationship: a drawing, a chart
{
    char b[8];
    zs("<Relationship Id=\"rId");
    zs(num(id, b));
    zs("\" Type=\"");
    zs(c_rel);
    zs(type);
    zs("\" Target=\"../");
    zs(name);
    zs(end);
}

void rels()
{
    zs(c_xml);
    zs("<Relationships xmlns=\"");
    zs(c_pkg);
    zs("relationships\">");
}

int count(const char *from)             // the charts in the lines: the workbook's list of parts comes first
{
    int n = 0;
    g_rfd = open(from, O_RDONLY, 0);
    g_rp = g_rn = 0;
    if (g_rfd < 0)
        return 0;
    while (line(g_rfd))
        n += g_line[0] == '@';
    close(g_rfd);
    return n > NCH ? NCH : n;
}

int writebook(const char *from, const char *file)
{
    int nch = count(from), part = 5;
    zip_open(file);
    begin(0, "[Content_Types].xml");
    zs(c_xml);
    zs("<Types xmlns=\"");
    zs(c_pkg);
    zs("content-types\"><Default Extension=\"rels\" ContentType=\"");
    zs(c_ct);
    zs("package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>"
       "<Override PartName=\"/xl/workbook.xml\" ContentType=\"");
    zs(c_ct);
    zs("officedocument.spreadsheetml.sheet.main+xml\"/>"
       "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"");
    zs(c_ct);
    zs("officedocument.spreadsheetml.worksheet+xml\"/>");
    if (nch) {
        zs("<Override PartName=\"/xl/drawings/drawing1.xml\" ContentType=\"");
        zs(c_ct);
        zs("officedocument.drawing+xml\"/>");
    }
    for (int k = 0; k < nch; k++) {
        zs("<Override PartName=\"/");
        const char *name = g_cname[k];
        zs(name);
        zs("\" ContentType=\"");
        zs(c_ct);
        zs("officedocument.drawingml.chart+xml\"/>");
    }
    zs("</Types>");
    end(0);
    begin(1, "_rels/.rels");
    zs(c_xml);
    zs("<Relationships xmlns=\"");
    zs(c_pkg);
    zs("relationships\"><Relationship Id=\"rId1\" Type=\"");
    zs(c_rel);
    zs("/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>");
    end(1);
    begin(2, "xl/workbook.xml");
    zs(c_xml);
    zs("<workbook xmlns=\"");
    zs(c_main);
    zs("\" xmlns:r=\"");
    zs(c_rel);
    zs("\"><sheets><sheet name=\"Sheet1\" sheetId=\"1\" r:id=\"rId1\"/></sheets>"
       "<calcPr fullCalcOnLoad=\"1\"/></workbook>");
    end(2);
    begin(3, "xl/_rels/workbook.xml.rels");
    zs(c_xml);
    zs("<Relationships xmlns=\"");
    zs(c_pkg);
    zs("relationships\"><Relationship Id=\"rId1\" Type=\"");
    zs(c_rel);
    zs("/worksheet\" Target=\"worksheets/sheet1.xml\"/></Relationships>");
    end(3);
    begin(4, "xl/worksheets/sheet1.xml");
    cells(from);
    end(4);
    if (nch) {
        begin(5, "xl/worksheets/_rels/sheet1.xml.rels");
        rels();
        rel(1, "/drawing", "drawings/drawing1.xml", "\"/></Relationships>");
        end(5);
        begin(6, "xl/drawings/drawing1.xml");
        drawing(nch);
        end(6);
        begin(7, "xl/drawings/_rels/drawing1.xml.rels");
        rels();
        for (int k = 0; k < nch; k++)
            rel(k + 1, "/chart", g_cname[k] + 3, "\"/>");
        zs("</Relationships>");
        end(7);
        part = 8;
        for (int k = 0; k < nch; k++, part++) {
            begin(part, g_cname[k]);
            chart(g_ch[k]);
            end(part);
        }
    }
    zip_close(part);
    return 0;
}

int main(int argc, char **argv)
{
    for (int i = 0; i < 3; i++) {
        strcpy(g_tmp[i], "/tmp/xlsx");
        num(getpid(), g_tmp[i] + 9);
        strcat(g_tmp[i], i == 0 ? ".x" : i == 1 ? ".s" : ".o");
    }
    g_prog = "xlsx";
    g_notzip = "not a workbook";
    if (argc == 4 && !strcmp(argv[1], "-w"))
        return writebook(argv[2], argv[3]);
    if (argc == 2 || argc == 3)
        return readbook(argv[1], argc == 3 ? argv[2] : 0);
    fail("xlsx file.xlsx [cells]  or  xlsx -w cells file.xlsx", 0);
    return 1;
}
