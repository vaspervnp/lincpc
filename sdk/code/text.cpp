// text.cpp - the text that is being edited.
//
// A source file can be several times the memory a program of LinCPC has, so
// the text is not in memory. It is a row of blocks of up to 1024 bytes, each
// holding whole lines, and three of them are in memory at a time. A table
// says for every block how long it is, how many lines it has and where its
// bytes are:
//
//   - in the base file, a copy of the file as it was read (in /tmp), or
//   - in the work file, where a block goes when it was changed and its place
//     in memory is needed (63 slots of 1024 bytes: a file holds 64K), or
//   - nowhere yet: a new block that has only been in memory so far.
//
// Typing changes one block. A block that is full is cut in two at a line end;
// when the table is full, neighbours that fit together are joined; when the
// work file is nearly full, the whole text is written out as a new base file
// and the work file starts again empty. Finding line n is a walk along the
// table, and it starts where the last one ended: reading the lines one after
// the other, as the screen does, costs nothing.
//
// What the text keeps true: a block is never empty and ends with a line end;
// a line has 255 characters at most; there is always at least one line.
#include "code.h"

Text text;

char tmpbuf[24];

char *tmpname(int c)                    // a file of this editor: /tmp/code<process>.<c>
{
    int n;
    strcpy(tmpbuf, "/tmp/code");
    itoa(pf_pid(), tmpbuf + 9);
    n = strlen(tmpbuf);
    tmpbuf[n] = '.';
    tmpbuf[n + 1] = c;
    tmpbuf[n + 2] = 0;
    return tmpbuf;
}

void Text::fresh()                      // nothing in memory, nothing in the work file
{
    int i;
    for (i = 0; i < NCACHE; i++) {
        slot[i].blk = -1;
        slot[i].dirty = 0;
        order[i] = i;
    }
    memset(slotused, 0, NSLOT);
    nslots = 0;
    freeslots = NSLOT;
    forget();
}

void Text::forget()                     // the next look starts at the first line
{
    cb = 0;
    cl = 0;
    mn = 0;
    mo = 0;
}

void Text::init()
{
    basefd = workfd = -1;
    which = 1;
    nblk = 0;
    lines = 0;
    bytes = 0;
    err = 0;
    broke = 0;
    fresh();
}

void Text::done()
{
    if (basefd >= 0)
        close(basefd);
    if (workfd >= 0)
        close(workfd);
    basefd = workfd = -1;
    unlink(tmpname('a'));
    unlink(tmpname('b'));
    unlink(tmpname('w'));
}

int Text::count(const char *p)          // the line ends in a piece of text
{
    int n = 0;
    while ((p = strchr(p, '\n')) != NULL) {
        n++;
        p++;
    }
    return n;
}

// ---- blocks in memory ----
void Text::touch(int i)                 // slot i was used just now
{
    int k = 0;
    while (order[k] != i)
        k++;
    for (; k > 0; k--)
        order[k] = order[k - 1];
    order[0] = i;
}

int Text::newslot()
{
    int i;
    for (i = 0; i < nslots; i++)
        if (!slotused[i])
            break;
    if (i == NSLOT)
        return -1;
    if (i == nslots)
        nslots++;
    slotused[i] = 1;
    freeslots--;
    return i;
}

int Text::putback(Slot *s)              // a changed block goes to the work file
{
    Blk *k = &blk[s->blk];
    int had = k->work == 1;
    int n = had ? k->pos : newslot();
    unsigned at;
    if (n < 0) {
        err = ENOSPC;
        return -1;
    }
    at = n;
    at = at * BLOCK;
    // (always a whole slot, so that the file grows in slots: it cannot have holes)
    if (pf_seek(workfd, at) < 0 || write(workfd, s->data, BLOCK) != BLOCK) {
        err = errno ? errno : EIO;
        if (!had) {
            slotused[n] = 0;
            freeslots++;
            if (n == nslots - 1)
                nslots--;
        }
        return -1;
    }
    k->pos = n;
    k->work = 1;
    s->dirty = 0;
    return 0;
}

