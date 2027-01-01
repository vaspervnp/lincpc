// mailwin.cpp - Mail: email in a window of the desktop (plan item 98)
//
//      deskmail [-i]                   the local mailbox (-i: the IMAP INBOX first)
//      deskmail -t ADDRESS             a new message to that address (Contacts)
//
//      on the PC:   tools/lcc.py sdk/desk/mailwin.cpp -o DESKMAIL --pages 35
//
// The work is mail's (sdk/examples/mail.cpp, the package mail): this window runs it while it waits,
// as Spreadsheet runs xlsx, so that its 80 pages are not ours: mail -T gives the list, mail -p N -w 56
// a message as text, mail -r N a reply to it, mail -d N deletes, mail -s sends. Its account is
// mail's (~/.mailrc: the key a of mail in Terminal writes it; the password must be in it, as nobody
// can be asked for it here).
//
// Three views in one grid: the list (the newest first, N and blue: not read yet; the cursor keys
// choose, RETURN reads, n a new message, r a reply, d twice deletes, g looks for new mail, TAB local
// mail / IMAP); a message (the cursor keys and SPACE move, r replies, d twice deletes, ESC or RETURN
// back to the list); and a message being written, in Notepad's editor: its first lines To: and
// Subject:, an empty line, the text; CTRL+X sends it, ESC gives it up (twice if it was changed).
// TAB after the beginning of a name in To: writes the address of that contact (people.h, plan item 236).
// There text is selected with SHIFT and the cursor keys or the mouse, and the Edit menu cuts,
// copies and pastes it (CTRL+C, CTRL+V; CTRL+X sends here, so Cut is the menu's: plan item 190).
// The window's size is the user's (plan item 172): 16 rows of 56 columns as Mail comes, as many as
// fit the window after that (COLS x ROWS: the whole desktop), for the list, a message and the editor.
#define DESK_SIZE
#define ED_SIZE
#define ED_C0 56
#define ED_R0 16
enum { TMAX = 3200, COLS = 75, ROWS = 20 };
#define ED_FULL "The message is full (3200 bytes)"
#define ED_LONG "Too long"
#define ED_UTF8                         // (the text UTF-8, a column a character: plan item 121)
#define ED_SELHINT "CTRL+C copies (Cut: Edit menu)"
#include "edit.h"
#include "people.h"
#ifdef __LINCPC__
#pragma everypart status ctl_text ctl_label win_menu win_new desk_text desk_ctl
#endif

enum { M_LIST, M_READ, M_WRITE, RW = 80, MAXN = 40 };    // RW: a row of the list in its file, UTF-8
                                        // (Greek takes two bytes a letter: plan item 116), padded
int g_mode, g_box;                      // the view; the mailbox: 0 local, 1 IMAP
int g_sel, g_n;                         // the message chosen (0: the newest), how many there are
int g_shown_n;                          // the message read (0: none)
int g_del;                              // d pressed once: on that message + 1
int g_quitw;                            // ESC pressed once on a changed message
int g_k;                                // in ESC [ x
int g_escw;                             // writing: an ESC came last, alone (a key, or the start
                                        // of ESC [ x whose rest comes in the next message)
int g_psum[ROWS];
int g_tsum[ROWS];                       // a checksum of each row's text as shown (UTF-8: longer than
                                        // edit.h's g_shown holds)
int g_mark = -2;                        // the row grid_mark was given
char g_tmp[24];                         // /tmp/dmPID.x: .l the list, .f its rows, .m a message,
                                        // .s what is sent, .e what mail says when it fails

char *tmp(int c)
{
    g_tmp[strlen(g_tmp) - 1] = c;
    return g_tmp;
}

int strncmp6(const char *s)             // 0 when s starts with "mail: "
{
    const char *p = "mail: ";
    while (*p)
        if (*s++ != *p++)
            return 1;
    return 0;
}

