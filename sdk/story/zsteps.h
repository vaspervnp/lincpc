// zsteps.h - the Z-machine's instructions (sdk/story/story.cpp), by the numbers of decode()
int hx;                                 // a line's place: how many letters are there already (version 5)
u16 random(u16 max)
{
    g_rnd = g_rnd * 25173 + 13849;      // (the high bits are the good ones)
    return ((g_rnd >> 4) & 0x0FFF | (u16)(g_rnd << 12)) % max;
}

int dice(s16 max)
{
    if (max > 0) {
        if (g_seq) {                    // (a small seed: 1, 2, 3 ..., for who tests a story)
            if (++g_count > (int)g_seq)
                g_count = 1;
            return (g_count - 1) % max + 1;
        }
        return random(max) + 1;
    }
    g_seq = g_count = 0;
    if (max < 0) {
        if (max > -1000)
            g_seq = -max;
        g_rnd = -max;
    } else
        g_rnd = (u16)jiffies() | 1;
    return 0;
}

int ends(int c)
{
    u16 at = h_ends;
    int k;
    if (!at || c < 129)
        return 0;
    while ((k = rb(at++)))
        if (k == c || k == 255)
            return 1;
    return 0;
}

void read_line()                        // sread, aread
{
    char b[130];
    u16 text = za[0], parse = zn > 1 ? za[1] : 0;
    int max = rb(text), have = 0, k, c, ticks = 0;
    if (max > 128)
        max = 128;
    if (g_ver < 5) {
        max--;
        status_line();
    } else {
        have = rb(text + 1);            // (left from a read that was broken off, and on the screen)
        if (have > max)
            have = max;
        for (k = 0; k < have; k++)
            b[k] = rb(text + 2 + k);
    }
    if (g_ver > 3 && zn > 3 && za[2] && za[3]) {
        ticks = za[2] * 5;
        g_troutine = za[3];
    }
    c = line_in(b, max, have, ticks);
    if (c == -2) {
        g_over = 1;
        return;
    }
    if (!c)
        b[0] = 0;
    k = strlen(b);
    if (g_log >= 0) {
        write(g_log, b, k);
        write(g_log, "\n", 1);
    }
    for (have = 0; have < k; have++) {
        int v = b[have];
        wb_(text + (g_ver < 5 ? 1 : 2) + have, v >= 'A' && v <= 'Z' ? v + 32 : v);
    }
    if (g_ver < 5)
        wb_(text + 1 + k, 0);
    else
        wb_(text + 1, k);
    if (parse)
        tokenise(text, parse, 0, 0);
    if (g_ver >= 5)
        store(c);
}

void read_key()
{
    int c, left, ticks = zn > 2 && za[1] && za[2] ? za[1] * 5 : 0;
    g_troutine = zn > 2 ? za[2] : 0;
    left = ticks;
    wflush();
    show_top();
    o_flush();
    used = 0;
    for (;;) {
        c = key_of(ticks ? left < 5 ? left : 5 : -1);
        if (c == -1) {
            left -= 5;
            if (left <= 0) {
                left = ticks;
                if (timer()) {
                    c = 0;
                    break;
                }
                show_top();
                o_flush();
            }
            continue;
        }
        if (c)
            break;
    }
    if (c == -2)
        g_over = 1;
    else
        store(c);
}

