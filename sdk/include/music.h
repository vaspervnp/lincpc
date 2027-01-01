/* LinCPC SDK - music.h: songs for the CPC's AY chip, three channels, played while the program goes on
   (plan item 201). Music, the desktop's tracker (deskmusic), makes them; play plays them.

       #include <music.h>
       #include "tune.h"                       // Music's File, For C++: const char tune[] = {...}

       mus_open(tune);                         // 0, or -1: it is no song
       mus_start(0, 0);                        // from its first position, its first row
       for (;;) {                              // the game's loop
           gfx_wait();
           mus_poll();                         // what is due soon goes to the chip's queues
           if (hit) mus_effect(2, bang, 1);    // an effect on channel C; the tune goes on under it
       }
       mus_stop();

   mus_poll sends notes a second ahead and comes back at once when there is nothing to send. Call it
   every frame, or at least as often as mus_idle says. When the program is late the notes whose time
   has gone are left out, so the three voices stay together.

   A song (a file .mus, or its bytes in the program):

       0    "LMU1"
       4    the tempo: frames (50ths of a second) to a row, 1-31
       5    how many positions it has, 1-64
       6    the position it goes on from after the last one; 255: it ends there
       7    how many patterns
       8    its name, 24 bytes, zeroes after it
       32   15 instruments, 16 bytes each (MI_...)
       272  the pattern of each position, a byte each
       then the patterns, 32 rows of three cells, a cell a voice, two bytes: the note (0: what sounds
            goes on; 1-96: C1 to B8, 46 is the A of 440 Hz; 255: silence), and the instrument in the
            low four bits (0: the one before), the volume in the high four (0: the instrument's).
            A cell with no note and a volume changes how loud the note is that sounds.

   An instrument: eight letters, then its volume 1-15; the attack, 0-7: the steps of two frames in
   which it gets loud; the fade: a step quieter every so many frames (0: it stays); the noise, 1-31
   (+128: noise alone, no tone); for how many frames the noise is there (0: all of the note); the
   slide, added to the period every frame (signed: 128-255 are -128 to -1, a tone that rises); the
   arpeggio, the half tones of its second and third step in four bits each (0x47: a major chord); in
   the last byte the frames of a step of it in the low four bits, and the vibrato, 0-15, in the high
   (an arpeggio or a slide is without it).
   Not in the programs of cc. */
#ifndef MUSIC_H
#define MUSIC_H
#include <string.h>
#include <unistd.h>
#include <snd.h>

enum { MUS_ROWS = 32, MUS_PAT = MUS_ROWS * 6, MUS_INS = 32, MUS_ORD = 272, MUS_OFF = 255 };
enum { MI_VOL = 8, MI_ATTACK, MI_FADE, MI_NOISE, MI_HIT, MI_SLIDE, MI_ARP, MI_ETC, MI_SIZE };

struct MusVoice {
    int on;                             /* 1: it is in the song; 2: a note alone (mus_note); 0: silent */
    int pos, row;                       /* the cell that comes next */
    int due;                            /* the time (jiffies) at which what it was sent ends */
    int left, age;                      /* of its note: the frames still to be sent, those that were */
    int note, vol;                      /* 0: a rest */
    const char *ins;
    int over;                           /* an effect has the channel until then */
    int late;                           /* its queue ran dry: it is to begin anew at the right moment */
};

struct MusVoice mus_v[3];
const char *mus_ins, *mus_ord, *mus_pat;        /* the song's instruments, its order, its patterns */
int mus_tempo, mus_npos, mus_loop;
int mus_ahead = 50;                     /* so many frames ahead the notes are sent */
int mus_wpos, mus_wrow, mus_wt;         /* what is heard (mus_where): the position, the row, since when */
int mus_per[12] = {1911, 1804, 1703, 1607, 1517, 1432, 1351, 1276, 1204, 1136, 1073, 1012};    /* C1 to B1 */

int mus_open(const char *song)          /* 0, or -1: these bytes are no song */
{
    if (memcmp(song, "LMU1", 4) || !song[4] || !song[5] || song[5] > 64)
        return -1;
    mus_tempo = song[4];
    mus_npos = song[5];
    mus_loop = song[6];
    mus_ins = song + MUS_INS;
    mus_ord = song + MUS_ORD;
    mus_pat = mus_ord + mus_npos;
    return 0;
}

/* a voice's next cells: from the one it is at up to the next that says something, or some seconds of
   them. 0: the song has ended */
