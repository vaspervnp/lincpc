// pt3.h - ProTracker 3 modules (.pt3), the Spectrum's, played: fourteen registers for each 50th of a second (playay.cpp,
// plan item 238)
//
// A module has patterns, a stream of bytes for each of three channels; samples, which say for each 50th how loud, tone or noise
// or not, and how far from the note; ornaments, the half tones added to the note; and a table of the envelope's use. The numbers
// are the Spectrum's, whose chip runs at 1.7734 MHz: p3_frame gives them so, and chip.asm makes them the Amstrad's.
#ifndef PLAY_PT3_H
#define PLAY_PT3_H
#include <string.h>

struct P3Chan {
    unsigned at;                        // its place in the pattern
    int note, volume, enabled, env;     // env: the envelope is on where the sample allows it
    unsigned sample, ornament;          // where they begin: loop, length, then their steps
    int psam, porn;                     // the steps they are at
    int skip, every;                    // rows until its next
    int amp, noise, envs;               // what the sample has added up so far
    int acc;                            // the same for the tone
    int slide, step, delay, count;      // the tone's slide: so far, each time, the time, until then
    int gliss, to, delta;               // 1: it goes on for ever; else to this note, so far away
    int onoff, on, off;                 // now and then silent
};
enum { P3_ROOM = 9800 };
struct P3Chan p3_c[3];
char g_mod[P3_ROOM];                    // the module (behind p3_byte, in the bank: everything here that touches it is in one part)
unsigned p3_size;
int p3_ver;                             // the 7 of 3.7
int p3_pos, p3_npos;                    // the position, of so many
int p3_delay, p3_wait;                  // ticks to a row, until the next
int p3_nbase, p3_addn, p3_adde;         // the noise's period, what the samples add to it and to the envelope's
unsigned p3_ebase;
int p3_eslide, p3_ecur, p3_estep, p3_edelay;
int p3_shape;                           // of an envelope that begins now, 255: none does

#ifdef __LINCPC__
struct P3Globals {                      // what pt3tick.asm is told of them
    int *notes;
    char *vol, *m;
    int addn, adde;
};
struct P3Globals p3_g;
int p3_core;
#pragma behind p3_byte p3t_code
#pragma behind p3_byte p3t_rel
#pragma behind p3_byte p3_notes
#pragma behind p3_byte p3_vol
#pragma behind p3_byte p3_first
#include "place.h"
#include "p3tb.h"
#endif
int p3_notes[96];
char p3_vol[256];                       // how loud: the channel's volume x 16 + the sample's

// The first octave of the four tables that a module can choose (at 63); those above are halves
const int p3_first[48] = {
    0xC22, 0xB73, 0xACF, 0xA33, 0x9A1, 0x917, 0x894, 0x819, 0x7A4, 0x737, 0x6CF, 0x66D,
    0xEF8, 0xE10, 0xD60, 0xC80, 0xBD8, 0xB28, 0xA88, 0x9F0, 0x960, 0x8E0, 0x858, 0x7E0,
    0xD3E, 0xC80, 0xBCC, 0xB22, 0xA82, 0x9EC, 0x95C, 0x8D6, 0x858, 0x7E0, 0x76E, 0x704,
    0xCDA, 0xC22, 0xB73, 0xACF, 0xA33, 0x9A1, 0x917, 0x894, 0x819, 0x7A4, 0x737, 0x6CF};

#ifdef __LINCPC__
#pragma behind p3_byte g_mod
#pragma part p3_byte
#endif
int p3_byte(unsigned at) { return at < p3_size ? g_mod[at] & 255 : 0; }
unsigned p3_word(unsigned at) { return (unsigned)p3_byte(at) | (unsigned)p3_byte(at + 1) << 8; }
int p3_signed(unsigned v) { return v & 0x8000 ? -(int)((v ^ 0xFFFF) & 0xFFFF) - 1 : (int)v; }

void p3_sample(struct P3Chan *c, int k) { c->sample = p3_word(0x69 + 2 * (k & 31)); }
void p3_ornament(struct P3Chan *c, int k) { c->ornament = p3_word(0xA9 + 2 * (k & 15)); c->porn = 0; }

int p3_position()                       // the patterns of the position: 0, or -1: they are not in the file
{
    int k = p3_byte(0xC9 + p3_pos);     // (the pattern's number x 3)
    unsigned t = p3_word(0x67) + 2 * k;
    for (int c = 0; c < 3; c++) {
        p3_c[c].at = p3_word(t + 2 * c);
        if (p3_c[c].at < 0xCA || p3_c[c].at >= p3_size)
            return -1;
    }
    return 0;
}

int p3_read(int fd)                     // the module's bytes: how many, -1: too many
{
    int n, k = 0;
    while (k < P3_ROOM && (n = read(fd, g_mod + k, P3_ROOM - k > 512 ? 512 : P3_ROOM - k)) > 0)
        k += n;
    return k == P3_ROOM ? -1 : k;
}