char *strstr2(char *s)                  // the first "\n\n" in s
{
    for (; *s; s++)
        if (s[0] == '\n' && s[1] == '\n')
            return s;
    return 0;
}

char g_err[64];                         // what mail said when it failed last

// One mail for everything the window does (plan item 145): started once as `mail --serve`, it
// takes a line for each thing (see the end of mail.cpp) and answers with a digit, and is not
// loaded again each time, 2 of the 5 seconds a message took. When it cannot be started, or is
// gone, mail is started for the one thing as before.
int g_spid, g_sto = -1, g_sfrom = -1;   // the served mail: its pid, the lines to it, its answers
int g_stried;

void serve_gone()
{
    close(g_sto);
    close(g_sfrom);
    g_sto = g_sfrom = -1;
}

int served(const char *args, int o, int i)     // how mail ended (0: well), or -1: no served mail
{
    char line[200], c, fds[4];
    int a[2], b[2];
    if (g_sto < 0 && g_stried)
        return -1;
    strcpy(line, o ? tmp(o) : "-");
    strcat(line, "\t");
    strcat(line, i ? tmp(i) : "-");
    strcat(line, "\t");
    strcat(line, tmp('e'));
    strcat(line, "\t");
    strcat(line, args);
    strcat(line, "\n");
    if (g_sto < 0) {                    // the first time: the line is in the pipe before mail starts,
        g_stried = 1;                   // so that mail finds it and does not wait (a wait gave desk a
        if (pipe(a) < 0)                // turn, and the pages of the two went round once more)
            return -1;
        if (pipe(b) < 0) {
            close(a[0]);
            close(a[1]);
            return -1;
        }
        write(a[1], line, strlen(line));
        fds[0] = a[0];
        fds[1] = b[1];
        fds[2] = 255;
        fds[3] = 0;
        g_spid = spawnfd("/usr/bin/mail", "--serve", fds);
        close(a[0]);
        close(b[1]);
        g_sto = a[1];
        g_sfrom = b[0];
        if (g_spid <= 0) {
            serve_gone();
            return -1;
        }
    } else {
        if (waitpid(g_spid, WNOHANG) == g_spid) {       // (it ended: a line written to it would end us)
            serve_gone();
            return -1;
        }
        write(g_sto, line, strlen(line));
    }
    if (read(g_sfrom, &c, 1) != 1) {
        serve_gone();
        return -1;
    }
    return c - '0';
}

