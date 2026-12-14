// editmd.cs - editmdcs, the Markdown editor of editmd.cpp in C# (plan item 67)
//
//      editmdcs [FILE.md]
//
//      on the PC:   tools/lcs.py sdk/examples/editmd.cs -o EDITMDCS --pages 72
//
// The same keys and the same page as editmd (sdk/examples/editmd.cpp, where they are described):
// ^O open, ^S save, ^W save as, ^N new, ^P the page, ^F find, ^K ^C ^X ^V select, copy, cut and paste,
// ^Q quit, ESC the menu. The page is drawn in Mode 2 (LinCPC.Graphics) with the CPC's font made bold,
// slanted, underlined, inverse or twice as high, a glyph at a time as the page needs it. In a window
// or over telnet the terminal shows the page.
//
// The difference: C# is slower, so the page is laid out as it is shown, from the cursor's line, and
// not all of it first; its bottom line says the line of the file at its top.
using System;
using System.IO;
using System.Runtime.InteropServices;
using LinCPC.Graphics;

return Editor.Run(args);

static class Editor
{
    [DllImport("libc")] static extern short write(short fd, byte[] buf, short n);
    [DllImport("libc")] static extern short read(short fd, byte[] buf, short n);
    [DllImport("libc")] static extern short ttymode(short fd, short flags);
    [DllImport("libc", EntryPoint = "memcpy")] static extern void peek(byte[] to, short address, short n);

    const int TextMax = 6144, ClipMax = 512;
    const int KUp = 256, KDown = 257, KLeft = 258, KRight = 259, KDel = 260, KHome = 261, KEnd = 262,
              KPgUp = 263, KPgDn = 264, KEsc = 265, KNone = 266, CAll = 512, CAbout = 513;
    const short Raw = 0, NoDelay = 16, Cooked = 7;

    // ---- the text: one array, the lines ended by \n ----
    static byte[] text = new byte[TextMax];
    static int len, cur, top, mark, cy, topy, left, want = -1, need;
    static bool marked, changed;
    static byte[] clip = new byte[ClipMax];
    static int clipLen;
    static string fname = "", found = "", msg = "";
    static int cols = 80, rows = 24, H;

    static int LineStart(int o)
    {
        while (o > 0 && text[o - 1] != 10)
            o--;
        return o;
    }

    static int LineEnd(int o)
    {
        while (o < len && text[o] != 10)
            o++;
        return o;
    }

    static void MoveTo(int n)
    {
        while (cur < n)
            if (text[cur++] == 10)
                cy++;
        while (cur > n)
            if (text[--cur] == 10)
                cy--;
    }

    static bool Insert(byte[] s, int n)
    {
        if (len + n > TextMax)
        {
            msg = "The text is full: 6144 characters at most";
            return false;
        }
        Array.Copy(text, cur, text, cur + n, len - cur);
        Array.Copy(s, 0, text, cur, n);
        len += n;
        if (marked && mark >= cur)
            mark += n;
        for (int i = 0; i < n; i++)
            if (s[i] == 10)
                cy++;
        cur += n;
        changed = true;
        return true;
    }

    static void Erase(int n)
    {
        if (n > len - cur)
            n = len - cur;
        if (n <= 0)
            return;
        Array.Copy(text, cur + n, text, cur, len - cur - n);
        len -= n;
        if (marked && mark > cur)
            mark = mark >= cur + n ? mark - n : cur;
        changed = true;
    }

    // ---- the terminal ----
    static byte[] obuf = new byte[256];
    static int on;

    static void Flush()
    {
        if (on > 0)
            write(1, obuf, (short)on);
        on = 0;
    }

    static void Outc(int c)
    {
        if (on == 256)
            Flush();
        obuf[on++] = (byte)c;
    }

    static void Out(string s)
    {
        for (int i = 0; i < s.Length; i++)
        {
            if (on == 256)
                Flush();
            obuf[on++] = (byte)s[i];
        }
    }

    static void OutPad(string s, int width)
    {
        int n = s.Length;
        for (int i = 0; i < width; i++)
        {
            if (on == 256)
                Flush();
            obuf[on++] = (byte)(i < n ? s[i] : ' ');
        }
    }

    static void OutText(int from, int n)        // characters of the text as they are
    {
        while (n > 0)
        {
            if (on == 256)
                Flush();
            int k = 256 - on < n ? 256 - on : n;
            Array.Copy(text, from, obuf, on, k);
            on += k;
            from += k;
            n -= k;
        }
    }

    static void At(int row, int col) { Out("\e[" + (row + 1) + ";" + (col + 1) + "H"); }
    static void Inverse(bool yes) { Out(yes ? "\e[7m" : "\e[0m"); }
    static void Eol() { Out("\e[0K"); }
    static void Cursor(bool yes) { Out(yes ? "\e[?25h" : "\e[?25l"); }

    static byte[] kb = new byte[1];
    static int pending = -1;

