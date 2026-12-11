// references, overloaded functions and operators, structs by value
#include <iostream>
using namespace std;

struct Vec {
    int x, y;
    Vec() { x = 0; y = 0; }
    Vec(int a, int b) { x = a; y = b; }
    Vec operator+(const Vec &o) const { return Vec(x + o.x, y + o.y); }
    Vec operator-(const Vec &o) const { return Vec(x - o.x, y - o.y); }
    Vec operator*(int k) const { return Vec(x * k, y * k); }
    bool operator==(const Vec &o) const { return x == o.x && y == o.y; }
    Vec &operator+=(const Vec &o) { x += o.x; y += o.y; return *this; }
    int &operator[](int i) { return i ? y : x; }
    Vec operator-() const { return Vec(-x, -y); }
};

ostream &operator<<(ostream &os, const Vec &v)
{
    os << "(" << v.x << "," << v.y << ")";
    return os;
}

void swap(int &a, int &b) { int t = a; a = b; b = t; }
void swap(Vec &a, Vec &b) { Vec t = a; a = b; b = t; }
int twice(int n) { return n * 2; }
float twice(float f) { return f * 2; }
const char *twice(const char *s) { return s; }
int total(const int &a, const int &b) { return a + b; }
int &pick(int &a, int &b, bool first) { return first ? a : b; }
Vec scaled(Vec v, int k) { v.x *= k; v.y *= k; return v; }     // by value: the caller's stays
int len2(const Vec &v) { return v.x * v.x + v.y * v.y; }

int main()
{
    int a = 3, b = 9;
    swap(a, b);
    cout << a << " " << b << endl;
    int &r = a;
    r += 10;
    cout << a << " " << r << " " << total(a, 5) << " " << total(2, 3) << endl;
    pick(a, b, true) = 100;
    pick(a, b, false)++;
    cout << a << " " << b << endl;
    cout << twice(21) << " " << twice(1.25f) << " " << twice("text") << endl;
    Vec p(1, 2), q(10, 20), z;
    Vec s = p + q;
    cout << s << " " << q - p << " " << p * 3 << " " << -p << endl;
    cout << (p == q) << (p + p == p * 2) << " " << len2(p + q) << endl;
    s += p;
    s += q;
    s[0] = 7;
    s[1]++;
    cout << s << " " << s[0] + s[1] << " " << z << endl;
    swap(p, q);
    cout << p << q << " " << scaled(p, 2) << p << endl;
    Vec &alias = q;
    alias.x = 50;
    Vec copy = q;
    copy.y = 60;
    cout << q << copy << endl;
    return 0;
}