// mail with these arguments: its output into file o (0: none), its input from file i (0: none);
// 0, or -1 with why in the status
int run_mail(const char *args, int o, int i)
{
    int pid = 1, st;
    status("mail is at work ...");
    desk_busy(1);
    msleep(100);                        // (desk draws that now: mail's area lies over desk's, and a
                                        // turn of desk's while mail works costs 160 pages copied,
                                        // half a second: plan item 139)
    st = served(args, o, i);
    if (st < 0) {
        int ofd = o ? open(tmp(o), O_WRONLY | O_CREAT | O_TRUNC, 0600) : -1;
        int ifd = i ? open(tmp(i), O_RDONLY, 0) : -1;
        int efd = open(tmp('e'), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        char fds[4];
        fds[0] = ifd < 0 ? 255 : ifd;
        fds[1] = ofd < 0 ? 255 : ofd;
        fds[2] = efd < 0 ? 255 : efd;
        fds[3] = 0;
        pid = spawnfd("/usr/bin/mail", args, fds);
        if (ofd >= 0)
            close(ofd);
        if (ifd >= 0)
            close(ifd);
        if (efd >= 0)
            close(efd);
        st = 1;
        if (pid > 0)
            while (wait(&st) != pid)
                ;
    }
    desk_busy(0);
    int n = 0;
    if (!(pid > 0 && !st)) {
        int fd = open(tmp('e'), O_RDONLY, 0);
        n = fd >= 0 ? read(fd, u_buf, 80) : 0;
        if (fd >= 0)
            close(fd);
    }
    unlink(tmp('e'));
    if (pid > 0 && !st) {
        status("");
        return 0;
    }
    u_buf[n > 0 ? n : 0] = 0;
    char *nl = strchr(u_buf, '\n');
    if (nl)
        *nl = 0;
    const char *m = u_buf;
    if (pid <= 0)
        m = "mail is not there (/usr/bin/mail: cpk install mail)";
    else if (!strncmp6(u_buf))
        m = u_buf + 6;
    else if (!u_buf[0])
        m = "mail did not do it";
    int k = 0;
    while (m[k] && k < 63) {
        g_err[k] = m[k];
        k++;
    }
    g_err[k] = 0;
    status(m);
    return -1;
}

void args_of(char *a, const char *opt, int k)   // "-x N [-i] -w 56" for message k (0: the newest)
{
    strcpy(a, opt);
    if (k >= 0) {
        strcat(a, " ");
        itoa(k + 1, a + strlen(a));
    }
    if (g_box)
        strcat(a, " -i");
    strcat(a, " -w 56");
}

// ---------------------------------------------------------------- the list
int g_fd;                               // reading a file a line at a time, into u_buf
char g_rb[128];
int g_rp, g_rn;

int fline()                             // a line of g_fd into u_buf: 0 at the end
{
    int n = 0;
    for (;;) {
        if (g_rp == g_rn) {
            g_rn = read(g_fd, g_rb, 128);
            g_rp = 0;
            if (g_rn <= 0) {
                g_rn = 0;
                u_buf[n] = 0;
                return n > 0;
            }
        }
        int c = g_rb[g_rp++];
        if (c == '\n')
            break;
        if (n < 1000)
            u_buf[n++] = c;
    }
    u_buf[n] = 0;
    return 1;
}

int cols(const char *s, int n)          // the bytes of s that make at most n columns (UTF-8)
{
    int b = 0, c = 0;
    while (s[b] && s[b] != '\t') {
        if ((s[b] & 0xC0) != 0x80) {
            if (c == n)
                break;
            c++;
        }
        b++;
    }
    return b;
}

char *field(char *row, const char *s, int w, int maxb)  // s, to its TAB, in w columns of row, in
{                                                        // maxb bytes at most: after it
    int b = cols(s, w);
    for (;;) {                          // (fewer columns where they take more bytes than that)
        int c = 0;
        for (int i = 0; i < b; i++)
            if ((s[i] & 0xC0) != 0x80)
                c++;
        if (b + w - c <= maxb)
            break;
        do
            b--;
        while (b > 0 && (s[b] & 0xC0) == 0x80);
    }
    memcpy(row, s, b);
    int c = 0;
    for (int i = 0; i < b; i++)
        if ((s[i] & 0xC0) != 0x80)
            c++;
    for (; c < w; c++)
        row[b++] = ' ';
    return row + b;
}

void show_list()                        // the rows of the list (.f) into the text
{
    g_len = 0;
    int fd = open(tmp('f'), O_RDONLY, 0);
    if (fd >= 0) {
        g_len = read(fd, g_text, TMAX);
        close(fd);
    }
    if (g_len < 0)
        g_len = 0;
    if (g_len && g_text[g_len - 1] == '\n')
        g_len--;                        // (no empty line after the last)
    g_text[g_len] = 0;
    g_mode = M_LIST;
    g_cur = g_left = 0;
    if (g_sel >= g_n)
        g_sel = g_n - 1;
    if (g_sel < 0)
        g_sel = 0;
    g_top = g_sel - ED_ROWS / 2 > 0 ? g_sel - ED_ROWS / 2 : 0;
    ed_redraw();
    grid_cursor(g_win, g_grid, -1, 0);
    char t[60];
    strcpy(t, g_box ? "IMAP INBOX: " : "Local mail: ");
    itoa(g_n, t + strlen(t));
    strcat(t, g_n == 1 ? " message" : " messages");
    int nn = 0;
    for (int k = 0; k < g_n; k++)
        if (g_text[k * RW] == 'N')
            nn++;
    if (nn) {
        strcat(t, ", ");
        itoa(nn, t + strlen(t));
        strcat(t, " new");
    }
    ctl_text(g_win, g_name, t);         // (a label: 32 characters)
    if (!g_n)
        status(g_box ? "No mail (or no account: mail in Terminal, key a)" : "No mail");
    else
        status(g_box ? "RETURN reads, n new, r reply, d delete, TAB local mail"
               : "RETURN reads, n new, r reply, d delete, TAB IMAP");
}

void load_list()                        // mail -T, its lines made rows of RW bytes (.f)
{
    char a[16];
    strcpy(a, g_box ? "-T -i" : "-T");
    g_n = 0;
    int r = run_mail(a, 'l', 0);
    int out = open(tmp('f'), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    g_fd = r < 0 ? -1 : open(tmp('l'), O_RDONLY, 0);
    g_rp = g_rn = 0;
    char row[RW + 8];                   // flags, from, subject, date: "Nr from  subject  date"
    while (g_fd >= 0 && g_n < MAXN && fline()) {
        char *f = strchr(u_buf, '\t'), *s = f ? strchr(f + 1, '\t') : 0, *d = s ? strchr(s + 1, '\t') : 0;
        if (!d)
            continue;
        memset(row, ' ', RW);
        row[0] = u_buf[0] == 'N' ? 'N' : ' ';
        row[1] = u_buf[1] == 'r' ? 'r' : ' ';
        char *p = field(row + 2, f + 1, 15, 24);
        *p++ = ' ';
        p = field(p, s + 1, 25, 38);
        *p++ = ' ';
        p = field(p, d + 1, 12, 12);
        while (p < row + RW - 1)        // (a row RW bytes long, whatever its letters: seen() seeks)
            *p++ = ' ';
        *p++ = '\n';
        if (out >= 0)
            write(out, row, p - row);
        g_n++;
    }
    if (g_fd >= 0)
        close(g_fd);
    if (out >= 0)
        close(out);
    unlink(tmp('l'));
    show_list();
    if (r < 0)                          // (show_list said "No mail": why mail failed, instead)
        status(g_err);
}

void seen(int k)                        // message k is read: its N goes
{
    int fd = open(tmp('f'), O_RDWR, 0);
    if (fd < 0)
        return;
#ifdef __LINCPC__
    lseek(fd, k * RW);
#else
    lseek(fd, k * RW, SEEK_SET);
#endif
    write(fd, " ", 1);
    close(fd);
}

// ---------------------------------------------------------------- the rows of the list and a message
void rows()
{
    if (g_mode == M_LIST) {
        if (g_sel < g_top)
            g_top = g_sel;
        if (g_sel >= g_top + ED_ROWS)
            g_top = g_sel - ED_ROWS + 1;
    }
    int n = lines();
    if (g_len == 0)
        n = 0;
    if (g_mode == M_READ && g_top > n - ED_ROWS)
        g_top = n - ED_ROWS > 0 ? n - ED_ROWS : 0;
    char t[3 * COLS + 1], a[COLS];      // (UTF-8: ED_COLS columns in up to 2 * ED_COLS bytes, then spaces)
    int at = line_start(g_top), head = g_mode == M_READ;
    if (head) {                         // (the headers: until the first empty line)
        int l = 0, p = 0;
        while (l < g_top && p < g_len) {
            char *e = strchr(g_text + p, '\n');
            if (!e)
                break;
            if (e == g_text + p)
                head = 0;
            p = e - g_text + 1;
            l++;
        }
    }
    for (int r = 0; r < ED_ROWS; r++) {
        memset(a, 0, ED_COLS);
        int len = 0, b = 0, cc = 0;
        if (at < g_len) {
            char *e = strchr(g_text + at, '\n');
            int end = e ? e - g_text : g_len;
            len = end - at;
            for (int i = 0; i < len; i++) {     // its first ED_COLS characters
                int ch = g_text[at + i];
                if ((ch & 0xC0) != 0x80) {
                    if (cc == ED_COLS || b + 3 > 2 * ED_COLS)
                        break;
                    cc++;
                }
                t[b++] = ch == 9 ? ' ' : ch;
            }
            at = e ? end + 1 : g_len;
        }
        memset(t + b, ' ', ED_COLS - cc);  // (the library's loops, not C's: a screen of text cost a
        b += ED_COLS - cc;                 // second here, plan item 136)
        t[b] = 0;
        if (g_mode == M_LIST && t[0] == 'N')
            memset(a, GA_STRONG, ED_COLS);
        else if (g_mode == M_READ) {
            if (head && len == 0)
                head = 0;
            else if (head) {            // From: and the like: their names blue
                for (int c = 0; c < 9 && t[c] != ' '; c++)
                    a[c] = GA_STRONG;
            } else if (t[0] == '>')
                memset(a, GA_EM, len < ED_COLS ? len : ED_COLS);
        }
        int sum = memrun(a, ED_COLS, 0, 0) < ED_COLS ? memsum(a, ED_COLS) | 0x4000 : 0;
        int ts = memsum(t, b);
        if (ts != g_tsum[r] || g_shown[r][0] != 2 || sum != g_psum[r]) {
            g_tsum[r] = ts;
            g_shown[r][0] = 2;          // (mine: edit.h's view draws its rows again)
            g_shown[r][1] = 0;
            g_psum[r] = sum;
            ed_putrow(r, 0, t);
            if (sum)
                grid_style(g_win, g_grid, r, 0, a, ED_COLS);
        }
    }
    int mk = g_mode == M_LIST && g_n ? g_sel - g_top : -1;
    if (mk != g_mark) {
        g_mark = mk;
        grid_mark(g_win, g_grid, mk);
    }
    if (n != g_blines || g_top != g_btop) {
        g_blines = n;
        g_btop = g_top;
        scroll_set(g_win, g_bar, g_top, n, ED_ROWS);
    }
}

void redraw_all()
{
    ed_redraw();
    memset(g_psum, 0, sizeof(g_psum));
    g_mark = -2;
}

// ---------------------------------------------------------------- reading, writing, deleting
void read_msg(int k)
{
    if (k < 0 || k >= g_n)
        return;
    char a[32];
    args_of(a, "-p", k);
    if (run_mail(a, 'm', 0) < 0)
        return;
    int fd = open(tmp('m'), O_RDONLY, 0);
    g_len = fd >= 0 ? read(fd, g_text, TMAX) : 0;
    if (g_len < 0)
        g_len = 0;
    int more = fd >= 0 && read(fd, u_buf, 1) > 0;
    if (fd >= 0)
        close(fd);
    unlink(tmp('m'));
    g_text[g_len] = 0;
    for (int i = 0; i < g_len; i++)
        if (!g_text[i])
            g_text[i] = ' ';
    g_mode = M_READ;
    g_shown_n = k + 1;
    g_top = g_left = g_cur = 0;
    redraw_all();
    grid_cursor(g_win, g_grid, -1, 0);
    seen(k);
    status(more ? "(Only its first 2400 bytes here: mail in Terminal shows it all)"
           : "ESC: the list   r: reply   d: delete");
}

void write_msg(int reply)               // a new message, or a reply to message reply - 1
{
    g_len = 0;
    if (reply) {
        char a[32];
        args_of(a, "-r", reply - 1);
        if (run_mail(a, 'm', 0) < 0)
            return;
        int fd = open(tmp('m'), O_RDONLY, 0);
        g_len = fd >= 0 ? read(fd, g_text, TMAX - 1) : 0;
        if (fd >= 0)
            close(fd);
        unlink(tmp('m'));
        if (g_len < 0)
            g_len = 0;
    }
    if (!g_len) {
        strcpy(g_text, "To: \nSubject: \n\n");
        g_len = strlen(g_text);
        g_cur = 4;
    } else {
        g_text[g_len] = 0;
        char *h = strstr2(g_text);      // after the headers: an empty line to write on
        g_cur = h ? h - g_text + 2 : g_len;
        memmove(g_text + g_cur + 1, g_text + g_cur, g_len - g_cur + 1);
        g_text[g_cur] = '\n';
        g_len++;
    }
    g_mode = M_WRITE;
    g_changed = 0;
    g_anc = -1;
    g_top = g_left = 0;
    g_quitw = 0;
    redraw_all();
    grid_mark(g_win, g_grid, -1);       // (the list's chosen row is not the message's first)
    ctl_text(g_win, g_name, reply ? "A reply" : "A new message");
    status("CTRL+X sends it, ESC gives it up");
    show();
}

int header(const char *name, char *to, int size)   // a header of the message written: 1 if there
{
    int n = strlen(name);
    for (char *p = g_text; *p && *p != '\n'; ) {
        char *e = strchr(p, '\n');
        if (!memcmp(p, name, n)) {
            p += n;
            while (*p == ' ')
                p++;
            int k = 0;
            while (p[k] && p[k] != '\n' && k < size - 1) {
                to[k] = p[k] == '"' ? '\'' : p[k];
                k++;
            }
            while (k > 0 && to[k - 1] == ' ')
                k--;
            to[k] = 0;
            return 1;
        }
        if (!e)
            break;
        p = e + 1;
    }
    to[0] = 0;
    return 0;
}

void send_msg()
{
    char to[100], subj[80], a[200];
    header("To:", to, sizeof(to));
    header("Subject:", subj, sizeof(subj));
    if (!to[0]) {
        status("To whom? The first line: To: and the address");
        return;
    }
    char *b = strstr2(g_text);
    const char *body = b ? b + 2 : "";
    int fd = open(tmp('s'), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        status("Not sent: cannot write in /tmp");
        return;
    }
    write(fd, body, strlen(body));
    close(fd);
    strcpy(a, "-s \"");
    strcat(a, subj);
    strcat(a, "\" \"");
    strcat(a, to);
    strcat(a, "\"");
    int r = run_mail(a, 0, 's');
    unlink(tmp('s'));
    if (r < 0)
        return;
    g_changed = 0;
    if (g_box == 0)                     // (to oneself, it is in the list now)
        load_list();
    else
        show_list();
    status("Sent");
}

void delete_msg(int k)
{
    if (g_del != k + 1) {
        g_del = k + 1;
        status("d again deletes it");
        return;
    }
    g_del = 0;
    char a[32];
    args_of(a, "-d", k);
    if (run_mail(a, 0, 0) < 0)
        return;
    load_list();
    status("Deleted");
}

// ---------------------------------------------------------------- keys
void list_key(int c)
{
    if (c != 'd')
        g_del = 0;
    if (c == 'A' + 128)
        g_sel--;
    else if (c == 'B' + 128)
        g_sel++;
    else if (c == 'D' + 128)
        g_sel -= ED_ROWS - 1;
    else if (c == 'C' + 128)
        g_sel += ED_ROWS - 1;
    else if (c == 13 || c == 10)
        read_msg(g_sel);
    else if (c == 'n' || c == 'c')
        write_msg(0);
    else if (c == 'r' && g_n)
        write_msg(g_sel + 1);
    else if (c == 'd' && g_n)
        delete_msg(g_sel);
    else if (c == 'g')
        load_list();
    else if (c == 9) {
        g_box = !g_box;
        g_sel = 0;
        load_list();
    } else if (c == 'q')
        g_quit = 1;
    if (g_sel >= g_n)
        g_sel = g_n - 1;
    if (g_sel < 0)
        g_sel = 0;
}

void read_key(int c)
{
    if (c != 'd')
        g_del = 0;
    if (c == 'A' + 128)
        g_top--;
    else if (c == 'B' + 128)
        g_top++;
    else if (c == 'D' + 128)
        g_top -= ED_ROWS - 1;
    else if (c == 'C' + 128 || c == ' ')
        g_top += ED_ROWS - 1;
    else if (c == 27 || c == 13 || c == 10 || c == 'q')
        show_list();
    else if (c == 'r')
        write_msg(g_shown_n);
    else if (c == 'd')
        delete_msg(g_shown_n - 1);
    if (g_top < 0)
        g_top = 0;
}

void give_up()
{
    if (g_changed && !g_quitw) {
        g_quitw = 1;
        status("Not sent: ESC again gives it up");
        return;
    }
    g_changed = 0;
    show_list();
}

int address()                           // TAB in the line To: the address of a contact whose name was begun
{
    char path[64], *e = strchr(g_text, '\n');
    if (memcmp(g_text, "To:", 3) || !e || g_cur < 3 || g_cur > e - g_text)
        return 0;
    u_home(path);
    if (strcmp(path, "/"))
        strcat(path, "/");
    strcat(path, ".contacts");
    if (pe_tab(path, g_text, &g_len, &g_cur, 3, TMAX - 1)) {
        g_changed = 1;
        g_anc = -1;
        show();
    } else
        status("Nobody of that name in Contacts");
    return 1;
}

void keys(const char *p)                // a message of keys, in the view shown
{
    for (; *p && !g_quit; p++) {
        int c = *p & 255;
        if (g_mode == M_WRITE) {
            if (c == 24) {              // CTRL+X
                send_msg();
                continue;
            }
            if (c == 19) {
                status("CTRL+X sends it");
                continue;
            }
            if (c == 27 && !p[1] && !g_esc) {   // ESC last: give up, unless [ follows soon
                g_escw = 1;
                continue;
            }
            if (g_escw) {               // it was ESC [ x after all
                g_escw = 0;
                ed_key(27);
            }
            g_quitw = 0;
            if (c == 9 && address())
                continue;
            ed_key(c);
            continue;
        }
        if (g_k == 1) {                 // ESC [ x: the cursor keys, as x + 128
            g_k = c == '[' ? 2 : 0;
            continue;
        }
        if (g_k == 2) {
            g_k = 0;
            c += 128;
        } else if (c == 27 && p[1] == '[') {
            g_k = 1;
            continue;
        }
        if (g_mode == M_LIST)
            list_key(c);
        else
            read_key(c);
    }
}

void view()
{
    if (g_mode == M_WRITE)
        show();
    else
        rows();
}

int main(int argc, char **argv)
{
    if (desk_join(4) < 0) {
        printf("deskmail: no desktop runs (startx)\n");
        return 1;
    }
    strcpy(g_tmp, "/tmp/dm");
    itoa(getpid(), g_tmp + 7);
    strcat(g_tmp, ".x");
    g_box = argc > 1 && !strcmp(argv[1], "-i");
    const char *to = argc > 2 && !strcmp(argv[1], "-t") ? argv[2] : 0;  // (Contacts: a message to that address)
    g_win = win_new("Mail", 6, 8, ED_C0 + 5, 14 + ED_R0 * 7 + 11);
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    win_select(g_win);                  // (the mouse held over the text selects: edit.h)
    win_menu(g_win, "Mail|Local mail|IMAP INBOX|Look for new|Quit");
    win_menu(g_win, "Message|Read|New|Reply|Delete|Send (CTRL+X)");
    win_menu(g_win, ED_MENU);
    g_grid = ctl_sgrid(g_win, 1, 14, ED_C0, ED_R0);
    g_bar = ctl_scroll(g_win, ED_C0 + 2, 14, ED_R0 * 7);
    g_name = ctl_label(g_win, 1, 2, "");
    g_status = ctl_label(g_win, 1, 14 + ED_R0 * 7 + 2, "");
    win_show(g_win);
    load_list();
    if (to) {
        write_msg(0);
        g_len += strlen(to);
        strcpy(g_text + 4, to);
        strcat(g_text, "\nSubject: \n\n");
        g_cur = g_len - 2;              // (at the subject)
        show();
    } else
        rows();
    struct DeskEvent e;
    for (;;) {
        int got = g_quit ? -1 : desk_event(&e, g_escw ? 15 : -1);
        if (got < 0)
            break;
        if (got == 0) {                 // an ESC alone: give the message up
            if (g_escw) {
                g_escw = 0;
                give_up();
                view();
            }
            continue;
        }
        if (e.kind == EV_SIZE) {        // the user gave the window another size: the grid for it,
            ed_place(e.ctl, e.key);     // and what it shows again (the list, the message, the text)
            redraw_all();
            if (g_mode == M_LIST && g_sel >= g_top + ED_ROWS)
                g_top = g_sel - ED_ROWS + 1;
            view();
            continue;
        }
        if (e.kind != EV_KEY && g_escw) {
            g_escw = 0;
            give_up();
        }
        if (e.kind == EV_KEY) {
            ed_shift = e.ctl;           // (SHIFT with a cursor key selects)
            keys(e.text);
        }
        else if (e.kind == EV_GRID) {           // a click: a message chosen (again: read), the cursor
            if (g_mode == M_LIST) {
                int k = g_top + e.key;
                if (k < g_n) {
                    if (k == g_sel)
                        read_msg(k);
                    else
                        g_sel = k;
                }
            } else if (g_mode == M_WRITE)
                ed_click(e.key, e.col);
        } else if (e.kind == EV_DRAG) {         // the button held: selected from the click to there
            if (g_mode == M_WRITE)
                ed_drag(e.key, e.col);
        } else if (e.kind == EV_SCROLL) {
            if (g_mode == M_WRITE)
                ed_scroll(e.key);
            else {
                int d = e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1
                        : e.key == SCROLL_PAGEUP ? -(ED_ROWS - 1) : ED_ROWS - 1;
                if (g_mode == M_LIST)
                    g_sel += d;
                else
                    g_top += d;
                if (g_sel >= g_n)
                    g_sel = g_n - 1;
                if (g_sel < 0)
                    g_sel = 0;
                if (g_top < 0)
                    g_top = 0;
            }
        } else if (e.kind == EV_MENU) {
            if (e.ctl == 0) {                   // Mail: Local mail, IMAP INBOX, Look for new, Quit
                if (e.key == 3)
                    g_quit = 1;
                else if (g_mode != M_WRITE || !g_changed) {
                    if (e.key < 2) {
                        g_box = e.key;
                        g_sel = 0;
                    }
                    load_list();
                } else
                    status("Send it (CTRL+X) or give it up (ESC) first");
            } else if (e.ctl == 2) {            // Edit: in a message being written
                if (g_mode == M_WRITE)
                    ed_edit(e.key);
                else
                    status("Edit: in a message being written");
            } else if (e.key == 4) {            // Message: Read, New, Reply, Delete, Send
                if (g_mode == M_WRITE)
                    send_msg();
            } else if (g_mode == M_WRITE)
                status("Send it (CTRL+X) or give it up (ESC) first");
            else {
                int k = g_mode == M_READ ? g_shown_n - 1 : g_sel;
                if (e.key == 0 && g_mode == M_LIST)
                    read_msg(k);
                else if (e.key == 1)
                    write_msg(0);
                else if (e.key == 2 && g_n)
                    write_msg(k + 1);
                else if (e.key == 3 && g_n)
                    delete_msg(k);
            }
        } else if (e.kind == EV_CLOSE)
            g_quit = 1;
        if (!g_quit)
            view();
    }
    win_close(g_win);
    desk_close();
    unlink(tmp('f'));
    return 0;
}
