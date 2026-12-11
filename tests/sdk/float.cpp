// float: the four operations give the bits that IEEE 754 asks for
#include <iostream>
using namespace std;
#ifdef __LINCPC__
#define u32 unsigned long
#else
#define u32 unsigned int
#endif

float vals[10] = {0.0f, 1.0f, -2.5f, 3.14159f, 1e10f, 1.5e-7f, 123456.789f, 0.1f, -7e-10f, 16777216.0f};

u32 bitsof(float f) { return *(u32 *)&f; }

void show(float f)
{
    u32 b = bitsof(f);
    cout << (unsigned)(b >> 16) << ":" << (unsigned)(b & 0xFFFF) << " ";
}

int main()
{
    u32 s1 = 0, s2 = 0, s3 = 0, s4 = 0;
    for (int i = 0; i < 10; i++)
        for (int j = 0; j < 10; j++) {
            s1 = s1 * 31 + bitsof(vals[i] + vals[j]);
            s2 = s2 * 31 + bitsof(vals[i] - vals[j]);
            s3 = s3 * 31 + bitsof(vals[i] * vals[j]);
            if (j)
                s4 = s4 * 31 + bitsof(vals[i] / vals[j]);
        }
    cout << s1 << " " << s2 << " " << s3 << " " << s4 << endl;
    for (int i = 1; i < 10; i += 2) {
        show(vals[i] + vals[i - 1]);
        show(vals[i] - vals[9 - i]);
        show(vals[i] * vals[3]);
        show(vals[2] / vals[i]);
        cout << endl;
    }
    float x = 1.0f;
    for (int i = 0; i < 30; i++)
        x = x * 1.1f + 0.001f;
    show(x);
    x = 1.0f;
    for (int i = 0; i < 40; i++)
        x = x / 3.0f - 0.25f;
    show(x);
    show(16777216.0f + 1.0f);
    show(16777216.0f + 3.0f);
    show(1.0f / 3.0f);
    cout << endl;
    show((float)7);
    show((float)-32768);
    show((float)40000u);
    show((float)(u32)3000000000u);
    show(-0.0f);
    cout << endl;
    return 0;
}
