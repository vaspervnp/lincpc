// crc.h - CRC-32, as zip has it, for zip.cpp and unzip.cpp (plan item 203)
//
// The table's 256 numbers of 32 bits lie as four tables of bytes, a page each: a shift of eight is then a
// move of bytes. The loop over the bytes is crc.asm's (150 us a byte in C++, 30 there).
#ifndef DESK_CRC_H
#define DESK_CRC_H
#include "crcb.h"
int desk_call(int address, int a, int b, int c, int d, int e);
char cr_mem[1024 + 255];                // the tables, from a whole page on
char cr_s[4];                           // the CRC so far, inverted, its low byte first
int cr_at;                              // where crc.asm's code is

void cr_begin()
{
    if (!cr_at) {
        cr_at = (int)crc_code;
        char *h = (char *)cr_at - 1;
        for (int i = 0; i < crc_nrel; i++) {
            h += crc_gap[i];
            *(unsigned *)h += cr_at;
        }
        char *t = (char *)((int)cr_mem + 255 & 0xFF00);
        for (int i = 0; i < 256; i++, t++) {
            unsigned long c = i;
            for (int k = 0; k < 8; k++)
                if (c & 1) {
                    c >>= 1;
                    c ^= 0xEDB88320;
                } else
                    c >>= 1;
            t[0] = c;
            t[256] = c >> 8;
            t[512] = c >> 16;
            t[768] = c >> 24;
        }
    }
    memset(cr_s, 255, 4);
}

void cr_add(const char *p, int n)
{
    desk_call(cr_at, (int)p, n, (int)cr_s, (int)cr_mem + 255 >> 8 & 255, 0);
}

void cr_end(char *to)                   // the CRC, four bytes
{
    to[0] = ~cr_s[0];
    to[1] = ~cr_s[1];
    to[2] = ~cr_s[2];
    to[3] = ~cr_s[3];
}
#endif
