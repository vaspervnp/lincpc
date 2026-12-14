"""A program in a terminal, for tests: it runs on a pseudo-terminal, and a small
screen keeps what it draws.

The screen knows what LinCPC's terminal knows and the editor uses: the cursor
to a place (ESC [ row ; column H), inverse video (ESC [ 7 m, ESC [ 0 m), the
rest of the line cleared (ESC [ 0 K), the screen cleared (ESC [ 2 J), the
cursor shown and hidden, and a line feed on the last line, which moves
everything up.
"""
import fcntl, os, pty, re, select, struct, subprocess, termios, time


class Screen:
    def __init__(self, cols=80, rows=24):
        self.cols, self.rows = cols, rows
        self.cell = [[" "] * cols for _ in range(rows)]
        self.inv = [[False] * cols for _ in range(rows)]
        self.r = self.c = 0
        self.inverse = False
        self.cursor = True
        self.pending = b""
        self.unknown = []                  # escape sequences the screen was sent and does not know

    def scroll(self):
        self.cell.pop(0)
        self.inv.pop(0)
        self.cell.append([" "] * self.cols)
        self.inv.append([False] * self.cols)

    def feed(self, data):
        data = self.pending + data
        self.pending = b""
        i = 0
        while i < len(data):
            b = data[i]
            if b == 27:
                m = re.match(rb"\x1b\[(\??[0-9;]*)([A-Za-z])", data[i:])
                if not m:
                    if len(data) - i < 12:  # not all of it has arrived
                        self.pending = data[i:]
                        return
                    self.unknown.append(data[i:i + 6])
                    i += 1
                    continue
                self.escape(m.group(1).decode(), m.group(2).decode())
                i += m.end()
                continue
            i += 1
            if b == 13:
                self.c = 0
            elif b == 10:
                self.c = 0
                self.r += 1
                if self.r == self.rows:
                    self.r -= 1
                    self.scroll()
            elif b == 8:
                self.c = max(0, self.c - 1)
            elif b >= 32:
                ch = chr(b)
                if b >= 0xC0:                   # UTF-8: a character of several bytes, one cell
                    n = 2 if b < 0xE0 else 3 if b < 0xF0 else 4
                    if len(data) - (i - 1) < n:
                        self.pending = data[i - 1:]
                        return
                    ch = data[i - 1:i - 1 + n].decode("utf-8", "replace")
                    i += n - 1
                elif b >= 0x80:
                    ch = "?"
                self.cell[self.r][self.c] = ch
                self.inv[self.r][self.c] = self.inverse
                self.c += 1
                if self.c == self.cols:
                    self.c = 0
                    self.r += 1
                    if self.r == self.rows:
                        self.r -= 1
                        self.scroll()

    def escape(self, args, final):
        if final == "H":
            p = [int(x) if x else 1 for x in (args.split(";") + ["", ""])[:2]]
            self.r = min(max(p[0], 1), self.rows) - 1
            self.c = min(max(p[1], 1), self.cols) - 1
        elif final == "m":
            self.inverse = args == "7"
        elif final == "K" and args in ("", "0"):
            for c in range(self.c, self.cols):
                self.cell[self.r][c] = " "
                self.inv[self.r][c] = False
        elif final == "J" and args == "2":
            for r in range(self.rows):
                self.cell[r] = [" "] * self.cols
                self.inv[r] = [False] * self.cols
            self.r = self.c = 0
        elif final in "hl" and args == "?25":
            self.cursor = final == "h"
        else:
            self.unknown.append("ESC[" + args + final)

    def line(self, r):
        return "".join(self.cell[r]).rstrip()

    def lines(self):
        return [self.line(r) for r in range(self.rows)]

    def inverse_on(self, r):                # the part of a line that stands in inverse video
        return "".join(ch if iv else " " for ch, iv in zip(self.cell[r], self.inv[r])).strip()

    def text(self):
        return "\n".join(self.lines())


class Program:
    def __init__(self, argv, cwd=None, cols=80, rows=24, env=None):
        self.screen = Screen(cols, rows)
        self.master, slave = pty.openpty()
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))
        self.proc = subprocess.Popen(argv, stdin=slave, stdout=slave, stderr=slave, cwd=cwd, env=env, close_fds=True)
        os.close(slave)
        self.settle()

    def settle(self, quiet=0.08, limit=5.0):    # until the program has written what it wanted to
        end = time.time() + limit
        last = time.time()
        while time.time() < end:
            r, _, _ = select.select([self.master], [], [], 0.02)
            if r:
                try:
                    data = os.read(self.master, 65536)
                except OSError:
                    break
                if not data:
                    break
                self.screen.feed(data)
                last = time.time()
            elif time.time() - last > quiet:
                break

    def keys(self, data):                    # one key after the other, as a person types
        if isinstance(data, str):
            data = data.encode()
        for part in re.findall(rb"\x1b\[[0-9]*[A-Za-z~]|.", data, re.S):
            os.write(self.master, part)
            self.settle(quiet=0.03)

    def type(self, text):                    # a run of plain characters, at once
        os.write(self.master, text.encode())
        self.settle()

    def ended(self, wait=3.0):
        try:
            return self.proc.wait(timeout=wait)
        except subprocess.TimeoutExpired:
            return None

    def close(self):
        if self.proc.poll() is None:
            self.proc.kill()
        os.close(self.master)


UP, DOWN, RIGHT, LEFT = "\x1b[A", "\x1b[B", "\x1b[C", "\x1b[D"
DEL = "\x1b[3~"
ESC = "\x1b"


def ctrl(letter):
    return chr(ord(letter.upper()) - 64)
