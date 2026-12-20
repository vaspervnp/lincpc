// products and quotients of every size of operand: the library's short paths for numbers under 256
// (libc.asm __mul, __div; plan item 132) against what g++ makes of the same source
#include <stdio.h>

int v[] = {0, 1, 2, 3, 7, 10, 16, 79, 80, 127, 128, 129, 150, 200, 254, 255, 256, 257, 300, 1000, 4095, 4096, 12345, 32767};

int main()
{
    unsigned m = 0, d = 0, r = 0;
    int sm = 0, sd = 0, sr = 0;
    for (int i = 0; i < 24; i++)
        for (int j = 0; j < 24; j++) {
            unsigned a = v[i], b = v[j];
            m = (m << 1 | m >> 15) & 0xFFFF;
            m ^= (a * b) & 0xFFFF;
            if (b) {
                d = ((d << 1 | d >> 15) & 0xFFFF) ^ (a / b);
                r = ((r << 1 | r >> 15) & 0xFFFF) ^ (a % b);
            }
            int x = v[i] - 300, y = v[j] - 130;
            sm += (x * y) & 0x7FF;
            if (y) {
                sd += x / y;
                sr += x % y;
            }
        }
    printf("%u %u %u %d %d %d\n", m, d, r, sm & 0x7FFF, sd & 0x7FFF, sr & 0x7FFF);   // (an int is 16 bits there)
    printf("%d %d %d %d %d %d\n", 200 / 150, 255 / 129, 255 % 129, 254 / 255, 80 * 7, 7 * 300);
    return 0;
}