// A place in memory for another block: that of the block used longest ago,
// but not `keep`. A block that was changed is written to the work file
// first; if that fails, the next one is tried. When none can be written the
// oldest is given up with its changes, and err says why.
Slot *Text::grab(Slot *keep)
{
    int k, last = -1;
    Slot *s;
    for (k = NCACHE - 1; k >= 0; k--) {
        s = &slot[(int)order[k]];
        if (s == keep)
            continue;
        if (last < 0)
            last = order[k];
        if (s->blk >= 0 && s->dirty && putback(s) < 0)
            continue;
        last = order[k];
        break;
    }
    s = &slot[last];
    s->blk = -1;
    s->dirty = 0;
    touch(last);
    return s;
}

Slot *Text::get2(int b, Slot *keep)     // block b in memory, without giving up `keep` for it
{
    int i, fd;
    unsigned at;
    Slot *s;
    Blk *k;
    for (i = 0; i < NCACHE; i++)
        if (slot[i].blk == b) {
            touch(i);
            return &slot[i];
        }
    s = grab(keep);
    k = &blk[b];
    s->blk = b;
    at = k->pos;
    fd = basefd;
    if (k->work == 1) {
        at = at * BLOCK;
        fd = workfd;
    }
    if (k->work == 2 || pf_seek(fd, at) < 0 || read(fd, s->data, k->len) != k->len) {
        err = errno ? errno : EIO;      // (the block is lost: lines of nothing stand in for it)
        memset(s->data, ' ', k->len);
        k->lines = 1;
        s->data[k->len - 1] = '\n';
    }
    s->data[k->len] = 0;
    return s;
}

Slot *Text::get(int b)
{
    return get2(b, NULL);
}

// ---- the table ----
void Text::kill(int b)                  // an empty block leaves the table
{
    int i;
    if (blk[b].work == 1) {
        slotused[blk[b].pos] = 0;
        freeslots++;
    }
    for (i = 0; i < NCACHE; i++) {
        if (slot[i].blk == b) {
            slot[i].blk = -1;
            slot[i].dirty = 0;
        } else if (slot[i].blk > b)
            slot[i].blk--;
    }
    memmove((char *)&blk[b], (char *)&blk[b + 1], (nblk - b - 1) * sizeof(Blk));
    nblk--;
    if (cb >= b)
        forget();
}

int Text::split(int b)                  // a block becomes two, cut at the line end nearest to its middle
{
    Slot *s = get(b), *t;
    Blk *k = &blk[b];
    unsigned m;
    int i;
    char *q = strchr(s->data + k->len / 2, '\n');
    m = q - s->data + 1;
    if (m == k->len) {                  // the middle is in the last line: cut in front of that
        m = k->len / 2;
        while (m > 0 && s->data[m - 1] != '\n')
            m--;
        if (m == 0)
            return -1;                  // (one line: nothing to cut)
    }
    t = grab(s);
    for (i = 0; i < NCACHE; i++)
        if (slot[i].blk > b)
            slot[i].blk++;
    memmove((char *)&blk[b + 2], (char *)&blk[b + 1], (nblk - b - 1) * sizeof(Blk));
    nblk++;
    t->blk = b + 1;
    t->dirty = 1;
    memcpy(t->data, s->data + m, k->len - m + 1);
    blk[b + 1].pos = 0;
    blk[b + 1].work = 2;
    blk[b + 1].len = k->len - m;
    blk[b + 1].lines = count(t->data);
    k->lines -= blk[b + 1].lines;
    k->len = m;
    s->data[m] = 0;
    s->dirty = 1;
    forget();
    return 0;
}

// The table is full: neighbours that fit into one block with room to spare
// become one. (There are always some: 160 blocks of a text of 65000 bytes
// have 406 bytes each on average.)
void Text::compact()
{
    int b;
    Slot *s, *u;
    for (b = 0; b + 1 < nblk; b++) {
        if (blk[b].len + blk[b + 1].len > BLOCK - 192)
            continue;
        if (room() < 0)
            return;
        s = get(b);
        u = get2(b + 1, s);
        memcpy(s->data + blk[b].len, u->data, blk[b + 1].len + 1);
        blk[b].len += blk[b + 1].len;
        blk[b].lines += blk[b + 1].lines;
        s->dirty = 1;
        kill(b + 1);
    }
    forget();
}

