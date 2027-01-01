// webshare.cpp - files from the PC and to it (plan item 229): a small web server, used from the PC's browser
//
//      webshare [-r] [-p port] [DIR]   DIR (or the directory one is in) until CTRL+C; -r: to be read only
//      webshare -d                     the service: what /etc/webshare.conf says (service webshare start)
//      webshare -k                     the service's code
//      webshare --install              a line in /etc/svctab, and a code (cpk runs this)
//
// The browser shows a folder with its files; a click fetches one, a button or a drop on the page sends some, others
// delete and make folders. Whoever comes has to type a code first, six letters shown here: over plain http, in one's
// own network, as telnet is. What can be reached is DIR and what is under it, with the rights of the user who
// started it.
//
// On the wire: GET of a folder (a page) or a file, PUT of a file (its bytes, no form around them), DELETE, MKCOL of
// a folder; the code in a cookie or as the password of "Basic" (curl -u :CODE -T game.dsk http://cpc:8080/). A page of
// another site can do nothing here: the cookie is SameSite=Strict, and PUT, DELETE and MKCOL want a browser's leave.
//
// On LinCPC:  tools/lcc.py sdk/webshare/webshare.cpp -o WEBSHARE --pages 24
// On Linux:   g++ -funsigned-char -o webshare sdk/webshare/webshare.cpp      (for its tests)
#include "serve.h"

const char *CONF = "/etc/webshare.conf";
#ifdef __LINCPC__
const char *PAGE = "/usr/share/webshare/page.html";     // the page around a folder's list: its look and its script
const char *PHOTO = "/usr/share/webshare/photo.js";     // what makes a CPC's picture of a photograph (plan item 244)
#else
const char *PAGE = getenv("WEBSHARE_PAGE"), *PHOTO = getenv("WEBSHARE_PHOTO");
#endif
char g_dir[64];                         // what is given away, without a / at its end ("" is all)
char g_path[LINE];                      // the path asked for, DIR in front
int g_ro, g_quiet;
#ifdef __LINCPC__
unsigned free_k()                       // free memory
{
    char b[64];
    if (sysinfo(SI_MEM, 0, b) < 0)
        return 0;
    return ((b[4] & 255) | (b[5] & 255) << 8) >> 2;
}

#endif

int is_dir(struct stat *st) { return (st->st_mode & 0170000) == S_IFDIR; }

// ---- answers ------------------------------------------------------------------------------------------
void fault(const char *what)            // an error of the system's: what, and why
{
    char t[100];
    int e = errno;
    strcpy(t, what);
    strcat(t, ": ");
    strerror_r(e, t + strlen(t), 40);
    answer(e == ENOENT ? "404 Not Found" : e == EACCES || e == EPERM ? "403 Forbidden" : e == ENOSPC ? "507 Insufficient Storage" : "409 Conflict", t);
}

void tell(const char *what, long n)     // on the screen, for who has started it
{
    char t[12];
    if (g_quiet)
        return;
    printf("%s %s", what, g_path);
    if (n >= 0) {
        digits(t, n);
        printf(", %s bytes", t);
    }
    printf("\n");
}

// ---- a request -----------------------------------------------------------------------------------
int hex(int c) { return c >= '0' && c <= '9' ? c - '0' : (c |= 32) >= 'a' && c <= 'f' ? c - 87 : -1; }

int path_of(const char *p)              // the path of a request's line into g_path, behind DIR: its length, -1: none that is good
{
    int n = strlen(g_dir), start = n, c, k;
    strcpy(g_path, g_dir);
    if (*p != '/')
        return -1;
    for (; *p && *p != ' ' && *p != '?'; p++) {
        c = *p & 255;
        if (c == '%') {
            if (hex(p[1]) < 0 || hex(p[2]) < 0)
                return -1;
            c = hex(p[1]) << 4 | hex(p[2]);
            p += 2;
        }
        if (c < 32 || c == 127 || n >= 100)
            return -1;
        if (c == '/' && n > start && g_path[n - 1] == '/')
            continue;
        g_path[n++] = c;
    }
    g_path[n] = 0;
    for (k = start; k < n; k++)         // no way out of DIR
        if (g_path[k] == '/' && g_path[k + 1] == '.' && g_path[k + 2] == '.' && (g_path[k + 3] == '/' || !g_path[k + 3]))
            return -1;
    return n;
}