    // The next key; a cursor key comes as ESC [ and a letter, more keys from a PC (telnet) as ESC [ n ~
    static int NextKey()
    {
        Flush();
        if (pending >= 0)
        {
            int p = pending;
            pending = -1;
            return p;
        }
        if (read(0, kb, 1) <= 0)
            return -1;
        if (kb[0] != 27)
            return kb[0];
        int k = KEsc, n = 0;
        ttymode(0, NoDelay);
        bool got = read(0, kb, 1) > 0;
        if (got && kb[0] != '[' && kb[0] != 'O')
            pending = kb[0];
        else if (got && read(0, kb, 1) > 0)
        {
            int c = kb[0];
            while (c >= '0' && c <= '9')
            {
                n = n * 10 + (c - '0');
                c = read(0, kb, 1) > 0 ? kb[0] : '~';
            }
            k = c == 'A' ? KUp : c == 'B' ? KDown : c == 'C' ? KRight : c == 'D' ? KLeft
                : c == 'H' || n == 1 || n == 7 ? KHome : c == 'F' || n == 4 || n == 8 ? KEnd
                : n == 3 ? KDel : n == 5 ? KPgUp : n == 6 ? KPgDn : KNone;
        }
        ttymode(0, Raw);
        return k;
    }

    // ---- the editing screen ----
    static void DrawLine(int row, int off, int sa, int sb)
    {
        int e = LineEnd(off), p = off + left;
        int n = e - p < cols ? e - p : cols;
        At(row, 0);
        if (n > 0)
        {
            if (!marked || sb <= p || sa >= p + n)
                OutText(p, n);
            else
            {
                int a = sa > p ? sa : p, b = sb < p + n ? sb : p + n;
                OutText(p, a - p);
                Inverse(true);
                OutText(a, b - a);
                Inverse(false);
                OutText(b, p + n - b);
            }
        }
        if (n < cols)
            Eol();
    }

    // The top and bottom lines are drawn again only where they changed: C# is slow, and a key should
    // cost as little as can be.
    static string shownName, shownMsg;
    static bool shownChanged;
    static int shownLine = -1, shownCol = -1;

    static void DrawTop(int col)
    {
        if (fname != shownName || changed != shownChanged || need == 3)
        {
            At(0, 0);
            Inverse(true);
            Out(" editmdcs  ");
            OutPad(fname.Length > 0 ? fname : "(no name)", cols - 34);
            Out(changed ? " * " : "   ");
            shownName = fname;
            shownChanged = changed;
            shownLine = -1;
        }
        else if (cy == shownLine && col == shownCol)
            return;
        else
        {
            At(0, cols - 20);
            Inverse(true);
        }
        OutPad("line " + (cy + 1) + "  col " + (col + 1), 20);
        Inverse(false);
        shownLine = cy;
        shownCol = col;
    }

    static void DrawBottom()
    {
        if (msg == shownMsg && need != 3)
            return;
        shownMsg = msg;
        At(rows - 1, 0);
        if (msg.Length > 0)
        {
            Inverse(true);
            OutPad(msg, cols - 1);
            Inverse(false);
        }
        else
            OutPad("^O open  ^S save  ^P preview  ^K mark  ESC menu  ^Q quit", cols - 1);
    }

    static void Refresh()
    {
        int ls = LineStart(cur), col = cur - ls, sa = mark, sb = cur;
        if (cy < topy)
        {
            top = ls;
            topy = cy;
            need = 2;
        }
        else if (cy >= topy + H)
        {
            int t = ls;
            topy = cy;
            while (topy > cy - H + 1 && t > 0)
            {
                t = LineStart(t - 1);
                topy--;
            }
            top = t;
            need = 2;
        }
        if (col < left || col >= left + cols)
        {
            left = col - cols / 2;
            if (left < 0)
                left = 0;
            need = 2;
        }
        if (sa > sb)
        {
            sa = cur;
            sb = mark;
        }
        Cursor(false);
        DrawTop(col);
        DrawBottom();
        if (need >= 2)
        {
            int t = top;
            for (int r = 1; r <= H; r++)
                if (t <= len)
                {
                    DrawLine(r, t, sa, sb);
                    t = LineEnd(t) + 1;
                }
                else
                {
                    At(r, 0);
                    Eol();
                }
        }
        else if (need == 1)
            DrawLine(cy - topy + 1, ls, sa, sb);
        need = 0;
        At(cy - topy + 1, col - left);
        Cursor(true);
    }

    // A question on the bottom line: the answer, or null for ESC.
    static string Ask(string q, string answer)
    {
        shownMsg = null;                        // (the bottom line is the question's now)
        for (;;)
        {
            At(rows - 1, 0);
            Inverse(true);
            Out(q);
            Inverse(false);
            Out(answer);
            Eol();
            int k = NextKey();
            if (k == 13 || k == 10)
            {
                msg = "";
                return answer;
            }
            if (k == 27 || k == KEsc || k < 0)
            {
                msg = "";
                return null;
            }
            if ((k == 127 || k == 8) && answer.Length > 0)
                answer = answer.Substring(0, answer.Length - 1);
            else if (k >= 32 && k < 127 && answer.Length < 47)
                answer += (char)k;
        }
    }

    static int Yes(string q)                    // 1 yes, 0 no, -1 ESC
    {
        shownMsg = null;
        At(rows - 1, 0);
        Inverse(true);
        OutPad(q, cols - 1);
        Inverse(false);
        for (;;)
        {
            int k = NextKey();
            if (k == 'y' || k == 'Y')
                return 1;
            if (k == 'n' || k == 'N')
                return 0;
            if (k == 27 || k == KEsc || k < 0)
                return -1;
        }
    }

