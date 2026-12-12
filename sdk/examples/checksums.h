// checksums.h - the C++ part of the library Checksums (Checksums.cs): sums over bytes, done in the
// 16 bits a Z80 is quick with. A C# int is 32 bits and four times the work.
#ifndef CHECKSUMS_H
#define CHECKSUMS_H

unsigned crc16(const char *data, int count, unsigned crc)       // CRC-16/XMODEM, when it starts at 0
{
    int i, k;
    for (i = 0; i < count; i++) {
        crc = crc ^ ((unsigned)(data[i] & 255) << 8);
        for (k = 0; k < 8; k++) {
            if (crc & 0x8000)
                crc = (crc << 1) ^ 0x1021;
            else
                crc = crc << 1;
        }
    }
    return crc;
}

unsigned sum16(const char *data, int count)                     // Fletcher's sum: two bytes that depend on the order
{
    unsigned a = 0, b = 0;
    int i;
    for (i = 0; i < count; i++) {
        a = (a + (data[i] & 255)) % 255;
        b = (b + a) % 255;
    }
    return (b << 8) | a;
}

#endif