// what a name's end says of a file: text to be read in the browser, a picture, or a file to be kept. Pages (.html) are
// text too: a page from here could do what this one can
const char *type_of(const char *p)
{
    const char *dot = 0;
    char e[8];
    int i;
    for (; *p; p++)
        if (*p == '.')
            dot = p + 1;
        else if (*p == '/')
            dot = 0;
    if (!dot || strlen(dot) > 5)
        return "application/octet-stream";
    for (i = 0; dot[i]; i++)
        e[i + 1] = lower(dot[i]);
    e[0] = ' ';
    e[i + 1] = ' ';
    e[i + 2] = 0;
    for (p = " txt md c h cpp cs sh sql asm bas csv ini conf html htm js css json log lst "; *p; p++)
        if (has(p, e))
            return "text/plain; charset=utf-8";
    if (!strcmp(e, " png "))
        return "image/png";
    if (!strcmp(e, " gif "))
        return "image/gif";
    if (!strcmp(e, " jpg "))
        return "image/jpeg";
    return "application/octet-stream";
}

void quoted(const char *s)              // a text for the script: 'text', whatever is in it
{
    put('\'');
    for (; *s; s++)
        if (*s == '\'' || *s == '\\' || *s == '<' || (*s & 255) < 32) {
            puts_("\\x");
            put("0123456789abcdef"[*s >> 4 & 15]);
            put("0123456789abcdef"[*s & 15]);
        } else
            put(*s);
    put('\'');
}

void copy(const char *path)             // a file of the program's own
{
    int i = open(path, O_RDONLY, 0), k;
    if (i < 0) {
        puts_(path);
        puts_(" is missing");
    }
    flush();
    while (i >= 0 && !g_broken && (k = read(i, g_buf, BUF)) > 0)
        send(g_buf, k);
    if (i >= 0)
        close(i);
}

// The script PHOTO, which the page asks for when a picture is about to be sent, and behind it the mode of the desktop
// on the screen and its four colours, which are kept in the home of whoever has started it
void converter()
{
    struct stat st;
    char *p, *q;
    int i, mode = 1;
    strcpy(g_line, "25,0,15,2");
    if (stat("/tmp/.deskmode", &st) == 0 && load("/tmp/.deskmode", g_buf, 40) > 5) {
        mode = g_buf[5] - '0';
        load("/etc/passwd", g_buf, BUF);
        for (p = g_buf; *p; p = q) {                            // name:x:uid:gid:who:home:shell
            for (q = p; *q && *q != '\n'; q++)
                ;
            if (*q)
                *q++ = 0;
            for (i = 0; *p && i < 2; p++)
                i += *p == ':';
            if (!*p || (unsigned)atoi(p) != st.st_uid)
                continue;
            for (i = 0; *p && i < 3; p++)
                i += *p == ':';
            strcpy(g_path, "/");
            if (strlen(p) < 90)
                strcpy(g_path, p);
            for (p = g_path; *p && *p != ':'; p++)
                ;
            strcpy(p, "/.deskrc");
            if (load(g_path, g_buf, 200) > 5 && has(g_buf, "pens ")) {
                for (i = 0, p = g_buf + 5; (*p >= '0' && *p <= '9') || (*p == ' ' && i < 3); p++)
                    i += *p == ' ';
                *p = 0;
                if (i == 3 && p < g_buf + 20) {
                    strcpy(g_line, g_buf + 5);
                    for (p = g_line; *p; p++)
                        if (*p == ' ')
                            *p = ',';
                }
            }
            break;
        }
    }
    head("200 OK", "text/javascript; charset=utf-8");
    puts_("\r\n");
    copy(PHOTO);
    puts_("\nphoto.pens(");
    putn(mode & 3);
    put(',');
    puts_(g_line);
    puts_(")\n");
    flush();
}

