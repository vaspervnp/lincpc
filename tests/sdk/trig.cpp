// math.h: sin, cos, tan, atan, atan2, exp, log, log10, pow, ceil (plan item 217)
#include <iostream>
#include <stdio.h>
#include <math.h>
using namespace std;

float wave(float t) { return 100 * sin(t) * exp(-t / 10) + 0.5f; }

int main()
{
    int i;
    float x;
    for (i = -6; i <= 6; i += 2) {
        x = i * 0.7f;
        printf("%.1f: %.5f %.5f %.4f %.5f\n", x, sin(x), cos(x), tan(x), atan(x));
    }
    for (i = -3; i <= 3; i++) {
        x = i * 1.3f;
        printf("%.1f: %.4f %.5f %.5f %.4f\n", x, exp(x), log(fabs(x) + 0.1f), log10(x * x + 1), pow(1.5f, x));
    }
    printf("%.4f %.4f %.4f %.4f %.4f %.4f\n", atan2(1.0f, 2.0f), atan2(1.0f, -2.0f), atan2(-1.0f, -2.0f), atan2(-1.0f, 2.0f),
           atan2(3.0f, 0.0f), atan2(-3.0f, 0.0f));
    cout << pow(2.0f, 10.0f) << " " << pow(-2.0f, 5.0f) << " " << pow(10.0f, -3.0f) << " " << pow(0.0f, 0.0f) << " "
         << pow(0.0f, 2.0f) << " " << pow(9.0f, 0.5f) << " " << pow(-1.0f, 101.0f) << endl;
    cout << ceil(2.1f) << " " << ceil(-2.9f) << " " << ceil(3.0f) << " " << ceil(0.0f) << " " << floor(0.0f) << " " << floor(-0.1f) << endl;
    cout << exp(100.0f) << " " << exp(-200.0f) << " " << log(0.0f) << " " << exp(0.0f) << " " << log(1.0f) << " " << sin(0.0f) << endl;
    cout << sin(M_PI / 6) << " " << cos(2 * M_PI) << " " << log(M_E) << " " << sin(12345.0f) << " " << cos(-0.5f) << endl;
    for (i = 0; i < 6; i++)
        cout << (int)wave(i * 1.5f) << " ";
    // an expression with several of them at once, and one inside another
    cout << sin(1.0f) * sin(1.0f) + cos(1.0f) * cos(1.0f) << " " << exp(log(5.0f)) << " " << sqrt(pow(3.0f, 2.0f) + pow(4.0f, 2.0f)) << endl;
    return 0;
}