    // ---- files ----
    static void Reset()
    {
        cur = top = mark = cy = topy = left = 0;
        marked = changed = false;
        need = 3;                               // (3: the top and bottom lines too)
    }

    static void Load(string path)
    {
        Reset();
        len = 0;
        fname = path;
        if (!File.Exists(path))
        {
            msg = "A new file";
            return;
        }
        try
        {
            using var f = new FileStream(path, FileMode.Open, FileAccess.Read);
            int n;
            while (len < TextMax && (n = f.Read(text, len, TextMax - len)) > 0)
                len += n;
            if (len == TextMax && f.Read(kb, 0, 1) > 0)
            {
                len = 0;
                fname = "";
                msg = "That file is too long: 6144 characters at most";
                return;
            }
        }
        catch (Exception)
        {
            len = 0;
            msg = "It could not be read";
            return;
        }
        int j = 0;
        for (int i = 0; i < len; i++)            // a PC's line ends: \r\n
        {
            byte b = text[i];
            if (b != 13)
                text[j++] = b == 9 ? (byte)32 : b;
        }
        len = j;
    }

    static bool Save()
    {
        if (fname.Length == 0)
            return SaveAs();
        try
        {
            using var f = new FileStream(fname, FileMode.Create, FileAccess.Write);
            f.Write(text, 0, len);
        }
        catch (Exception)
        {
            msg = "It could not be saved";
            return false;
        }
        changed = false;
        msg = "Saved";
        return true;
    }

    static bool SaveAs()
    {
        string name = Ask("Save as: ", fname);
        if (name == null || name.Length == 0)
            return false;
        fname = name;
        return Save();
    }

    static bool MayLeave()
    {
        if (!changed)
            return true;
        int r = Yes("The text has changed. Save it? (y/n, ESC: stay)");
        msg = "";
        if (r == 1)
            return Save();
        return r == 0;
    }

    // ---- the page: what the marks mean ----
    const int SBold = 1, SItal = 2, SUnder = 4, SCode = 8;
    const int LText = 0, LH1 = 1, LH2 = 2, LH3 = 3, LRule = 4, LFence = 5, LCode = 6;
    const byte CBullet = 1, CBar = 2;
    const int Cells = 256, MaxW = 40, MaxRows = 160;

    static byte[] cch = new byte[Cells], cst = new byte[Cells];
    static int ncell, indent, kind, W, lastOff = -1, lastCode;
    static short[] wb = new short[MaxW], we = new short[MaxW];
    static int nw;

    static void Cell(int c, int st)
    {
        if (ncell < Cells)
        {
            cch[ncell] = (byte)(c < 32 && c != CBullet && c != CBar || c > 127 ? '?' : c);
            cst[ncell] = (byte)st;
            ncell++;
        }
    }