// The page of the folder g_path: the file PAGE, and behind it a call of its script for each entry. The browser sorts and
// shows them, so nothing has to be kept here, and a name is only ever text there.
void folder(int body)
{
    char name[20], t[24], *p;
    struct stat st;
    int n = strlen(g_path), fd, sd;
    if (stat(g_path[0] ? g_path : "/", &st) < 0 || (fd = opendir(g_path[0] ? g_path : "/")) < 0) {
        fault("This folder");
        return;
    }
    sd = st.st_fs == FS_M4FS;
    head("200 OK", "text/html; charset=utf-8");
    puts_("\r\n");
    if (body) {
        copy(PAGE);
        puts_("<script>\n");
    }
    while (body && !g_broken && readdir(fd, name) > 0) {
        if (!strcmp(name, ".") || !strcmp(name, ".."))
            continue;
        g_path[n] = '/';
        strcpy(g_path + n + (n && g_path[n - 1] == '/' ? 0 : 1), name);
        if (stat(g_path, &st) < 0)
            continue;
        puts_("f(");
        quoted(name);
        put(',');
        putn((unsigned long)st.st_sizehi << 16 | st.st_size);
        p = t;
        if (st.st_date) {
            p = digits(p, 1980 + (st.st_date >> 9));
            *p++ = '-';
            p = two(p, st.st_date >> 5 & 15);
            *p++ = '-';
            p = two(p, st.st_date & 31);
            *p++ = ' ';
            p = two(p, st.st_time >> 11);
            *p++ = ':';
            p = two(p, st.st_time >> 5 & 63);
        }
        *p = 0;
        put(',');
        quoted(t);
        puts_(is_dir(&st) ? ",1)\n" : ",0)\n");
    }
    close(fd);
    g_path[n] = 0;
    if (body) {
        puts_("g(");
        n = strlen(g_dir);
        quoted(g_path[n] ? g_path + n : "/");
        puts_(sd ? ",1," : ",0,");
        putn(free_k());
        puts_(g_ro ? ",0)" : ",1)");
        puts_("</script>");
    }
    flush();
}

void file(struct stat *st, int body)    // the file g_path
{
    int fd = open(g_path, O_RDONLY, 0), n, k = 0;
    unsigned long all = (unsigned long)st->st_sizehi << 16 | st->st_size, left = all;
    if (fd < 0) {
        fault("This file");
        return;
    }
    head("200 OK", type_of(g_path));
    puts_("Content-Length: ");
    putn(all);
    puts_("\r\n\r\n");
    flush();
    while (body && left && !g_broken && (n = read(fd, g_buf, left < BUF ? (int)left : BUF)) > 0) {
        send(g_buf, n);
        left -= n;
        if (!(++k & 7))
            watch();
    }
    close(fd);
    if (body)
        tell(g_broken ? "cut off:" : "sent", all - left);
}

void drain(unsigned long left)          // the rest of what a client sends, before it is told no (it would not listen)
{
    if (left > 300000)
        return;
    while (left && get() >= 0)
        left--;
}