int mus_cells(struct MusVoice *v, int ch)
{
    int rows = 0;
    const char *c = mus_pat + mus_ord[v->pos] * MUS_PAT + v->row * 6 + ch * 2;
    for (;;) {
        if (v->row == MUS_ROWS) {
            if (v->pos + 1 < mus_npos)
                v->pos++;
            else if (mus_loop < mus_npos)
                v->pos = mus_loop;
            else
                break;
            v->row = 0;
            c = mus_pat + mus_ord[v->pos] * MUS_PAT + ch * 2;
        }
        if (c[0] || c[1]) {
            if (rows)
                break;
            if (c[1] & 15)
                v->ins = mus_ins + ((c[1] & 15) - 1) * MI_SIZE;
            if (c[0]) {
                v->note = c[0] == MUS_OFF ? 0 : c[0];
                v->vol = v->ins[MI_VOL];
                v->age = 0;
            }
            if (c[1] >> 4)
                v->vol = c[1] >> 4;
        }
        v->row++;
        rows++;
        c += 6;
        if (rows * mus_tempo > 200)
            break;
    }
    v->left = rows * mus_tempo;
    return rows;
}

/* The next piece of a voice's note, as the system takes it (snd.h): what the instrument does in the
   frames from v->age on, until something in it changes. Its frames; mus_half: the note it has */
int mus_half;

int mus_piece(struct MusVoice *v, char *n)
{
    const char *i = v->ins;
    int age = v->age, len = v->left, vol = v->vol, note = v->note, k, m, cut, per = 0, slide = 0;
    n[0] = n[1] = n[2] = n[3] = n[5] = 0;
    mus_half = 0;
    if (note) {
        m = i[MI_ATTACK] * 2;           /* how loud: rising, then falling */
        k = age - m;
        if (k < 0) {
            vol = vol * ((age >> 1) + 1) / (i[MI_ATTACK] + 1);
            if (!vol) vol = 1;
            cut = 2 - (age & 1);
            if (cut < len) len = cut;
        } else if (i[MI_FADE]) {
            vol -= k / i[MI_FADE];
            n[3] = (i[MI_FADE] < 15 ? i[MI_FADE] : 15) << 4;
        }
        m = i[MI_NOISE];
        if (m & 31 && (!i[MI_HIT] || age < i[MI_HIT])) {
            n[2] = m & 31;
            cut = i[MI_HIT] - age;
            if (i[MI_HIT] && cut < len) len = cut;
        } else if (m & 128)
            vol = 0;                    /* (noise alone, and it is over) */
        if (vol <= 0)
            note = 0;
    }
    if (!note) {                        /* silence: the rest of it in one piece */
        n[2] = n[3] = 0;
        n[4] = v->left;
        return v->left;
    }
    n[3] |= vol;
    if (!(m & 128)) {
        m = i[MI_ETC] & 15;
        k = i[MI_ETC] >> 4;
        if (i[MI_ARP]) {
            if (!m) m = 1;
            cut = age / m % (i[MI_ARP] & 15 ? 3 : 2);
            note += cut == 1 ? i[MI_ARP] >> 4 : cut == 2 ? i[MI_ARP] & 15 : 0;
            cut = m - age % m;
            if (cut < len) len = cut;
        } else if (k && !i[MI_SLIDE]) {  /* the period up and down and back, three frames each quarter */
            m = age % 12;
            slide = m < 3 || m >= 9 ? k : -k;
            per = k * (m < 3 ? m : m < 9 ? 6 - m : m - 12);
            cut = 3 - m % 3;
            if (cut < len) len = cut;
        }
        while (note > 96)
            note -= 12;
        mus_half = note;
        per += mus_per[(note - 1) % 12] >> ((note - 1) / 12);
        if (i[MI_SLIDE]) {
            slide = (i[MI_SLIDE] ^ 128) - 128;
            m = 4095 / (slide < 0 ? -slide : slide) + 1;        /* (further it is at its end anyway) */
            per += slide * (age < m ? age : m);
        }
        if (per < 1) per = 1;
        if (per > 4095) per = 4095;
        n[0] = per;
        n[1] = per >> 8;
        n[5] = slide;
    }
    n[4] = len;
    return len;
}

int mus_where(void)                     /* what is heard now: the position * 256 + the row (call it often) */
{
    int t = (int)jiffies();
    while (t - mus_wt >= mus_tempo) {
        mus_wt += mus_tempo;
        if (++mus_wrow == MUS_ROWS) {
            mus_wrow = 0;
            if (++mus_wpos >= mus_npos)
                mus_wpos = mus_loop < mus_npos ? mus_loop : mus_npos - 1;
        }
    }
    return mus_wpos << 8 | mus_wrow;
}