void stream(s16 k)
{
    int old;
    if (k == 1 || k == -1)
        s_screen = k > 0;
    else if (k == 3) {
        if (s_nmem == 16) {
            fatal("too many tables are written to");
            return;
        }
        s_table[s_nmem] = za[1];
        s_count[s_nmem++] = 0;
    } else if (k == -3) {
        if (s_nmem) {
            s_nmem--;
            ww(s_table[s_nmem], s_count[s_nmem]);
        }
    } else if (k == 2 || k == -2) {     // the transcript: a file beside the kept games
        if (k > 0 && g_log < 0) {
            g_log = open("story.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
        } else if (k < 0 && g_log >= 0) {
            close(g_log);
            g_log = -1;
        }
        old = rw(16);
        ww(16, g_log >= 0 ? old | 1 : old & 0xFFFE);
    }
}

void copy_table(u16 from, u16 to, s16 size)
{
    u16 k, m = size < 0 ? -size : size;
    if (!to)
        for (k = 0; k < m; k++)
            wb_(from + k, 0);
    else if (size > 0 && from < to)
        for (k = m; k > 0; k--)
            wb_(to + k - 1, rb(from + k - 1));
    else
        for (k = 0; k < m; k++)
            wb_(to + k, rb(from + k));
}

void file_op(int out)                   // save and restore: with a table, a piece of memory goes to a file of its own
{
    int k = 0, fd, c;
    char nm[20], t[2];
    u16 i;
    if (g_ver >= 5 && zn >= 2 && zop >= 256) {
        nm[0] = 0;
        c = zn > 2 && za[2] ? rb(za[2]) : 0;
        for (k = 0; k < c && k < 12; k++)
            nm[k] = rb(za[2] + 1 + k);
        nm[k] = 0;
        fd = open(nm[0] ? nm : "story.aux", out ? O_WRONLY | O_CREAT | O_TRUNC : O_RDONLY, 0644);
        for (i = 0; fd >= 0 && i < za[1]; i++) {
            t[0] = out ? rb(za[0] + i) : 0;
            if ((out ? write(fd, t, 1) : read(fd, t, 1)) != 1)
                break;
            if (!out)
                wb_(za[0] + i, t[0]);
        }
        if (fd >= 0)
            close(fd);
        store(out ? fd >= 0 && i == za[1] : fd >= 0 ? i : 0);
        return;
    }
    if (ask_name(out ? "Save in" : "Restore from")) {
        k = out ? keep_game(v_name) : take_up(v_name);
        if (!out && k > 0) {            // (it goes on where that game was kept, which gives 2 now)
            clear();
            k = 2;
        }
    }
    if (k < 0)
        return;
    if (g_ver < 4)
        branch(k);
    else
        store(k);
}

void undo_name()
{
    strcpy(v_undo, "/tmp/.zu");
    itoa(getpid(), v_undo + 8);
}

void odd_ones()                         // the instructions that come seldom
{
    int k, c;
    u16 x, y;
    if (zop == 183) {                    // restart
        wflush();
        k = rb(17) & 3;
        dynamic_load();
        begin();
        wb_(17, rb(17) & 0xFC | k);
        s_nmem = 0;
        s_screen = 1;
    } else if (zop == 181 || zop == 256)
        file_op(1);
    else if (zop == 182 || zop == 257)
        file_op(0);
    else if (zop == 265) {               // save_undo
        undo_name();
        store(keep_game(v_undo));
    } else if (zop == 266) {             // restore_undo
        k = v_undo[0] ? take_up(v_undo) : 0;
        if (k >= 0)
            store(k ? 2 : 0);
    } else if (zop == 189) {             // verify
        long size = (long)(u16)rw(0x1A) * (g_ver < 4 ? 2 : g_ver < 6 ? 4 : 8);
        u16 sum = 0;
        for (x = 0; x < g_nblk && size > 0; x++) {
            char *p = x < g_ndyn ? v_old(x) : blk(x);
#ifdef CORE
            if (x && size >= ((long)x + 1) << 8) {
                sum += desk_call((int)zcore_code + 56, p);
                continue;
            }
#endif
            for (k = x ? 0 : 64; k < 256 && ((long)x << 8) + k < size; k++)
                sum += p[k] & 255;
        }
        branch(sum == (u16)rw(0x1C));
    } else if (zop == 188)
        status_line();
    else if (zop == 234)
        split(za[0]);
    else if (zop == 235) {               // set_window
        wflush();
        if (win && !za[0] && style && !plain)
            o_text("\x1b[7m");
        win = za[0] == 1;
        if (win)
            cy = g_ver == 3, cx = 0;
    } else if (zop == 237)
        erase((s16)za[0]);
    else if (zop == 238) {               // erase_line
        if (win && za[0] == 1 && !plain && cy < top)
            for (k = cx; k < cols; k++) {
                ub[cy * cols + k] = ' ';
                ud[cy] = 1;
            }
    } else if (zop == 239) {             // set_cursor
        if (win) {
            cy = (s16)za[0] - 1;
            cx = (s16)za[1] - 1;
            if (cy >= top && (s16)za[0] > 0 && !plain)
                split(za[0]);            // (some stories write under their window, as all interpreters let them)
        }
    } else if (zop == 240) {             // get_cursor
        ww(za[0], win ? cy + 1 : lr + 1);
        ww(za[0] + 2, win ? cx + 1 : lc + wc + 1);
    } else if (zop == 241)
        set_style(za[0] & 1);
    else if (zop == 242) {
        wflush();
        g_buf = za[0];
    } else if (zop == 243)
        stream(za[0]);
    else if (zop == 245) {               // sound_effect: 1 and 2 are beeps
        if (zn && za[0] < 3 && !plain)
            o_text("\x07");
    } else if (zop == 246)
        read_key();
    else if (zop == 247) {               // scan_table
        int form = zn > 3 ? za[3] : 0x82;
        y = 0;
        for (x = 0; x < za[2] && !y; x++) {
            u16 at = za[1] + x * (form & 127);
            if (form & 128 ? (u16)rw(at) == za[0] : rb(at) == za[0])
                y = at;
        }
        store(y);
        branch(y != 0);
    } else if (zop == 251)
        tokenise(za[0], za[1], zn > 2 ? za[2] : 0, zn > 3 ? za[3] : 0);
    else if (zop == 252) {               // encode_text
        char s[12], z[6];
        for (k = 0; k < za[1] && k < 12; k++)
            s[k] = rb(za[0] + za[2] + k);
        encode(s, k, z);
        for (k = 0; k < 6; k++)
            wb_(za[3] + k, z[k]);
    } else if (zop == 253)
        copy_table(za[0], za[1], za[2]);
    else if (zop == 254) {               // print_table
        int x0 = win ? cx : 0, w = za[1], h = zn > 2 ? za[2] : 1, skip = zn > 3 ? za[3] : 0;
        for (k = 0; k < h; k++) {
            if (k)
                if (win) {
                    cy++;
                    cx = x0;
                } else
                    outc(13);
            for (c = 0; c < w; c++)
                outc(rb(za[0] + k * (w + skip) + c));
        }
    } else if (zop == 260)               // set_font: letters of one width, which it has already
        store(za[0] == 1 || za[0] == 4 ? 4 : 0);
    else if (zop == 267)
        out_unicode(za[0]);
    else if (zop == 268)
        store(za[0] >= 32 && za[0] < 127 ? 3 : za[0] >= 0x391 && za[0] <= 0x3CE ? 1 : 0);
    else if (zop != 27 && zop != 244 && zop != 269 && zop != 180)   // (colours, where the keys come from: nothing to do)
        fatal("an instruction that is none");
}

int divide(s16 x, s16 y, int rest)
{
    u16 p = x < 0 ? -x : x, q = y < 0 ? -y : y;
    if (!q) {
        fatal("a division by 0");
        return 0;
    }
    if (rest)
        return x < 0 ? -(int)(p % q) : p % q;
    return (x < 0) != (y < 0) ? -(int)(p / q) : p / q;
}

void with_two()                         // the instructions 0 to 31
{
    int k;
    u16 x = za[0], y = za[1], d;
    if (zop == 1) {                      // je
        for (k = 1; k < zn && za[k] != x; k++)
            ;
        branch(k < zn);
    } else if (zop == 2)
        branch((s16)x < (s16)y);
    else if (zop == 3)
        branch((s16)x > (s16)y);
    else if (zop == 4 || zop == 5) {      // dec_chk, inc_chk
        k = (s16)(peekv(x) + (zop == 4 ? -1 : 1));
        pokev(x, k);
        branch(zop == 4 ? k < (s16)y : k > (s16)y);
    } else if (zop == 6)
        branch(kin(x, 0) == y);
    else if (zop == 7)
        branch((x & y) == y);
    else if (zop == 8)
        store(x | y);
    else if (zop == 9)
        store(x & y);
    else if (zop == 10)
        branch(attr(x, y, 0));
    else if (zop == 11)
        attr(x, y, 1);
    else if (zop == 12)
        attr(x, y, 2);
    else if (zop == 13)
        pokev(x, y);
    else if (zop == 14)
        put_into(x, y);
    else if (zop == 15)
        store(rw(x + y * 2));
    else if (zop == 16)
        store(rb(x + y));
    else if (zop == 17) {                // get_prop
        d = find_prop(x, y);
        store(!d ? rw(h_obj + (y - 1) * 2) : p_len == 1 ? rb(d) : rw(d));
    } else if (zop == 18)
        store(find_prop(x, y));
    else if (zop == 19) {                // get_next_prop
        if (!x)
            d = 0;
        else if (!y)
            d = first_prop(x);
        else {
            d = find_prop(x, y);
            if (d)
                d += p_len;
        }
        p_num = 0;
        if (d)
            prop_at(d);
        store(p_num);
    } else if (zop == 20)
        store(x + y);
    else if (zop == 21)
        store(x - y);
    else if (zop == 22)
        store((s16)x * (s16)y);
    else if (zop == 23 || zop == 24)
        store(divide(x, y, zop == 24));
    else if (zop == 25)
        call(nb(), 0);
    else if (zop == 26)
        call(0, FR_VOID);
    else if (zop == 28) {                // throw
        u16 *f = zfp;
        while (f > stk + 4 && (char *)f - (char *)stk != y)
            f = (u16 *)((char *)stk + f[-1]);   // (a frame that is there)
        zfp = f;
        ret(x);
    } else
        odd_ones();
}

void with_one()                         // 128 to 143
{
    u16 x = za[0], y, b;
    int k;
    if (zop == 128)
        branch(!x);
    else if (zop == 129 || zop == 130) {
        y = kin(x, zop == 129 ? 1 : 2);
        store(y);
        branch(y != 0);
    } else if (zop == 131)
        store(kin(x, 0));
    else if (zop == 132)
        store(prop_len(x));
    else if (zop == 133)
        pokev(x, peekv(x) + 1);
    else if (zop == 134)
        pokev(x, peekv(x) - 1);
    else if (zop == 135)
        ztext(x >> 8, x & 255, 0);
    else if (zop == 136)
        call(nb(), 0);
    else if (zop == 137)
        take_out(x);
    else if (zop == 138)
        name_of(x);
    else if (zop == 139)
        ret(x);
    else if (zop == 140)
        jump((s16)x - 2);
    else if (zop == 141) {
        unpack(x, 1, &b, &k);
        ztext(b, k, 0);
    } else if (zop == 142)
        store(peekv(x));
    else if (g_ver < 5)
        store(~x);
    else
        call(0, FR_VOID);
}

void with_none()                        // 176 to 191
{
    if (zop == 176)
        ret(1);
    else if (zop == 177)
        ret(0);
    else if (zop == 178)
        ztext_here();
    else if (zop == 179) {
        ztext_here();
        outc(13);
        ret(1);
    } else if (zop == 184)
        ret(getv(0));
    else if (zop == 185) {
        if (g_ver < 5)
            getv(0);
        else
            store((char *)zfp - (char *)stk);    // catch
    } else if (zop == 186)
        g_over = 1;
    else if (zop == 187)
        outc(13);
    else if (zop == 191)
        branch(1);
    else
        odd_ones();
}

void with_list()                        // 224 to 255, and the extended ones
{
    u16 x = za[0], d;
    if (zop == 224 || zop == 236)
        call(nb(), 0);
    else if (zop == 249 || zop == 250)
        call(0, FR_VOID);
    else if (zop == 225)
        ww(x + za[1] * 2, za[2]);
    else if (zop == 226)
        wb_(x + za[1], za[2]);
    else if (zop == 227) {               // put_prop
        d = find_prop(x, za[1]);
        if (!d)
            fatal("a property that is not there");
        else if (p_len == 1)
            wb_(d, za[2]);
        else
            ww(d, za[2]);
    } else if (zop == 228)
        read_line();
    else if (zop == 229)
        outc(x);
    else if (zop == 230)
        out_num(x);
    else if (zop == 231)
        store(dice(x));
    else if (zop == 232)
        setv(0, x);
    else if (zop == 233)
        pokev(x, getv(0));
    else if (zop == 248)
        store(~x);
    else if (zop == 255)
        branch(x <= (zfp[-2] >> 4 & 7));
    else if (zop == 258)                 // log_shift, art_shift
        store((s16)za[1] < 0 ? x >> -(s16)za[1] : x << za[1]);
    else if (zop == 259)
        store((s16)za[1] < 0 ? (s16)x >> -(s16)za[1] : x << za[1]);
    else
        odd_ones();
}

void run()                              // until the story has ended, or now_call's routine
{
    while (!g_over && !g_stop) {
#ifdef CORE
        desk_call((int)zcore_code + 50);        // the common ones, until one comes that is not
        while (ZS->req_ == 1) {         // (a block is not there)
            fault(ZS->blk_);
            if (g_over)
                return;
            desk_call((int)zcore_code + 53);
        }
        if (ZS->req_ == 4)
            decode(zop);
        else if (ZS->req_) {
            fatal(ZS->req_ == 2 ? "its stack is full, or empty" : ZS->req_ == 3 ? "it writes where it may not" : "it goes where there is nothing");
            return;
        }
#else
        decode(nb());
#endif
        if (zop < 32)
            with_two();
        else if (zop < 144)
            with_one();
        else if (zop < 192)
            with_none();
        else
            with_list();
    }
}