void take(unsigned long length)         // PUT: what comes, into g_path; first beside it, so that a broken one costs nothing
{
    char part[LINE], *p;
    unsigned long left = length;
    int fd, n, k = 0, mode = 0644, bad = 0;
    struct stat st;
    if (stat(g_path, &st) == 0) {
        if (is_dir(&st)) {
            drain(left);
            answer("409 Conflict", "a folder has that name");
            return;
        }
        mode = st.st_mode & 0777;
    }
    strcpy(part, g_path);
    for (p = part + strlen(part); p > part && p[-1] != '/'; p--)
        ;
    if (strlen(p) > 14) {
        drain(left);
        answer("400 Bad Request", "a name here has 14 letters at most");
        return;
    }
    strcpy(p, "~webshare");
    fd = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        n = errno;
        drain(left);
        errno = n;
        fault("it cannot be written");
        return;
    }
    while (left) {
        for (n = 0; n < BUF && left; n++, left--) {
            int c = get();
            if (c < 0)
                break;
            g_buf[n] = c;
            if (g_ix < g_n) {           // (what has come already, together)
                int m = g_n - g_ix;
                if (m > BUF - 1 - n)
                    m = BUF - 1 - n;
                if ((unsigned long)m > left - 1)
                    m = left - 1;
                memcpy(g_buf + n + 1, g_in + g_ix, m);
                g_ix += m;
                n += m;
                left -= m;
            }
        }
        if (left && n < BUF) {
            bad = -1;                   // (it has gone)
            break;
        }
        if (left + n == length && n > 3 && g_buf[0] == 'L' && g_buf[1] == 'X' && g_buf[2] == 2)
            mode |= 0111;               // (a program of LinCPC's)
        errno = ENOSPC;
        if (write(fd, g_buf, n) != n) {
            bad = errno;
            break;
        }
        if (!(++k & 7))
            watch();
    }
    if (close(fd) < 0 && !bad)
        bad = errno;
    if (!bad) {
        unlink(g_path);
        if (rename(part, g_path) < 0)
            bad = errno;
        else
            chmod(g_path, mode);
    }
    if (bad) {
        unlink(part);
        if (bad > 0) {
            drain(left);
            errno = bad;
            fault("it does not fit, or cannot be written");
        }
        tell("cut off:", length - left);
        return;
    }
    answer("201 Created", "");
    tell("got", length);
}

