// io.cpp - cin and cout (LinCPC only: the driver types the input)
// input: 21
// input: Amstrad
// expect: 42 Amstrad!
// expect: rc=0
#include <iostream>
using namespace std;

int main()
{
    int n;
    char name[20];
    cout << "number? ";
    cin >> n;
    cout << "name? ";
    cin >> name;
    cout << n * 2 << " " << name << "!" << endl;
    return 0;
}