    static bool Alnum(int c) => (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');

    static bool IsRule(int p, int e, int c)
    {
        int n = 0;
        for (; p < e; p++)
            if (text[p] == c)
                n++;
            else if (text[p] != ' ')
                return false;
        return n >= 3;
    }

    static bool IsFence(int p) => p + 2 < len && text[p] == '`' && text[p + 1] == '`' && text[p + 2] == '`';

    // The line of the file at off made into cells and cut into rows of W: their number.
    static int Layout(int off, int incode)
    {
        int e = LineEnd(off), p = off, st = 0, bas = 0, close = -1, after = 0, n = 0;
        ncell = 0;
        indent = 0;
        kind = LText;
        lastOff = off;
        lastCode = incode;
        if (IsFence(off) && e - off >= 3)
        {
            kind = LFence;
            return 0;
        }
        if (incode != 0)
        {
            kind = LCode;
            for (; p < e; p++)
                Cell(text[p], SCode);
        }
        else
        {
            while (p < e && text[p] == ' ')
            {
                p++;
                n++;
            }
            int c = p < e ? text[p] : 0;
            if (c == '#')
            {
                int q = p;
                while (q < e && text[q] == '#')
                    q++;
                if (q == e || text[q] == ' ')
                {
                    int h = q - p;
                    kind = h == 1 ? LH1 : h == 2 ? LH2 : LH3;
                    p = q;
                    while (p < e && text[p] == ' ')
                        p++;
                    bas = kind == LH2 ? SBold | SUnder : SBold;
                }
            }
            else if ((c == '-' || c == '*' || c == '_') && IsRule(p, e, c))
            {
                kind = LRule;
                return 1;
            }
            else if (c == '>')
            {
                p++;
                if (p < e && text[p] == ' ')
                    p++;
                Cell(CBar, 0);
                Cell(' ', 0);
                bas = SItal;
            }
            else if ((c == '-' || c == '*' || c == '+') && p + 1 < e && text[p + 1] == ' ')
            {
                for (int i = 0; i < n && i < 16; i++)
                    Cell(' ', 0);
                Cell(' ', 0);
                Cell(CBullet, 0);
                Cell(' ', 0);
                p += 2;
            }
            else if (c >= '0' && c <= '9')
            {
                int q = p;
                while (q < e && text[q] >= '0' && text[q] <= '9')
                    q++;
                if (q < e && text[q] == '.' && (q + 1 == e || text[q + 1] == ' '))
                {
                    for (int i = 0; i < n && i < 16; i++)
                        Cell(' ', 0);
                    Cell(' ', 0);
                    for (; p <= q; p++)
                        Cell(text[p], 0);
                    Cell(' ', 0);
                    p = q + 2;
                }
            }
            indent = ncell;
            st = bas;
            while (p < e)
            {
                c = text[p];
                if ((st & SCode) != 0)              // in `code` only ` counts
                {
                    if (c == '`')
                        st &= ~SCode;
                    else
                        Cell(c, st);
                    p++;
                }
                else if (p == close)                // the end of a link's text: where it leads is not shown
                {
                    st = (st & ~SUnder) | (bas & SUnder);
                    p = after;
                    close = -1;
                }
                else if (c == '\\' && p + 1 < e)
                {
                    Cell(text[p + 1], st);
                    p += 2;
                }
                else if (c == '`')
                {
                    st |= SCode;
                    p++;
                }
                else if ((c == '*' || c == '_') && p + 1 < e && text[p + 1] == c)
                {
                    st ^= SBold;
                    p += 2;
                }
                else if (c == '*' || (c == '_' && !(p > off && Alnum(text[p - 1]) && p + 1 < e && Alnum(text[p + 1]))))
                {
                    st ^= SItal;
                    p++;
                }
                else if (c == '!' && p + 1 < e && text[p + 1] == '[')
                    p++;
                else if (c == '[' && close < 0 && LinkAt(p, e))
                {
                    close = linkClose;
                    after = linkAfter;
                    st |= SUnder;
                    p++;
                }
                else
                {
                    Cell(c, st);
                    p++;
                }
            }
        }
        // the rows: each as long as W allows, cut at a blank; the rows after the first begin at indent
        if (indent > W / 2)
            indent = 0;
        nw = 0;
        int k = 0;
        while (nw < MaxW)
        {
            int avail = W - (nw > 0 ? indent : 0);
            wb[nw] = (short)k;
            if (ncell - k <= avail)
            {
                we[nw++] = (short)ncell;
                break;
            }
            int j = k + avail, b = j;
            if (kind != LCode)
                while (b > k && cch[b] != ' ')
                    b--;
            if (b > k && kind != LCode)
            {
                we[nw++] = (short)b;
                k = b + 1;
            }
            else
            {
                we[nw++] = (short)j;
                k = j;
            }
        }
        return nw;
    }

    static int linkClose, linkAfter;

    static bool LinkAt(int at, int end)         // [text](to): linkClose and linkAfter, where the text ends and what follows
    {
        int q = at + 1;
        while (q < end && text[q] != ']')
            q++;
        if (q + 1 >= end || text[q + 1] != '(')
            return false;
        int i = q + 2;
        while (i < end && text[i] != ')')
            i++;
        if (i >= end)
            return false;
        linkClose = q;
        linkAfter = i + 1;
        return true;
    }

    // The rows of the page that are laid out: those of the lines from firstOff to nextOff, at most
    // MaxRows of them (a C# program has some 14K of heap, whatever its pages): rows that come in at one
    // end push the lines at the other end out.
    static short[] rowOff = new short[MaxRows], rowLine = new short[MaxRows];
    static byte[] rowInfo = new byte[MaxRows];  // which row of its line; bit 6: in a code block, bit 7: the lower half of a big one
    static int nrows, firstOff, firstLine, firstCode, nextOff, nextLine, nextCode, shift;

    static void DropFirst()                     // the first line's rows go; shift says how many
    {
        int k = 1;
        while (k < nrows && rowOff[k] == rowOff[0])
            k++;
        nrows -= k;
        Array.Copy(rowOff, k, rowOff, 0, nrows);
        Array.Copy(rowLine, k, rowLine, 0, nrows);
        Array.Copy(rowInfo, k, rowInfo, 0, nrows);
        shift += k;
        firstOff = nrows > 0 ? rowOff[0] : nextOff;
        firstLine = nrows > 0 ? rowLine[0] : nextLine;
        firstCode = nrows > 0 ? (rowInfo[0] >> 6) & 1 : nextCode;
    }

    static void DropLast()                      // the last line's rows go
    {
        int k = nrows - 1;
        while (k > 0 && rowOff[k - 1] == rowOff[nrows - 1])
            k--;
        nextOff = rowOff[k];
        nextLine = rowLine[k];
        nextCode = (rowInfo[k] >> 6) & 1;
        nrows = k;
    }

    static int AddRows(bool front, int off, int line, int incode)    // the rows of a line: how many
    {
        int n = Layout(off, incode), halves = kind == LH1 ? 2 : 1;
        if (n * halves > MaxRows / 4)
            n = MaxRows / 4 / halves;           // (a line that long is cut)
        int total = n * halves;
        while (total > 0 && nrows + total > MaxRows)
            if (front)
                DropLast();
            else
                DropFirst();
        if (total == 0)
            return 0;
        int at = front ? 0 : nrows;
        Array.Copy(rowOff, at, rowOff, at + total, nrows - at);
        Array.Copy(rowLine, at, rowLine, at + total, nrows - at);
        Array.Copy(rowInfo, at, rowInfo, at + total, nrows - at);
        for (int w = 0; w < n; w++)
            for (int h = 0; h < halves; h++, at++)
            {
                rowOff[at] = (short)off;
                rowLine[at] = (short)line;
                rowInfo[at] = (byte)(w | incode << 6 | h << 7);
            }
        nrows += total;
        return total;
    }

    static bool More()                          // the next line's rows behind the others: false at the end
    {
        if (nextOff > len)
            return false;
        int off = nextOff;
        AddRows(false, off, nextLine, nextCode);
        if (kind == LFence)
            nextCode ^= 1;
        nextOff = LineEnd(off) + 1;
        nextLine++;
        return true;
    }

    static int Before()                         // the line before the first one's rows in front: how many
    {
        if (firstOff == 0)
            return 0;
        int off = LineStart(firstOff - 1);
        int code = IsFence(off) ? firstCode ^ 1 : firstCode;
        int n = AddRows(true, off, firstLine - 1, code);
        firstOff = off;
        firstLine--;
        firstCode = code;
        return n == 0 ? -1 : n;                 // (-1: a line without rows, a ```)
    }

    static byte[] rch = new byte[80], rst = new byte[80];
    static int rkind, rhalf, rlen;              // and how far it has more than blanks

    static void MakeRow(int i)
    {
        int w = rowInfo[i] & 63, code = (rowInfo[i] >> 6) & 1, n = 0;
        if (rowOff[i] != lastOff || code != lastCode)
            Layout(rowOff[i], code);
        rkind = kind;
        rhalf = rowInfo[i] >> 7;
        if (w > 0)
        {
            for (; n < indent; n++)
            {
                rch[n] = 32;
                rst[n] = 0;
            }
            if (cch[0] == CBar)
                rch[0] = CBar;
        }
        int from = wb[w], count = we[w] - from;
        if (count > W - n)
            count = W - n;
        Array.Copy(cch, from, rch, n, count);
        Array.Copy(cst, from, rst, n, count);
        n += count;
        byte pad = (byte)(kind == LCode ? SCode : 0);
        rlen = pad != 0 ? W : n;
        for (; n < W; n++)
        {
            rch[n] = 32;
            rst[n] = pad;
        }
    }

    static void Blank()
    {
        rkind = LText;
        rlen = 0;
        for (int n = 0; n < W; n++)
        {
            rch[n] = 32;
            rst[n] = 0;
        }
    }

    static string PageLine(int ptop) => " PREVIEW  line " + (nrows > 0 ? rowLine[ptop] + 1 : 1)
        + "   up/down, left/right: a page   RETURN: back";

    // ---- the page on the console: Mode 2, the CPC's font drawn in styles ----
    // A row is made in gl, 80 bytes by 8 lines, and put on the screen whole (Screen.Blit). gl starts
    // blank, a run of inverse blanks is filled a line at a time with Array.Copy, and the other cells
    // that are not blank get their 8 bytes from glyphs: the CPC's font (read with peek), whose glyphs are made
    // over in a style when a cell of that style has the character (bold, slanted, underlined, inverse,
    // a half of a big one); owner says which style each glyph has now. (A copy of the font for each
    // style would be 1K each; the library's Font draws a glyph in 1.3 ms in Mode 2, 0.1 s a row.)
    static byte[] glyphs = new byte[128 * 8], owner, gl = new byte[640], ones = new byte[80], g8 = new byte[8];
    static readonly byte[] pics = { 0, 0, 0x3C, 0x7E, 0x7E, 0x3C, 0, 0, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18 };

    static void MakeGlyph(int c, int v)         // glyph c in style v (S bits, +16 the upper half of a big one, +32 the lower)
    {
        int st = v & 15, big = v & 48, half = v & 32;
        owner[c] = (byte)v;
        if (c < 3)                              // a bullet and a quote's bar: glyphs 1 and 2
            Array.Copy(pics, (c - 1) << 3, g8, 0, 8);
        else
            peek(g8, (short)(0x3C00 + (c << 3)), 8);    // the CPC's font, as the system keeps it
        if (v == 0)
        {
            Array.Copy(g8, 0, glyphs, c << 3, 8);
            return;
        }
        for (int r = 0; r < 8; r++)
        {
            int src = big != 0 ? (half != 0 ? 4 : 0) + (r >> 1) : r;
            int b = g8[src];
            if ((st & SBold) != 0)
                b |= b >> 1;
            if ((st & SItal) != 0 && src < 4)
                b >>= 1;
            if ((st & SUnder) != 0 && r == 7 && (big == 0 || half != 0))
                b = 255;
            if ((st & SCode) != 0)
                b ^= 255;
            glyphs[(c << 3) + r] = (byte)b;
        }
    }

    static void GfxRow(int y)
    {
        FillGl();
        Screen.Blit(Screen.At(0, y * 8), gl, 0, 80, 8);
    }

    static string bottomText;                   // the page's bottom line, made once for each text it has
    static byte[] bottomGl;

    static void BottomRow(string s)
    {
        if (s != bottomText)
        {
            TextRow(s);
            FillGl();
            bottomGl ??= new byte[640];
            Array.Copy(gl, bottomGl, 640);
            bottomText = s;
        }
        Screen.Blit(Screen.At(0, 24 * 8), bottomGl, 0, 80, 8);
    }

    static void FillGl()                        // rch and rst into gl
    {
        Array.Clear(gl);
        if (rkind == LRule)
            Array.Copy(ones, 0, gl, 240, 80);
        else
        {
            int big = rkind == LH1 ? (rhalf != 0 ? 32 : 16) : 0;
            for (int i = 0; i < rlen; i++)
            {
                int c = rch[i], v = rst[i] | big;
                if (c == ' ')
                {
                    if (v == 0)
                        continue;
                    if (v == SCode)                 // inverse blanks: the run of them at once
                    {
                        int j = i + 1;
                        while (j < rlen && rch[j] == ' ' && rst[j] == SCode)
                            j++;
                        for (int k = 0; k < 640; k += 80)
                            Array.Copy(ones, 0, gl, k + i, j - i);
                        i = j - 1;
                        continue;
                    }
                }
                if (owner[c] != v)
                    MakeGlyph(c, v);
                int g = c << 3;
                gl[i] = glyphs[g];
                gl[i + 80] = glyphs[g + 1];
                gl[i + 160] = glyphs[g + 2];
                gl[i + 240] = glyphs[g + 3];
                gl[i + 320] = glyphs[g + 4];
                gl[i + 400] = glyphs[g + 5];
                gl[i + 480] = glyphs[g + 6];
                gl[i + 560] = glyphs[g + 7];
            }
        }
    }

    static void TextRow(string s)               // the bottom line of the page, inverse
    {
        rkind = LText;
        rlen = 80;
        for (int n = 0; n < 80; n++)
        {
            rch[n] = (byte)(n < s.Length ? s[n] : ' ');
            rst[n] = SCode;
        }
    }

    // ptop within the rows that are laid out, with a page of them behind it where the text has them
    static int Fit(int ptop, int ph)
    {
        shift = 0;
        while (ptop - shift + ph > nrows && More())
        {
        }
        ptop -= shift;
        if (ptop > nrows - ph)
            ptop = nrows - ph;
        while (ptop < 0)
        {
            int n = Before();
            if (n == 0)
                return 0;
            if (n > 0)
                ptop += n;
        }
        return ptop;
    }

    static int Moved(int ptop, int oldOff, int oldInfo)     // 1: the old top row is now the second, -1: it was
    {                                                       // the second and is the top one now, 0: neither
        if (ptop + 1 < nrows && rowOff[ptop + 1] == oldOff && rowInfo[ptop + 1] == oldInfo)
            return -1;
        if (ptop > 0 && rowOff[ptop - 1] == oldOff && rowInfo[ptop - 1] == oldInfo)
            return 1;
        return 0;
    }

    static void PreviewGfx()
    {
        const int ph = 24;
        int ptop = Fit(0, ph), last = -1, held = 0, step = 0;
        bool all = true;
        Screen.SetInk(0, Colour.BrightWhite);
        Screen.SetInk(1, Colour.Black);
        Screen.SetBorder(Colour.PastelBlue);
        Key[] back = { Key.Esc, Key.Return, Key.Enter,
                       Key.P, Key.Q, Key.Fire1, Key.Fire2 };
        byte[] keys = new byte[20];             // what is down, and what went down since the last look
        for (;;)
        {
            if (all || step != 0)
            {
                if (step == 1)
                {
                    for (int i = 0; i < ph - 1; i++)
                        Screen.Copy(Screen.At(0, i * 8), Screen.At(0, i * 8 + 8), 80, 8);
                    MakeRow(ptop + ph - 1);
                    GfxRow(ph - 1);
                }
                else if (step == -1)
                {
                    for (int i = ph - 2; i >= 0; i--)
                        Screen.Copy(Screen.At(0, i * 8 + 8), Screen.At(0, i * 8), 80, 8);
                    MakeRow(ptop);
                    GfxRow(0);
                }
                else
                    for (int i = 0; i < ph; i++)
                    {
                        if (ptop + i < nrows)
                            MakeRow(ptop + i);
                        else
                            Blank();
                        GfxRow(i);
                    }
                BottomRow(PageLine(ptop));
                all = false;
                step = 0;
            }
            if (Screen.Wait())
            {
                all = true;
                continue;
            }
            Keyboard.Read(keys);
            int act = -1;
            for (int i = 0; i < 10 && act < 0; i++)
                if ((keys[i] | keys[i + 10]) != 0)
                    for (int b = 0; b < 8; b++)
                        if (((keys[i] | keys[i + 10]) >> b & 1) != 0 && i * 8 + b != (int)Key.Shift
                            && i * 8 + b != (int)Key.Ctrl)
                        {
                            act = i * 8 + b;
                            break;
                        }
            if (act < 0 || act != last || (keys[10 + (act >> 3)] >> (act & 7) & 1) != 0)
                held = 0;                       // (a new press, not the same key still down)
            last = act;
            if (act < 0)
                continue;
            held++;
            if (held != 1 && (held < 15 || (held & 1) != 0))
                continue;
            if (Array.IndexOf(back, (Key)act) >= 0)
                return;
            Key k = (Key)act;
            if (k == Key.Down || k == Key.JoyDown || k == Key.Up || k == Key.JoyUp)
            {
                int oldOff = rowOff[ptop], oldInfo = rowInfo[ptop];
                ptop = Fit(k == Key.Down || k == Key.JoyDown ? ptop + 1 : ptop - 1, ph);
                step = Moved(ptop, oldOff, oldInfo);    // a row up or down: the screen moves, one row is drawn
            }
            else if (k == Key.Right || k == Key.JoyRight || k == Key.Space
                     || k == Key.D)
            {
                ptop = Fit(ptop + ph - 1, ph);
                all = true;
            }
            else if (k == Key.Left || k == Key.JoyLeft || k == Key.U)
            {
                ptop = Fit(ptop - ph + 1, ph);
                all = true;
            }
        }
    }

    // ---- the page on a terminal: inverse video for what stands out ----
    static void TermRow(int y)
    {
        At(y, 0);
        if (rkind == LRule)
        {
            for (int x = 0; x < W - 1; x++)
                Outc('-');
            Eol();
            return;
        }
        int n = W;
        while (n > 0 && rch[n - 1] == ' ' && rst[n - 1] == 0)
            n--;
        bool inv = false;
        for (int x = 0; x < n; x++)
        {
            int c = rch[x], st = rst[x];
            if (rkind == LH1 && rhalf != 0)
            {
                Outc('=');
                continue;
            }
            bool want = (st & (SBold | SCode)) != 0 || rkind == LH1;
            if (want != inv)
            {
                inv = want;
                Inverse(inv);
            }
            Outc(c == CBullet ? 'o' : c == CBar ? '|' : c);
        }
        if (inv)
            Inverse(false);
        if (n < W)
            Eol();
    }

    static void PreviewTerm()
    {
        int ph = rows - 1, ptop = Fit(0, ph);
        for (;;)
        {
            Cursor(false);
            for (int i = 0; i < ph; i++)
                if (ptop + i < nrows)
                {
                    MakeRow(ptop + i);
                    TermRow(i);
                }
                else
                {
                    At(i, 0);
                    Eol();
                }
            At(rows - 1, 0);
            Inverse(true);
            OutPad(PageLine(ptop), cols - 1);
            Inverse(false);
            int k = NextKey();
            if (k < 0 || k == 27 || k == KEsc || k == 13 || k == 10 || k == 16 || k == 'q' || k == 'Q')
                return;
            if (k == KDown)
                ptop = Fit(ptop + 1, ph);
            else if (k == KUp)
                ptop = Fit(ptop - 1, ph);
            else if (k == KRight || k == KPgDn || k == ' ' || k == 4)
                ptop = Fit(ptop + ph - 1, ph);
            else if (k == KLeft || k == KPgUp || k == 21)
                ptop = Fit(ptop - ph + 1, ph);
        }
    }

    static void Preview()
    {
        bool g = true;
        try
        {
            Screen.Open(2);
        }
        catch (InvalidOperationException)
        {
            g = false;
        }
        W = g ? 80 : cols;
        lastOff = -1;
        firstOff = nextOff = LineStart(cur);    // the page begins at the cursor's line;
        firstLine = nextLine = cy;
        int code = 0;                           // in a code block if an odd number of ``` lines are above it
        for (int p = 0; p < firstOff; p = LineEnd(p) + 1)
            if (IsFence(p))
                code ^= 1;
        firstCode = nextCode = code;
        nrows = 0;
        if (g)
        {
            if (owner == null)
            {
                owner = new byte[128];
                for (int i = 0; i < 128; i++)
                    owner[i] = 255;             // (no glyph is made yet)
                for (int i = 0; i < 80; i++)
                    ones[i] = 255;
            }
            PreviewGfx();
            Screen.Close();                     // (the glyphs are kept for the next time)
        }
        else
            PreviewTerm();
        need = 3;
    }

    // ---- the menu: ESC ----
    static readonly string[] items = {
        " N  New          ^N ", " O  Open...      ^O ", " S  Save         ^S ", " A  Save as...   ^W ",
        " P  Preview      ^P ", " F  Find...      ^F ", " K  Mark         ^K ", " C  Copy         ^C ",
        " X  Cut          ^X ", " V  Paste        ^V ", " L  Select all       ", " I  About            ",
        " Q  Quit         ^Q " };
    static readonly int[] itemKey = { 14, 15, 19, 23, 16, 6, 11, 3, 24, 22, CAll, CAbout, 17 };

    static int Menu()
    {
        int sel = 0;
        for (;;)
        {
            Cursor(false);
            for (int i = 0; i < items.Length; i++)
            {
                At(i + 1, 2);
                Inverse(i != sel);
                Out(items[i]);
            }
            Inverse(false);
            int k = NextKey();
            if (k == KUp)
                sel = sel > 0 ? sel - 1 : items.Length - 1;
            else if (k == KDown)
                sel = sel == items.Length - 1 ? 0 : sel + 1;
            else if (k == 27 || k == KEsc || k < 0)
            {
                need = 2;
                return 0;
            }
            else
            {
                int c = k >= 'a' && k <= 'z' ? k - 32 : k, i = 0;
                if (k == 13 || k == 10)
                    i = sel;
                else
                    while (i < items.Length && items[i][1] != c)
                        i++;
                if (i < items.Length)
                {
                    need = 2;
                    return itemKey[i];
                }
            }
        }
    }

    // ---- the commands ----
    static void Find()
    {
        string s = Ask("Find: ", found);
        if (s == null || s.Length == 0)
            return;
        found = s;
        int n = s.Length;
        for (int pass = 0; pass < 2; pass++)
            for (int p = pass == 0 ? cur + 1 : 0; p + n <= len && (pass == 0 || p < cur); p++)
                if (text[p] == s[0])
                {
                    int i = 1;
                    while (i < n && text[p + i] == s[i])
                        i++;
                    if (i == n)
                    {
                        MoveTo(p);
                        if (pass == 1)
                            msg = "From the top";
                        return;
                    }
                }
        msg = "Not found";
    }

    static void Copy(bool cut)
    {
        if (!marked)
        {
            msg = "Nothing is selected: ^K marks where it starts";
            return;
        }
        int sa = mark < cur ? mark : cur, sb = mark < cur ? cur : mark, n = sb - sa;
        if (n > ClipMax)
        {
            msg = "That is too much: 512 characters at most";
            return;
        }
        Array.Copy(text, sa, clip, 0, n);
        clipLen = n;
        if (cut)
        {
            MoveTo(sa);
            Erase(n);
        }
        marked = false;
        need = 2;
    }

    static byte[] sp = new byte[8];

    static void Command(int k)
    {
        int ls = LineStart(cur);
        bool vertical = k == KUp || k == KDown || k == KPgUp || k == KPgDn || k == 21 || k == 4;
        if (!vertical)
            want = -1;
        if (marked)
            need = 2;
        if (k >= 32 && k < 256 && k != 127)
        {
            sp[0] = (byte)k;
            if (Insert(sp, 1) && need < 1)
                need = 1;
        }
        else if (k == 13 || k == 10)            // a new line, as far in as this one
        {
            int i = 0;
            while (i < 6 && ls + i < len && text[ls + i] == ' ')
                sp[++i] = 32;
            sp[0] = 10;
            Insert(sp, i + 1);
            need = 2;
        }
        else if (k == 9)
        {
            int n = 4 - ((cur - ls) & 3);
            for (int i = 0; i < n; i++)
                sp[i] = 32;
            if (Insert(sp, n) && need < 1)
                need = 1;
        }
        else if (k == 127 || k == 8)
        {
            if (cur > 0)
            {
                if (text[cur - 1] == 10)
                    need = 2;
                else if (need < 1)
                    need = 1;
                MoveTo(cur - 1);
                Erase(1);
            }
        }
        else if (k == KDel)
        {
            if (cur < len)
            {
                need = text[cur] == 10 ? 2 : need < 1 ? 1 : need;
                Erase(1);
            }
        }
        else if (k == KLeft)
        {
            if (cur > 0)
                MoveTo(cur - 1);
        }
        else if (k == KRight)
        {
            if (cur < len)
                MoveTo(cur + 1);
        }
        else if (vertical)
        {
            if (want < 0)
                want = cur - ls;
            bool up = k == KUp || k == KPgUp || k == 21;
            for (int i = k == KUp || k == KDown ? 1 : H - 1; i > 0; i--)
                if (up)
                {
                    if (ls == 0)
                        break;
                    ls = LineStart(ls - 1);
                }
                else
                {
                    int e2 = LineEnd(ls);
                    if (e2 >= len)
                        break;
                    ls = e2 + 1;
                }
            int e = LineEnd(ls);
            MoveTo(ls + want < e ? ls + want : e);
        }
        else if (k == 1 || k == KHome)
            MoveTo(ls);
        else if (k == 5 || k == KEnd)
            MoveTo(LineEnd(cur));
        else if (k == 20)
            MoveTo(0);
        else if (k == 26)
            MoveTo(len);
        else if (k == 11)                       // CTRL+K: the selection starts here, or there is none
        {
            marked = !marked;
            mark = cur;
            need = 2;
        }
        else if (k == 3)
            Copy(false);
        else if (k == 24)
            Copy(true);
        else if (k == 22)
        {
            if (Insert(clip, clipLen))
                need = 2;
        }
        else if (k == CAll)
        {
            marked = true;
            mark = 0;
            MoveTo(len);
            need = 2;
        }
        else if (k == CAbout)
            msg = "editmdcs 1.0: Markdown for LinCPC, after MARKDOWN of V-OS. In C#";
        else if (k == 19)
            Save();
        else if (k == 23)
            SaveAs();
        else if (k == 14)
        {
            if (MayLeave())
            {
                len = 0;
                fname = "";
                Reset();
            }
        }
        else if (k == 15)
        {
            if (MayLeave())
            {
                string name = Ask("Open: ", fname);
                if (name != null && name.Length > 0)
                    Load(name);
            }
        }
        else if (k == 16)
            Preview();
        else if (k == 6)
            Find();
    }

    public static int Run(string[] args)
    {
        cols = Console.WindowWidth;
        rows = Console.WindowHeight;
        if (cols > 80)
            cols = 80;
        H = rows - 2;
        Reset();
        if (args.Length > 0)
            Load(args[0]);
        ttymode(0, Raw);
        Out("\e[0m\e[2J");
        for (;;)
        {
            Refresh();
            int k = NextKey();
            msg = "";
            if (k == 27 || k == KEsc)
                k = Menu();
            if (k < 0 || k == 17)
            {
                if (k < 0 || MayLeave())
                    break;
                continue;
            }
            Command(k);
        }
        Out("\e[0m\e[2J\e[H");
        Cursor(true);
        Flush();
        ttymode(0, Cooked);
        return 0;
    }
}