void request()                          // what g_c wants
{
    char verb[8];
    const char *v;
    unsigned long length = 0;
    int i, n, known = 0, login, pic, ask = 0, chunked = 0, body;
    struct stat st;
    g_broken = g_on = 0;
    if (line() <= 0)
        return;
    for (i = 0; i < 7 && g_line[i] && g_line[i] != ' '; i++)
        verb[i] = g_line[i];
    verb[i] = 0;
    login = !strcmp(verb, "POST") && has(g_line + i, " /?login ");
    pic = !strcmp(verb, "GET") && has(g_line + i, " /?photo.js ");
    n = strlen(g_line) < LINE - 1 && g_line[i] ? path_of(g_line + i + 1) : -1;
    for (;;) {
        i = line();
        if (i < 0)
            return;
        if (!i)
            break;
        if ((v = is("cookie")) != 0)
            known |= cookie(v);
        else if ((v = is("authorization")) != 0)
            known |= basic(v);
        else if ((v = is("content-length")) != 0)
            for (; *v >= '0' && *v <= '9'; v++)
                length = length * 10 + *v - '0';
        else if (is("transfer-encoding"))
            chunked = 1;
        else if (is("expect"))
            ask = 1;
    }
    if (login) {
        for (i = 0; i < 40 && length; length--) {
            int c = get();
            if (c < 0)
                return;
            g_line[i++] = c;
        }
        g_line[i] = 0;
        if (has(g_line, "code=") && same(g_line + 5)) {
            head("303 See Other", "text/plain");
            puts_("Location: /\r\nContent-Length: 0\r\nSet-Cookie: code=");
            puts_(g_code);
            puts_("; Path=/; HttpOnly; SameSite=Strict\r\n\r\n");
            flush();
            return;
        }
        known = 0;
    }
    if (!known) {                       // (a second for each wrong one: nobody goes through them all)
        if (login)
            sleep(1);
        drain(length);
        head("401 Unauthorized", "text/html; charset=utf-8");
        puts_("\r\n");
        puts_("<!DOCTYPE html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>LinCPC</title>");
        puts_("<style>body{font:16px/1.5 system-ui,sans-serif;max-width:30em;margin:4em auto;padding:0 1em}input,button{font:inherit;padding:.3em}</style>");
        puts_("<h1>LinCPC</h1><p>The code that the Amstrad shows (<code>webshare -k</code>):<form method=post action='/?login'>");
        puts_("<input name=code autofocus autocomplete=off autocapitalize=off> <button>Open</button></form>");
        flush();
        return;
    }
    if (pic) {
        converter();
        return;
    }
    if (n < 0) {
        drain(length);
        answer("400 Bad Request", "that is no path here");
        return;
    }
    body = strcmp(verb, "HEAD");
    if (!body || !strcmp(verb, "GET")) {
        i = n > (int)strlen(g_dir) + 1 && g_path[n - 1] == '/';
        if (n && g_path[n - 1] == '/')  // (a folder's, but the first one's, is without its / from here on)
            g_path[n - 1] = 0;
        if (g_path[0] && stat(g_path, &st) < 0)
            fault("Not here");
        else if (!g_path[0] || is_dir(&st)) {
            if (!i && strlen(g_path) > strlen(g_dir)) {         // (its links go from its /)
                head("301 Moved Permanently", "text/plain");
                puts_("Location: ");
                for (v = g_path + strlen(g_dir); *v; v++)
                    if (*v > ' ' && *v < 127 && *v != '%' && *v != '#' && *v != '?')
                        put(*v);
                    else {
                        put('%');
                        put("0123456789ABCDEF"[*v >> 4 & 15]);
                        put("0123456789ABCDEF"[*v & 15]);
                    }
                puts_("/\r\nContent-Length: 0\r\n\r\n");
                flush();
            } else
                folder(body);
        } else
            file(&st, body);
        return;
    }
    i = strcmp(verb, "PUT") ? strcmp(verb, "DELETE") ? strcmp(verb, "MKCOL") ? 0 : 3 : 2 : 1;
    if (!i) {
        drain(length);
        answer("405 Method Not Allowed", "GET, PUT, DELETE and MKCOL are what there is");
        return;
    }
    if (n && g_path[n - 1] == '/')
        g_path[--n] = 0;
    if (g_ro || n <= (int)strlen(g_dir)) {
        drain(length);
        answer("403 Forbidden", g_ro ? "this is to be read only" : "not this one");
        return;
    }
    if (i == 1) {
        if (chunked) {
            answer("411 Length Required", "its length has to be said first");
            return;
        }
        if (ask)
            send("HTTP/1.1 100 Continue\r\n\r\n", 25);
        take(length);
        return;
    }
    drain(length);
    if (i == 3 && mkdir(g_path, 0755) < 0)
        fault("The folder was not made");
    else if (i == 2 && (stat(g_path, &st) < 0 || (is_dir(&st) ? rmdir(g_path) : unlink(g_path)) < 0))
        fault("Not deleted");
    else {
        answer(i == 3 ? "201 Created" : "200 OK", "");
        tell(i == 3 ? "new folder" : "deleted", -1);
    }
}

// ---- starting ------------------------------------------------------------------------------------
void settings()                             // /etc/webshare.conf: "code CODE", "port N", "dir DIR", "write no"
{
    char *p = g_buf, *q;
    load(CONF, g_buf, BUF);
    for (; *p; p = q) {
        for (q = p; *q && *q != '\n'; q++)
            ;
        if (*q)
            *q++ = 0;
        if (has(p, "code ") && strlen(p) < 25)
            strcpy(g_code, p + 5);
        else if (has(p, "port "))
            g_port = atoi(p + 5);
        else if (has(p, "dir ") && strlen(p) < 64)
            strcpy(g_dir, p + 4);
        else if (!strcmp(p, "write no"))
            g_ro = 1;
    }
    for (p = g_code; *p; p++)
        *p = lower(*p);
}