void p3_name(char *to, int at)          // its name, who made it: 32 letters each
{
    int n = 32;
    memcpy(to, g_mod + at, 32);
    while (n && (to[n - 1] & 255) <= ' ')
        n--;
    to[n] = 0;
}

int p3_open(unsigned size)              // 0, or -1: it is none
{
    int i, k;
    char *m = g_mod;
    p3_size = size;
    if (size < 0xD0 || (memcmp(m, "ProTracker 3.", 13) && memcmp(m, "Vortex Tracker II", 17)))
        return -1;
    p3_ver = m[13] >= '0' && m[13] <= '9' && m[0] == 'P' ? m[13] - '0' : 6;
    p3_delay = p3_byte(0x64);
    for (p3_npos = 0; p3_npos < 255 && p3_byte(0xC9 + p3_npos) != 255 && 0xC9u + p3_npos < size; p3_npos++)
        ;
    if (!p3_npos || !p3_delay)
        return -1;
    k = 12 * (p3_byte(0x63) & 3);
    for (i = 0; i < 12; i++)
        p3_notes[i] = p3_first[k + i];
    for (; i < 96; i++)
        p3_notes[i] = (p3_notes[i - 12] + (i > 35)) >> 1;
    for (i = 0; i < 256; i++)
        p3_vol[i] = ((i >> 4) * (i & 15) + 7) / 15;
    memset((char *)p3_c, 0, sizeof p3_c);
    for (i = 0; i < 3; i++) {
        struct P3Chan *c = &p3_c[i];
        c->volume = 15;
        c->skip = 1;
        c->every = 1;
        p3_sample(c, 1);
        p3_ornament(c, 0);
    }
#ifdef __LINCPC__
    p3_g.notes = p3_notes;
    p3_g.vol = p3_vol;
    p3_g.m = m;
    if (!p3_core)
        p3_core = placed((char *)p3t_code, p3t_rel, p3t_nrel);
#endif
    p3_pos = p3_nbase = p3_ebase = p3_eslide = p3_ecur = p3_round = 0;
    p3_wait = 1;
    return p3_position();
}

void p3_new(struct P3Chan *c)           // a note, or silence: all that was added up is gone
{
    c->psam = c->porn = c->amp = c->noise = c->envs = c->acc = c->count = c->slide = c->onoff = 0;
}

void p3_envelope(struct P3Chan *c, int shape)
{
    p3_shape = shape;
    p3_ebase = (unsigned)p3_byte(c->at + 1) << 8 | p3_byte(c->at + 2);
    c->at += 2;
    c->env = 1;
    c->porn = 0;
    p3_ecur = p3_eslide = 0;
}

void p3_row(struct P3Chan *c)           // its next row
{
    int was = c->note, slid = c->slide, v, n = 0, k;
    char fx[8];
    for (;; c->at++) {
        v = p3_byte(c->at);
        if (v >= 0xF0) {
            p3_ornament(c, v);
            p3_sample(c, p3_byte(++c->at) >> 1);
            c->env = 0;
        } else if (v > 0xD0)
            p3_sample(c, v - 0xD0);
        else if (v == 0xD0)
            break;
        else if (v > 0xC0)
            c->volume = v & 15;
        else if (v == 0xC0) {
            p3_new(c);
            c->enabled = 0;
            break;
        } else if (v > 0xB1)
            p3_envelope(c, v - 0xB1);
        else if (v == 0xB1)
            c->every = p3_byte(++c->at);
        else if (v == 0xB0) {
            c->env = 0;
            c->porn = 0;
        } else if (v >= 0x50) {
            c->note = v - 0x50;
            p3_new(c);
            c->enabled = 1;
            break;
        } else if (v >= 0x40)
            p3_ornament(c, v);
        else if (v >= 0x20)
            p3_nbase = v - 0x20;
        else if (v >= 0x10) {
            if (v > 0x10)
                p3_envelope(c, v & 15);
            else
                c->env = 0;
            p3_sample(c, p3_byte(++c->at) >> 1);
            c->porn = 0;
        } else if (v) {
            if (n < 8)
                fx[n++] = v;
        } else                          // (0: the pattern's end; it is not to be met here)
            break;
    }
    if (p3_byte(c->at))
        c->at++;
    while (n) {                         // what the row asks for besides: the numbers are behind it, the last one's first
        v = fx[--n];
        k = p3_byte(c->at);
        if (v == 1 || v == 2) {
            c->delay = c->count = k;
            c->onoff = 0;
            c->gliss = v == 1;
            c->at++;
            if (v == 1) {
                c->step = p3_signed(p3_word(c->at));
                if (!k && p3_ver >= 7)
                    c->count = 1;
            } else {
                c->at += 2;             // (how far it is: it is counted here)
                k = p3_signed(p3_word(c->at));
                if (k < 0)
                    k = -k;
                c->to = c->note;
                c->delta = p3_notes[c->to] - p3_notes[was];
                c->note = was;
                if (p3_ver >= 6)
                    c->slide = slid;
                c->step = c->delta < c->slide ? -k : k;
            }
            c->at += 2;
        } else if (v == 3) {
            c->psam = k;
            c->at++;
        } else if (v == 4) {
            c->porn = k;
            c->at++;
        } else if (v == 5) {
            c->on = c->onoff = k;
            c->off = p3_byte(c->at + 1);
            c->count = c->slide = 0;
            c->at += 2;
        } else if (v == 8) {
            p3_edelay = p3_ecur = k;
            p3_estep = p3_signed(p3_word(c->at + 1));
            c->at += 3;
        } else if (v == 9) {
            if (k)
                p3_delay = k;
            c->at++;
        }
    }
    c->skip = c->every;
}