// The whole text goes into a new base file, and the work file starts again.
// Nothing changes before all of it is written: if the disc is full, the text
// is as it was.
int Text::flushall()
{
    int other = which ? 'a' : 'b';
    int out = open(tmpname(other), O_RDWR | O_CREAT | O_TRUNC, 0600);
    int i;
    unsigned off = 0;
    Slot *s;
    if (out < 0) {
        err = errno;
        return -1;
    }
    for (i = 0; i < nblk; i++) {
        s = get(i);
        if (write(out, s->data, blk[i].len) != blk[i].len) {
            err = errno ? errno : ENOSPC;
            close(out);
            unlink(tmpname(other));
            return -1;
        }
    }
    for (i = 0; i < nblk; i++) {
        blk[i].pos = off;
        blk[i].work = 0;
        off += blk[i].len;
    }
    for (i = 0; i < NCACHE; i++)
        slot[i].dirty = 0;
    if (basefd >= 0)
        close(basefd);
    unlink(tmpname(which ? 'b' : 'a'));
    basefd = out;
    which = !which;
    close(workfd);
    workfd = open(tmpname('w'), O_RDWR | O_CREAT | O_TRUNC, 0600);
    memset(slotused, 0, NSLOT);
    nslots = 0;
    freeslots = NSLOT;
    return 0;
}

// Before a change: every block in memory that is changed and has no slot may
// need one when its place is taken, and a change makes up to three such. So
// there are always six slots free, or the text is written out first.
int Text::room()
{
    if (freeslots < 6 && flushall() < 0)
        return -1;
    return 0;
}

