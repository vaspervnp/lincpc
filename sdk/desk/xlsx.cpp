// xlsx.cpp - xlsx: the cells of a spreadsheet (.xlsx, Office Open XML) as lines of text, and back
// (plan item 96; Spreadsheet, calc.cpp, opens and saves through it)
//
//      xlsx file.xlsx [cells]          the first sheet's cells, one a line, to cells or the output
//      xlsx -w cells file.xlsx         a workbook of one sheet from such lines
//
//      on the PC:   tools/lcc.py sdk/desk/xlsx.cpp -o XLSX --pages 40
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
#include "ooxml.h"
#ifdef __LINCPC__
#pragma everypart zs os fail attr text_out
#endif

Entry g_ss, g_sheet;                    // xl/sharedStrings.xml and the sheet (method -1: none)
char g_sheetname[64];

void found(const char *name, Entry *e)
{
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

int readbook(const char *file, const char *to)
{
    g_file = file;
    g_zfd = open(file, O_RDONLY, 0);
    if (g_zfd < 0)
        fail("cannot open", file);
    g_ss.method = g_sheet.method = -1;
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

void cells(const char *from)            // sheet1.xml from the lines of from
{
    g_rfd = open(from, O_RDONLY, 0);
    if (g_rfd < 0)
        fail("cannot open", from);
    g_rp = g_rn = 0;
    zs(c_xml);
    zs("<worksheet xmlns=\"");
    zs(c_main);
    zs("\"><sheetData>");
    int row = 0;
    char nb[8];
    while (line(g_rfd)) {
        char *in = strchr(g_line, '\t');
        if (!in || in == g_line)
            continue;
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
    zs("</sheetData></worksheet>");
    close(g_rfd);
}

int writebook(const char *from, const char *file)
{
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
    zs("officedocument.spreadsheetml.worksheet+xml\"/></Types>");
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
    zip_close(5);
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