int conf_new()                          // the service's settings, with a code of their own
{
    int fd = open(CONF, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        printf("webshare: cannot write %s\n", CONF);
        return -1;
    }
    chmod(CONF, 0600);
    code_new();
    strcpy(g_buf, "# webshare, files from the PC and to it (service webshare start)\ncode ");
    strcat(g_buf, g_code);
    strcat(g_buf, "\nport 8080\ndir /mnt\n# write no\n");
    write(fd, g_buf, strlen(g_buf));
    close(fd);
    return 0;
}

int install()                           // a line in /etc/svctab, unless there is one
{
    int n = load("/etc/svctab", g_buf, BUF), i, fd;
    for (i = 0; i < n; i++)
        if ((!i || g_buf[i - 1] == '\n') && has(g_buf + i, "webshare:"))
            return 0;
    fd = open("/etc/svctab", O_WRONLY | O_APPEND | O_CREAT, 0644);
    if (fd < 0)
        return -1;
    if (n && g_buf[n - 1] != '\n')
        write(fd, "\n", 1);
    write(fd, "webshare:/usr/bin/webshare -d\n", 30);
    close(fd);
    return 0;
}

int main(int argc, char **argv)
{
    int i, n, key = 0, idle = 0;
    char ip[24];
    g_buf = (char *)malloc(BUF + 8);
    g_port = 8080;
    for (i = 0; i < WAIT; i++)
        g_wait[i] = -1;
    for (i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-d") || !strcmp(argv[i], "-k") || !strcmp(argv[i], "--install")) {
            settings();
            if (argv[i][1] == '-')
                return install() < 0 || (!g_code[0] && conf_new() < 0);
            if (!g_code[0] && conf_new() < 0)
                return 1;
            if (!g_dir[0])
                strcpy(g_dir, "/mnt");
            g_quiet = 1;
            key = argv[i][1] == 'k';
        } else if (!strcmp(argv[i], "-r"))
            g_ro = 1;
        else if (!strcmp(argv[i], "-p") && i + 1 < argc)
            g_port = atoi(argv[++i]);
        else if (argv[i][0] != '-') {
            if (strlen(argv[i]) > 47) {
                printf("webshare: that path is too long\n");
                return 1;
            }
            strcpy(g_dir, argv[i]);
        }
        else {
            printf("usage: webshare [-r] [-p port] [DIR]\n       webshare -d | -k | --install\n");
            return 2;
        }
    if (key) {
        printf("%s\n", g_code);
        return 0;
    }
    if (chdir(g_dir[0] ? g_dir : ".") < 0) {
        printf("webshare: no such directory: %s\n", g_dir);
        return 1;
    }
    if (!getcwd(g_dir, 60))
        return 1;
    n = strlen(g_dir);
    if (n && g_dir[n - 1] == '/')
        g_dir[n - 1] = 0;
    if (my_address(ip) < 0) {
        printf("webshare: no network (an M4 Board with its WiFi set up is needed)\n");
        return 1;
    }
    if (!g_quiet) {
        code_new();
        printf("In a browser on your PC:\n  http://%s:%d/\n", ip, g_port);         // (lines for a window's 38 columns)
        printf("The code: %s\n", g_code);
        printf("%s: %s\nCTRL+C ends it.\n", g_ro ? "To be read" : "Its files", g_dir[0] ? g_dir : "/");
    }
    for (n = 0;; ) {
        if (next()) {
            request();
            hangup(&g_c);
            n = idle = 0;
            continue;
        }
        if (g_l < 0 && g_wait[0] < 0 && g_wait[1] < 0 && g_wait[2] < 0) {
            sleep(1);                   // (the port may be free a moment after the last client only)
            if (++n > 15) {
                printf("webshare: cannot listen on port %d (another program does?)\n", g_port);
                return 1;
            }
        } else
            n = 0;
        if (++idle > 50)                // (with nobody there it costs the others little)
            msleep(idle < 100 ? 60 : 240);
    }
}
