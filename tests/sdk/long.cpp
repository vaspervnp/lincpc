// long: 32 bit numbers
#include <iostream>
#include <stdlib.h>
using namespace std;
#ifdef __LINCPC__
#define i32 long
#define u32 unsigned long
#else
#define i32 int
#define u32 unsigned int
#endif

i32 g = 100000;
i32 table[3] = {1, -70000, 2000000000};
u32 big = 3000000000;

i32 fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }
i32 mix(i32 a, int b, i32 c) { return a * b - c; }

int main()
{
    i32 a = 123456, b = -789, c;
    int i = 1000;
    cout << a + b << " " << a - b << " " << a * b << " " << a / b << " " << a % b << endl;
    cout << g * 3 << " " << g / 7 << " " << g % 7 << " " << -g << endl;
    cout << (a & 0xFF00) << " " << (a | 15) << " " << (a ^ b) << " " << ~a << endl;
    cout << (a << 4) << " " << (a >> 3) << " " << (b >> 2) << " " << (big >> 4) << endl;
    cout << (a > b) << (a < b) << (a == 123456) << (a != b) << (b <= -789) << (b >= 0) << endl;
    cout << (big > 2000000000) << " " << big / 3 << " " << big % 1000 << endl;
    c = i;
    c = c * i * 3;
    cout << c << " " << fact(10) << " " << fact(12) << " " << mix(70000, 3, 10) << endl;
    cout << table[0] + table[1] << " " << table[2] / 1000 << endl;
    for (c = 99998; c < 100002; c++)
        cout << c << " ";
    cout << endl;
    c = 65535;
    c++;
    cout << c << " " << c-- << " " << c << " " << --c << endl;
    c += 100000;
    c -= 7;
    c *= 3;
    c /= 5;
    cout << c << " " << (c ? 1 : 0) << " " << !c << endl;
    i = c % 1000;
    cout << i << " " << (int)(c >> 16) << " " << (i32)i * 1000 << endl;
    cout << atol("-1234567") + 1 << " " << labs(-70000) << endl;
    i32 *p = &table[1];
    *p += 5;
    p[1] = p[0] * 2;
    cout << table[1] << " " << table[2] << " " << sizeof(table) / sizeof(table[0]) << endl;
    cout << 100000 * 3 << " " << 1000000 / 7 << " " << (70000 > 69999) << endl;
    // comparisons where the upper words are as far apart as they can be and the lower ones borrow
    unsigned long lo = 0, hi = 0xFFFFFF00;
    i32 least = -2147483647 - 1, most = 2147483392;
    cout << (lo < hi) << (hi > lo) << (lo >= hi) << (1 < hi) << (hi <= lo) << " "
         << (least < most) << (most > least) << (least >= most) << (least == most) << endl;
    return 0;
}
