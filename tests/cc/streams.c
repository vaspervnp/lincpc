/* the C++ extras: cout and cin, new and delete, bool, declarations anywhere */
// input: 42
// input: world
// expect: sum 30 x
// expect: -5 40000 text
// expect: number? 42
// expect: got 43
// expect: word? world
// expect: hello world!
// expect: 1 0 3
#include <iostream>
using namespace std;

bool odd(int n) { return n & 1; }

int main()
{
    int *v = new int[5];
    char *name = new char[20];
    unsigned big = 40000;
    for (int i = 0; i < 5; i++)
        v[i] = i * 3;
    int sum = 0;
    for (int i = 0; i < 5; i++)
        sum += v[i];
    cout << "sum " << sum << ' ' << 'x' << endl;
    cout << -5 << " " << big << " " << "text" << endl;
    int n;
    cout << "number? ";
    cin >> n;
    cout << "got " << n + 1 << endl;
    cout << "word? ";
    cin >> name;
    std::cout << "hello " << name << "!" << std::endl;
    bool yes = odd(7), no = odd(8);
    cout << yes << " " << no << " " << (true + 2) << endl;
    delete[] v;
    delete name;
    return 0;
}