// ---- reading a file ----
// The file `in` becomes the base file and the table. On the way a carriage
// return goes, a tab becomes blanks up to the next column that 4 divides
// (not in a program that defines TEXT_TABS before it takes this file in), a
// zero byte becomes a blank, a line of more than 255 characters is broken,
// and a last line without an end gets one. A piece of the file that has no
// such bytes is moved with memcpy: looking at every byte takes a Z80 seconds.
int Text::build(int in)
{
    char *ib = slot[1].data;            // what was read and is not used yet: ib[ip .. iend)
    char *bb = slot[0].data;            // the block that is being filled
    unsigned ip = 0, iend = 0, bn = 0, off = 0, s, nl, len, col, k;
    int other = which ? 'a' : 'b';
    int out, got, c, eof = 0, clean = 1;
    char *q;
    out = open(tmpname(other), O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (out < 0) {
        err = errno;
        return -1;
    }
    for (;;) {
        if (ip == iend && !eof) {
            got = read(in, ib, BLOCK);
            if (got < 0) {
                err = errno;
                break;
            }
            if (got == 0)
                eof = 1;
            ip = 0;
            iend = got;
            ib[got] = 0;
#ifdef TEXT_TABS                        // (a program that keeps a file's tabs as they are: joe)
            clean = strlen(ib) == got && !strchr(ib, '\r');
#else
            clean = strlen(ib) == got && !strchr(ib, '\t') && !strchr(ib, '\r');
#endif
        }
        if (clean && ip < iend) {
            len = iend - ip;
            if (len > FILL - bn)
                len = FILL - bn;
            memcpy(bb + bn, ib + ip, len);
            bn += len;
            ip += len;
        }
        while (ip < iend && bn < FILL) {
            c = ib[ip++];
            if (c == '\r')
                continue;
#ifndef TEXT_TABS
            if (c == '\t') {
                col = 0;
                for (k = bn; k > 0 && bb[k - 1] != '\n'; k--)
                    col++;
                do {
                    bb[bn++] = ' ';
                    col++;
                } while (col & 3);
                continue;
            }
#endif
            bb[bn++] = c ? c : ' ';
        }
        if (bn < FILL && !(eof && ip == iend))
            continue;
        // the whole lines that are in bb become a block; the piece of a line behind them waits for the rest
        if (eof && ip == iend && bn > 0 && bb[bn - 1] != '\n')
            bb[bn++] = '\n';
        bb[bn] = 0;
        s = 0;
        nl = 0;
        for (;;) {
            q = strchr(bb + s, '\n');
            len = q ? q - (bb + s) : bn - s;
            if (len > LINEMAX) {        // too long a line ends here
                memmove(bb + s + LINEMAX + 1, bb + s + LINEMAX, bn - (s + LINEMAX) + 1);
                bb[s + LINEMAX] = '\n';
                bn++;
                broke = 1;
                continue;
            }
            if (!q)
                break;
            nl++;
            s += len + 1;
        }
        if (s) {
            if (s > TEXTMAX - bytes || nblk == MAXB) {
                err = E_TOOBIG;
                break;
            }
            if (write(out, bb, s) != s) {
                err = errno ? errno : ENOSPC;
                break;
            }
            blk[nblk].pos = off;
            blk[nblk].len = s;
            blk[nblk].lines = nl;
            blk[nblk].work = 0;
            nblk++;
            off += s;
            lines += nl;
            bytes += s;
            memmove(bb, bb + s, bn - s);
            bn -= s;
        }
        if (eof && ip == iend) {
            basefd = out;
            which = !which;
            return 0;
        }
    }
    close(out);
    unlink(tmpname(other));
    return -1;
}

int Text::load(const char *path)
{
    int in, r = 0;
    Slot *s;
    done();
    nblk = 0;
    lines = 0;
    bytes = 0;
    err = 0;
    broke = 0;
    fresh();
    workfd = open(tmpname('w'), O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (workfd < 0) {
        err = errno;
        r = -1;
    } else {
        in = path[0] ? open(path, O_RDONLY, 0) : -1;
        if (!path[0])                   // (no name: a new text)
            errno = ENOENT;
        if (in >= 0) {
            r = build(in);
            close(in);
        } else if (errno != ENOENT) {
            err = errno;
            r = -1;
        }
    }
    if (r < 0 || nblk == 0) {           // nothing was read: a text of one empty line
        nblk = 1;
        lines = 1;
        bytes = 1;
        blk[0].pos = 0;
        blk[0].len = 1;
        blk[0].lines = 1;
        blk[0].work = 2;
        fresh();
        s = &slot[0];
        s->blk = 0;
        s->dirty = 1;
        s->data[0] = '\n';
        s->data[1] = 0;
    }
    forget();
    return r;
}

// The blocks, one after the other, into the file. The text stays where it
// is: if the disc is full the file is cut short, the text is not.
int Text::save(const char *path)
{
    int out = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int i, r = 0;
    Slot *s;
    if (out < 0) {
        err = errno;
        return -1;
    }
    for (i = 0; i < nblk && r == 0; i++) {
        s = get(i);
        if (write(out, s->data, blk[i].len) != blk[i].len) {
            err = errno ? errno : ENOSPC;
            r = -1;
        }
    }
    close(out);
    return r;
}

// ---- lines ----
void Text::find(unsigned n)             // cb, cl: the block that line n is in
{
    if (n < cl) {
        if (n < cl - n) {               // nearer to the start than to here
            cb = 0;
            cl = 0;
        } else
            while (n < cl) {
                cb--;
                cl -= blk[cb].lines;
            }
        mn = cl;
        mo = 0;
    }
    while (n - cl >= blk[cb].lines) {
        cl += blk[cb].lines;
        cb++;
        mn = cl;
        mo = 0;
    }
}

char *Text::line(unsigned n, int *len)
{
    Slot *s;
    char *p, *q;
    if (n >= lines)
        n = lines - 1;
    find(n);
    s = get(cb);
    if (n < mn) {
        if (n - cl < mn - n) {          // nearer to the start of the block
            mn = cl;
            mo = 0;
        } else
            while (mn > n) {            // back a line: in front of mo is the end of that one
                mo--;
                while (mo > 0 && s->data[mo - 1] != '\n')
                    mo--;
                mn--;
            }
    }
    while (mn < n) {
        q = strchr(s->data + mo, '\n');
        if (!q)
            break;
        mo = q - s->data + 1;
        mn++;
    }
    p = s->data + mo;
    q = strchr(p, '\n');
    *len = q ? q - p : strlen(p);
    return p;
}

// Line n in a block that has `need` bytes free: its slot, and where in the
// block the line begins.
Slot *Text::place(unsigned n, int need, unsigned *off)
{
    int len;
    for (;;) {
        line(n, &len);
        if (blk[cb].len + need <= BLOCK)
            break;
        if (nblk == MAXB) {
            compact();
            if (nblk == MAXB)
                return NULL;
        } else if (split(cb) < 0)
            return NULL;
    }
    *off = mo;
    return get(cb);
}

int Text::insert(unsigned n, int col, const char *s, int count)
{
    unsigned o, room_left = TEXTMAX - bytes;
    Slot *t;
    char *p;
    int i, nl = 0;
    if (count <= 0)
        return 0;
    if (count > 256 || count > room_left) {
        err = E_TOOBIG;
        return -1;
    }
    if (room() < 0)
        return -1;
    t = place(n, count, &o);
    if (!t) {
        err = E_TOOBIG;
        return -1;
    }
    p = t->data + o + col;
    memmove(p + count, p, blk[cb].len - (o + col) + 1);
    memcpy(p, s, count);
    for (i = 0; i < count; i++)
        if (s[i] == '\n')
            nl++;
    blk[cb].len += count;
    blk[cb].lines += nl;
    lines += nl;
    bytes += count;
    t->dirty = 1;
    mn = n;
    mo = o;
    return 0;
}

int Text::erase(unsigned n, int col, int count)
{
    unsigned o;
    Slot *t;
    char *p;
    if (count <= 0)
        return 0;
    if (room() < 0)
        return -1;
    t = place(n, 0, &o);
    if (!t)
        return -1;
    p = t->data + o + col;
    memmove(p, p + count, blk[cb].len - (o + col + count) + 1);
    blk[cb].len -= count;
    bytes -= count;
    t->dirty = 1;
    mn = n;
    mo = o;
    return 0;
}

int Text::join(unsigned n)
{
    unsigned o;
    int len, len2, b;
    Slot *t, *u;
    char *p;
    if (n + 1 >= lines)
        return 0;
    if (room() < 0)
        return -1;
    line(n, &len);
    b = cb;
    o = mo;
    if (o + len + 1 < blk[b].len) {     // the next line is in the same block: the line end between them goes
        t = get(b);
        p = t->data + o + len;
        memmove(p, p + 1, blk[b].len - (o + len + 1) + 1);
        blk[b].len--;
        blk[b].lines--;
    } else {                            // it is the first of the next block: it moves over
        u = get(b + 1);
        len2 = strchr(u->data, '\n') - u->data;
        t = place(n, len2, &o);
        if (!t) {
            err = E_TOOBIG;
            return -1;
        }
        b = cb;
        u = get2(b + 1, t);
        memcpy(t->data + o + len, u->data, len2 + 1);
        blk[b].len += len2;
        t->data[blk[b].len] = 0;
        blk[b + 1].len -= len2 + 1;
        blk[b + 1].lines--;
        memmove(u->data, u->data + len2 + 1, blk[b + 1].len + 1);
        u->dirty = 1;
        if (blk[b + 1].len == 0)
            kill(b + 1);
    }
    t->dirty = 1;
    lines--;
    bytes--;
    mn = n;
    mo = o;
    return 0;
}

int Text::drop(unsigned n)
{
    unsigned o;
    int len, b;
    Slot *t;
    char *p;
    if (room() < 0)
        return -1;
    line(n, &len);
    if (lines == 1)                     // the only line: it stays, empty
        return erase(0, 0, len);
    b = cb;
    o = mo;
    t = get(b);
    p = t->data + o;
    memmove(p, p + len + 1, blk[b].len - (o + len + 1) + 1);
    blk[b].len -= len + 1;
    blk[b].lines--;
    lines--;
    bytes -= len + 1;
    t->dirty = 1;
    if (blk[b].len == 0)
        kill(b);
    else {
        mn = cl;                        // (what is line n now may be in the next block)
        mo = 0;
    }
    return 0;
}
