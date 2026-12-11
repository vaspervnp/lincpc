// float: printing, conversions, comparisons, the functions
// input: 2.5
// input: -70000
#include <iostream>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
using namespace std;
#ifdef __LINCPC__
#define i32 long
#else
#define i32 int
#endif

float half(float x) { return x / 2; }
float area(float w, int h) { return w * h; }

int main()
{
    float a = 3.5f, b = -1.25f, t = 1.0f / 3.0f;
    int n = 7;
    i32 big = 1000000000;
    cout << a + b << " " << a * b << " " << a / b << " " << -a << " " << half(5) << endl;
    cout << 0.1f << " " << t << " " << 2 * t << " " << 123456.789f << " " << 9.999999f << endl;
    cout << 100000.0f << " " << 1000000.0f << " " << 1e10f << " " << 16777216.0f << endl;
    cout << 0.0001f << " " << 0.00001f << " " << 1.5e-7f << " " << 123.456f << " " << 0.0f << endl;
    cout << (int)3.99f << " " << (int)-3.99f << " " << (float)n / 2 << " " << n / 2 << " " << n * 0.5f << endl;
    cout << (i32)1e9f << " " << (float)big << " " << (i32)(a * 100000) << " " << area(2.5f, 4) << endl;
    cout << (a > b) << (a < b) << (b < 0) << (a == 3.5f) << (a != b) << (b >= -1.25f) << (n > a) << (t <= 0.3f) << endl;
    printf("%f %.2f %.0f %.0f %.3f %f\n", 3.14159f, 3.14159f, 2.5f, 3.5f, -0.0625f, 123456.789f);
    printf("%d %s %ld %u %c %.1f\n", n, "mixed", big, 40000u, 'x', a);
    cout << atof("3.25") << " " << atof("-1e3") << " " << atof("0.001") << " " << atof("12345678") << endl;
    cout << sqrt(2.0f) << " " << sqrt(16.0f) << " " << sqrt(1e-6f) << " " << sqrt(0.0f) << endl;
    cout << floor(2.5f) << " " << floor(-2.5f) << " " << floor(-3.0f) << " " << fabs(b) << " " << fabs(a) << endl;
    float sum = 0;
    for (int i = 1; i <= 10; i++)
        sum += 1.0f / i;
    a *= 2;
    b -= 0.75f;
    a++;
    cout << sum << " " << a << " " << b << " " << (sum > 2.9f ? 1 : 0) << " " << !t << endl;
    float typed;
    i32 whole;
    cin >> typed;
    cin >> whole;
    cout << typed * 2 << " " << whole / 7 << endl;
    return 0;
}