#ifndef __LINCPC__                      // (there pt3tick.asm does it, the same way)
void p3_tick(struct P3Chan *c, char *r, int k)  // channel k: its part of the registers
{
    unsigned b;
    int b0, b1, t, j, mix = 0x09, a = 0;
    if (c->enabled) {
        b = c->sample + 2 + 4 * c->psam;
        b0 = p3_byte(b);
        b1 = p3_byte(b + 1);
        t = p3_signed(p3_word(b + 2)) + c->acc;
        if (b1 & 0x40)
            c->acc = t;
        j = p3_byte(c->ornament + 2 + c->porn);
        j = c->note + (j > 127 ? j - 256 : j);
        t += c->slide + p3_notes[j < 0 ? 0 : j > 95 ? 95 : j];
        r[2 * k] = t;
        r[2 * k + 1] = t >> 8 & 15;
        if (c->count > 0 && !--c->count) {
            c->slide += c->step;
            c->count = c->delay;
            if (!c->gliss && (c->step < 0 ? c->slide <= c->delta : c->slide >= c->delta)) {
                c->note = c->to;
                c->count = c->slide = 0;
            }
        }
        if (b0 & 0x80) {
            if (b0 & 0x40) {
                if (c->amp < 15)
                    c->amp++;
            } else if (c->amp > -15)
                c->amp--;
        }
        a = (b1 & 15) + c->amp;
        a = p3_vol[c->volume << 4 | (a < 0 ? 0 : a > 15 ? 15 : a)];
        if (!(b0 & 1) && c->env)
            a |= 16;
        if (b1 & 0x80) {                // no noise: these bits are the envelope's
            j = (b0 >> 1 & 15) - (b0 & 0x20 ? 16 : 0) + c->envs;
            if (b1 & 0x20)
                c->envs = j;
            p3_adde += j;
        } else {
            p3_addn = (b0 >> 1 & 31) + c->noise;
            if (b1 & 0x20)
                c->noise = p3_addn;
        }
        mix = (b1 >> 4 & 1) | (b1 >> 4 & 8);
        if (++c->psam >= p3_byte(c->sample + 1))
            c->psam = p3_byte(c->sample);
        if (++c->porn >= p3_byte(c->ornament + 1))
            c->porn = p3_byte(c->ornament);
    }
    r[8 + k] = a;
    r[7] |= mix << k;
    if (c->onoff > 0 && !--c->onoff) {
        c->enabled = !c->enabled;
        c->onoff = c->enabled ? c->on : c->off;
    }
}
#endif

int p3_frame(char *r)                   // the next 50th: its registers; -1: the module is damaged
{
    int k;
    unsigned e;
    p3_shape = 255;
    if (!--p3_wait) {
        for (k = 0; k < 3; k++) {
            struct P3Chan *c = &p3_c[k];
            if (--c->skip > 0)
                continue;
            if (!k && !p3_byte(c->at)) {
                if (++p3_pos == p3_npos) {
                    p3_pos = p3_byte(0x65 + 1);
                    if (p3_pos >= p3_npos)
                        p3_pos = 0;
                    p3_round++;
                }
                if (p3_position() < 0)
                    return -1;
                p3_nbase = 0;
            }
            p3_row(c);
        }
        p3_wait = p3_delay;
    }
    memset(r, 0, 14);
#ifdef __LINCPC__
    p3_g.adde = 0;
    desk_call(p3_core, (int)&p3_c[0], (int)r, 0, (int)&p3_g);
    desk_call(p3_core, (int)&p3_c[1], (int)r, 1, (int)&p3_g);
    desk_call(p3_core, (int)&p3_c[2], (int)r, 2, (int)&p3_g);
    p3_adde = p3_g.adde;
    p3_addn = p3_g.addn;
#else
    p3_adde = 0;
    for (k = 0; k < 3; k++)
        p3_tick(&p3_c[k], r, k);
#endif
    r[6] = (p3_nbase + p3_addn) & 31;
    e = p3_ebase + p3_adde + p3_eslide;
    r[11] = e;
    r[12] = e >> 8;
    r[13] = p3_shape;
    if (p3_ecur > 0 && !--p3_ecur) {
        p3_ecur = p3_edelay;
        p3_eslide += p3_estep;
    }
    return 0;
}
#endif
