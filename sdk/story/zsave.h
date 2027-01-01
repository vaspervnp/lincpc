// zsave.h - a game kept, and taken up again (sdk/story/story.cpp)
//
// A kept game is a Quetzal file, as the interpreters of other machines write: FORM, IFZS, then IFhd (which story, and where
// in it), CMem (the memory that it writes to, each byte XOR that of the story's file, runs of zeroes as a zero and how many
// more) and Stks (the frames). So a game can go on on another machine, or come from there.
char v_name[64];                        // the last name given
char v_undo[20];                        // the file of save_undo
int v_fd, v_n, v_at;
long v_pos;
char v_b[128];

void v_flush()
{
    if (v_n && write(v_fd, v_b, v_n) != v_n)
        v_at = -1;
    v_pos += v_n;
    v_n = 0;
}

void v_put(int c)
{
    v_b[v_n++] = c;
    if (v_n == 128)
        v_flush();
}

void v_word(int v)
{
    v_put(v >> 8);
    v_put(v);
}

void v_long(long v)
{
    v_word((int)(v >> 16));
    v_word((int)v);
}

void v_text(const char *s)
{
    for (; *s; s++)
        v_put(*s);
}

int v_get()                             // -1: no more
{
    if (v_at == v_n) {
        v_n = read(v_fd, v_b, 128);
        v_at = 0;
        if (v_n <= 0) {
            v_n = 0;
            return -1;
        }
    }
    v_pos++;
    return v_b[v_at++] & 255;
}

int v_gword()
{
    int h = v_get();
    return h << 8 | v_get() & 255;
}

char *v_old(u16 b)                      // block b as the story's file has it
{
    int keep = g_swap;
    g_swap = -1;
    block_io(b, v_io, 0);
    g_swap = keep;
    return v_io;
}

int v_frames(int out)                   // the stack as bytes: how many; written too
{
    long size = 0;
    u16 *f = stk + 4, *end, *next;      // each frame's first variable
    while (f) {
        int nl = f == stk + 4 ? 0 : f[-2] & 15, got = f[-2] >> 4 & 7, how = f[-2] >> 8, mask = 0, k;
        next = 0;                       // (the frames are found from the last one back)
        end = zsp;
        for (u16 *g = zfp; g > f; g = (u16 *)((char *)stk + g[-1]))
            next = g;
        if (next)
            end = next - 4;
        size += 8 + (end - f) * 2;
        if (out) {
            int first = f == stk + 4;
            v_put(first ? 0 : f[-4] >> 8);
            v_put(first ? 0 : f[-4]);
            v_put(first ? 0 : f[-3]);
            v_put(nl | (how & FR_VOID ? 16 : 0));
            v_put(first || how & FR_VOID ? 0 : f[-3] >> 8);
            for (k = 0; k < got; k++)
                mask |= 1 << k;
            v_put(mask);
            v_word(end - f - nl);
            for (; f < end; f++)
                v_word(*f);
        }
        f = next;
    }
    return (int)size;
}

int v_memory(int out)                   // the memory, packed: how many bytes; written too
{
    u16 size = 0, b, last = rw(14);
    int zeros = 0;
    for (b = 0; b < g_ndyn; b++) {
        char *o = v_old(b), *p = blk(b);
        int k = 0, max = b == last >> 8 ? last & 255 : 256;
        while (k < max) {
            int same = memdiff(o + k, p + k, max - k), c;
            zeros += same;
            k += same;
            while (zeros >= 256) {      // (a run is 256 at most)
                zeros -= 256;
                size += 2;
                if (out) {
                    v_put(0);
                    v_put(255);
                }
            }
            if (k == max)
                break;
            if (zeros) {
                size += 2;
                if (out) {
                    v_put(0);
                    v_put(zeros - 1);
                }
                zeros = 0;
            }
            c = o[k] ^ p[k];
            k++;
            size++;
            if (out)
                v_put(c);
        }
    }
    return size;                        // (zeroes at the end are not written)
}

int keep_game(const char *name)         // 1, 0: it could not be
{
    u16 mem = v_memory(0);
    int fr = v_frames(0), at = pc_low();
    v_fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (v_fd < 0)
        return 0;
    v_n = v_at = 0;
    v_pos = 0;
    v_text("FORM");
    v_long(4L + 8 + 14 + 8 + mem + (mem & 1) + 8 + fr);
    v_text("IFZSIFhd");
    v_long(13);
    v_word(rw(2));
    for (int k = 0; k < 6; k++)
        v_put(rb(0x12 + k));
    v_word(rw(0x1C));
    v_put(zpcb >> 8);
    v_put(zpcb);
    v_put(at);
    v_put(0);
    v_text("CMem");
    v_long((long)mem);
    v_memory(1);
    if (mem & 1)
        v_put(0);
    v_text("Stks");
    v_long((long)fr);
    v_frames(1);
    v_flush();
    close(v_fd);
    return v_at == 0;
}