int mus_poll(void)                      /* sends what is due soon: 1 while something plays, 0: it has ended */
{
    char n[6];
    int t, more = 7, playing = 0;
    mus_where();
    while (more)                        /* (a piece a voice, in turn: they begin together) */
    for (int ch = 0; ch < 3; ch++)
        if (more >> ch & 1) {
            struct MusVoice *v = &mus_v[ch];
            t = (int)jiffies();
            if (v->on && !v->left && (v->on == 2 || !mus_cells(v, ch)))
                v->on = 0;
            if (!v->on || v->due - t >= mus_ahead) {
                more &= ~(1 << ch);
                continue;
            }
            int len = mus_piece(v, n);  /* (the time is read after that, which takes milliseconds: a tick in */
            t = (int)jiffies();         /* them, and the note began a frame late, unnoticed, to the song's end) */
            int skip = t + 1 - v->due;  /* (what is queued now begins at t + 1) */
            if (v->late || skip > 0)
                skip += 4;
            if (v->over - v->due > skip)
                skip = v->over - v->due;
            if (skip > 0) {             /* its time has gone, or an effect has the channel */
                if (skip < len)
                    len = skip;
                if (v->over - v->due <= 0)
                    v->late = 1;
            } else if (v->late) {       /* a rest first, up to where it is: to the frame, as mus_align */
                char r[6];
                do {
                    snd_stop(1 << ch);
                    t = (int)jiffies();
                    snd_note(r, 0, 0, 0, 0, v->due - t - 1, 0);
                    if (v->due - t < 2)
                        break;
                    snd_play(ch, r, 1);
                } while ((int)jiffies() != t);
                if (v->due - t >= 2)
                    v->late = 0;
                continue;
            } else if (snd_play(ch, n, 1) < 1) {
                more &= ~(1 << ch);     /* (the queue is full: at the next call) */
                continue;
            }
            v->due += len;
            v->left -= len;
            v->age += len;
        }
    for (int ch = 0; ch < 3; ch++)
        if (mus_v[ch].on || mus_v[ch].due - t > 0)
            playing = 1;
    return playing;
}

/* All three voices from now on, together: a silence of eight frames in each (what comes after it is
   there in time), and once more when a tick came between the three. The second voice is a frame behind
   the others from here to the end: when the notes of all three end at the same moment the system is
   silent a frame too soon, and that would be heard at every beat */
void mus_align(void)
{
    char n[6];
    int t;
    do {
        snd_stop(7);
        t = (int)jiffies();
        for (int ch = 0; ch < 3; ch++) {
            snd_note(n, 0, 0, 0, 0, ch == 1 ? 9 : 8, 0);
            snd_play(ch, n, 1);
        }
    } while ((int)jiffies() != t);
    for (int ch = 0; ch < 3; ch++) {
        struct MusVoice *v = &mus_v[ch];
        v->on = v->left = v->age = v->note = v->late = 0;
        v->due = v->over = t + (ch == 1 ? 10 : 9);
        v->ins = mus_ins;
    }
}

void mus_start(int pos, int row)        /* the song from there */
{
    mus_align();
    for (int ch = 0; ch < 3; ch++) {
        mus_v[ch].on = 1;
        mus_v[ch].pos = pos;
        mus_v[ch].row = row;
    }
    mus_wpos = pos;
    mus_wrow = row;
    mus_wt = mus_v[0].due;
    mus_poll();
}

void mus_stop(void)                     /* silence */
{
    for (int ch = 0; ch < 3; ch++)
        mus_v[ch].on = 0;
    snd_stop(7);
}

int mus_idle(void)                      /* so many frames until mus_poll has something to do, about */
{
    int t = (int)jiffies(), least = 50;
    for (int ch = 0; ch < 3; ch++)
        if (mus_v[ch].on && mus_v[ch].due - t < least)
            least = mus_v[ch].due - t;
    least >>= 1;
    return least < 1 ? 1 : least;
}

/* a note alone, now, and nothing else: note 1-96, instrument 1-15, volume (0: the instrument's) */
void mus_note(int ch, int note, int ins, int vol, int frames)
{
    struct MusVoice *v = &mus_v[ch];
    char n[6];
    mus_stop();
    snd_note(n, 0, 0, 0, 0, frames, 0);         /* (a rest beside it: see mus_align) */
    snd_play(ch ? 0 : 1, n, 1);
    v->ins = mus_ins + (ins - 1) * MI_SIZE;
    v->note = note;
    v->vol = vol ? vol : v->ins[MI_VOL];
    v->age = 0;
    v->left = frames;
    v->on = 2;
    v->due = v->over = (int)jiffies() + 1;
    mus_poll();
}

/* Notes of snd.h, 8 at most, on a channel of the song's, at once. The voice goes back to the last
   note of what is heard now: what it had sent ahead is gone with the queue, and what is left of that
   note after the effect sounds again */
void mus_effect(int ch, const char *notes, int count)
{
    struct MusVoice *v = &mus_v[ch];
    int len = 1, back = 0, t;
    for (int k = 0; k < count; k++)
        len += notes[k * 6 + 4];
    mus_where();
    do {
        snd_stop(1 << ch);
        t = (int)jiffies();
        snd_play(ch, notes, count);
    } while ((int)jiffies() != t);
    v->over = t + len;
    v->late = 0;
    if (v->on == 1) {
        const char *c = mus_pat + mus_ord[mus_wpos] * MUS_PAT + mus_wrow * 6 + ch * 2;
        while (!c[0] && back < mus_wrow) {
            back++;
            c -= 6;
        }
        v->pos = mus_wpos;
        v->row = mus_wrow - back;
        v->due = mus_wt - back * mus_tempo + (ch == 1);
        v->left = v->note = 0;
    } else
        v->on = 0;
}

#endif
