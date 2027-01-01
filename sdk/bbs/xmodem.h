// xmodem.h - files over a line by XMODEM (plan item 259): with a sum or CRC-16, blocks of 128 bytes or of 1024
//
// The program has byte(ticks), some(to, n, ticks), raw(c), raws(p, n), flush() and l_gone (line.h, telnet.cpp).
#ifndef BBS_XMODEM_H
#define BBS_XMODEM_H

enum { SOH = 1, STX = 2, EOT = 4, ACK = 6, NAK = 21, CAN = 24 };
#ifndef X_BUF                            // (a program with 1,024 bytes to lend says where)
char x_buf[1024];
#else
#define x_buf X_BUF
#endif
long x_bytes;                           // so many have gone or come
const char *x_why;                      // what went wrong

unsigned x_crc(const char *p, int n)
{
    char hi = 0, lo = 0, x;             // (a byte at a time, without a table: with x^16 + x^12 + x^5 + 1 that is three shifts)
    for (; n; n--) {
        x = hi ^ *p++;
        x ^= (x & 255) >> 4;
        hi = lo ^ x << 4 ^ (x & 255) >> 3;
        lo = x ^ x << 5;
    }
    return (unsigned)(hi & 255) << 8 | (lo & 255);
}

int x_send(int fd, int large)           // the file goes: 1 it is there
{
    int c, n, k, size, crc = -1, no = 1, tries;
    unsigned s;
    x_bytes = 0;
    x_why = "Nobody asked for it in a minute";
    for (tries = 0; crc < 0; tries++) {
        c = byte(500);
        if (c == -2 || c == CAN || tries == 300 || (c == -1 && tries > 6))
            return 0;
        if (c == 'C' || c == NAK)
            crc = c == 'C';
    }
    for (;;) {
        n = 0;
        size = large && crc ? 1024 : 128;
        while (n < size && (k = read(fd, x_buf + n, size - n)) > 0)
            n += k;
        if (!n)
            break;
        if (n <= 128)
            size = 128;
        memset(x_buf + n, 26, size - n);
        for (tries = 0;; tries++) {
            if (tries == 10) {
                x_why = "Too many mistakes";
                raw(CAN); raw(CAN);
                flush();
                return 0;
            }
            raw(size == 1024 ? STX : SOH);
            raw(no);
            raw(255 - (no & 255));
            raws(x_buf, size);
            if (crc) {
                s = x_crc(x_buf, size);
                raw(s >> 8);
                raw(s);
            } else {
                for (s = k = 0; k < size; k++)
                    s += x_buf[k] & 255;
                raw(s);
            }
            flush();
            do
                c = byte(500);
            while (c >= 0 && c != ACK && c != NAK && c != CAN);
            if (c == ACK)
                break;
            if (c == CAN || c == -2) {
                x_why = "It was stopped there";
                return 0;
            }
        }
        no++;
        x_bytes += n;
    }
    for (tries = 0; tries < 10; tries++) {
        raw(EOT);
        flush();
        c = byte(500);
        if (c == ACK)
            return 1;
        if (c == -2)
            return 0;
    }
    x_why = "The end was not confirmed";
    return 0;
}

int x_fill(int fd, int n)               // n bytes of 26, which were not the end after all
{
    char c = 26;
    for (; n; n--)
        if (write(fd, &c, 1) != 1)
            return 0;
    return 1;
}

int x_get(int fd)                       // one comes: 1 it is there
{
    int c, n, k, size, no = 1, tries = 0, crc = 1, bad, a, b;
    int hold = 0;                       // so many bytes of 26 wait: a block's end may be only what fills it
    unsigned s, t;
    x_bytes = 0;
    x_why = "Nothing came";
    raw('C');
    flush();
    for (;;) {
        c = byte(tries < 4 && no == 1 ? 150 : 500);
        if (c == -2 || c == CAN)
            return 0;
        if (c == -1 || (c != SOH && c != STX && c != EOT)) {
            if (c >= 0)
                continue;               // (noise before a block)
            if (++tries > 20)
                return 0;
            if (no == 1 && tries == 4)
                crc = 0;                // (who knows no CRC waits for this)
            raw(no == 1 && crc ? 'C' : NAK);
            flush();
            continue;
        }
        if (c == EOT) {
            raw(ACK);
            flush();
            return 1;
        }
        size = c == STX ? 1024 : 128;
        a = byte(50);
        b = byte(50);
        n = some(x_buf, size, 50);
        bad = n < size || a + b != 255;
        s = byte(50);
        if (crc) {
            t = byte(50);
            bad |= (s << 8 | (t & 255)) != x_crc(x_buf, size);
        } else {
            for (t = k = 0; k < size; k++)
                t += x_buf[k] & 255;
            bad |= (s & 255) != (t & 255);
        }
        if (bad) {
            x_why = "Too many mistakes";
            if (++tries > 20)
                return 0;
            while (byte(25) >= 0)
                ;
            raw(NAK);
            flush();
            continue;
        }
        tries = 0;
        if (a == (no & 255)) {
            for (n = size; n && x_buf[n - 1] == 26; n--)
                ;
            if (n && (!x_fill(fd, hold) || write(fd, x_buf, n) != n)) {
                x_why = "There is no room for it";
                raw(CAN); raw(CAN);
                flush();
                return 0;
            }
            if (n) {
                x_bytes += hold + n;
                hold = 0;
            }
            hold += size - n;
            no++;
        } else if (a != (no - 1 & 255)) {
            raw(CAN); raw(CAN);
            flush();
            x_why = "A part of it is missing";
            return 0;
        }
        raw(ACK);
        flush();
    }
}
#endif