int v_stack(long end)                   // the frames from the file: 0, they are not right
{
    u16 *f = stk, *last = 0;
    while (v_pos < end) {
        int b1 = v_get(), b2 = v_get(), b3 = v_get(), fl = v_get(), var = v_get(), mask = v_get(), nw = v_gword(), got = 0, k;
        if (mask < 0 || f + 4 + (fl & 15) + nw >= stk + g_nstk)
            return 0;
        while (mask) {
            got++;
            mask >>= 1;
        }
        f[0] = b1 << 8 | b2;
        f[1] = b3 | var << 8;
        f[2] = fl & 15 | got << 4 | (fl & 16 ? FR_VOID << 8 : 0);
        f[3] = last ? (char *)last - (char *)stk : 0;
        f += 4;
        last = f;
        for (k = (fl & 15) + nw; k > 0; k--)
            *f++ = v_gword();
    }
    if (!last)
        return 0;
    zfp = last;
    zsp = f;
    return 1;
}

void q_block(u16 b, long end)           // a block as it was written (UMem); past its end, as the story's file has it
{
    char *q = v_old(b), *p = blk(b);
    for (int o = 0; o < 256; o++)
        p[o] = v_pos < end ? v_get() : q[o];
}

int take_up(const char *name)           // 1, 0: nothing has changed, -1: it is lost half way
{
    char id[5];
    u16 b = 0, npcb = 0;
    int npc = 0, got = 0, k, c, flags = rw(16);
    long end;
    v_fd = open(name, O_RDONLY, 0);
    if (v_fd < 0)
        return 0;
    v_n = v_at = 0;
    v_pos = 0;
    for (k = 0; k < 4; k++)
        id[k] = v_get();
    for (k = 0; k < 8; k++)
        v_get();
    if (memcmp(id, "FORM", 4)) {
        close(v_fd);
        return 0;
    }
    while (got < 7) {
        for (k = 0; k < 4; k++)
            id[k] = c = v_get();
        if (c < 0)
            break;
        end = (long)v_gword() << 16;
        end |= (long)v_gword() & 0xFFFF;
        end += v_pos;
        if (!memcmp(id, "IFhd", 4)) {
            int bad = v_gword() != (s16)rw(2) && v_pos;
            for (k = 0; k < 6; k++)
                bad |= v_get() != rb(0x12 + k);
            bad |= (u16)v_gword() != (u16)rw(0x1C);
            if (bad)                    // (another story's)
                break;
            npcb = v_gword();
            npc = v_get();
            got |= 1;
        } else if (!memcmp(id, "CMem", 4) && got & 1) {
            int run = 0, o = 0;
            char *p, *q;
            for (b = 0; b < g_ndyn; b++) {
                q = v_old(b);
                p = blk(b);
                for (o = 0; o < 256; o++) {
                    c = 0;
                    if (run)
                        run--;
                    else if (v_pos < end) {
                        c = v_get();
                        if (!c)
                            run = v_get();
                    }
                    p[o] = q[o] ^ c;
                }
                g_dirty[b] = 1;
            }
            got |= 2;
        } else if (!memcmp(id, "UMem", 4) && got & 1) {         // (not packed)
            for (b = 0; b < g_ndyn; b++) {
                q_block(b, end);
                g_dirty[b] = 1;
            }
            got |= 2;
        } else if (!memcmp(id, "Stks", 4) && got & 2) {
            if (!v_stack(end))
                break;
            got |= 4;
        }
        while (v_pos < end && v_get() >= 0)
            ;
        if (end & 1)
            v_get();
    }
    close(v_fd);
    if (got == 7) {
        tell_it();
        ww(16, rw(16) & 0xFFFC | flags & 3);    // (the transcript goes on as it was)
        setpc(npcb, npc);
        return 1;
    }
    if (got & 2) {
        fatal("the kept game is not whole");
        return -1;
    }
    return 0;
}

int ask_name(const char *what)          // "Save in [lost.sav]: " into v_name: 1, 0: nothing was typed or there is no more
{
    char b[50], t[72];
    const char *p = g_path, *q;
    int k, keep = win;
    if (!v_name[0]) {                   // at first the story's own name, in the player's directory (here)
        for (q = p; *q; q++)
            if (*q == '/')
                p = q + 1;
        for (k = 0; p[k] && p[k] != '.' && k < 8; k++)
            v_name[k] = p[k];
        strcpy(v_name + k, ".sav");
    }
    win = 0;
    strcpy(t, what);
    strcat(t, " [");
    strcat(t, v_name);
    strcat(t, "]: ");
    for (p = t; *p; p++)
        lout(*p);
    k = line_in(b, 48, 0, 0);
    win = keep;
    if (k == -2)
        return 0;
    if (b[0])
        strcpy(v_name, b);
    return 1;
}
