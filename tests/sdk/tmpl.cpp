// templates: functions and classes
#include <iostream>
using namespace std;

template <class T> T biggest(T a, T b) { return a > b ? a : b; }
template <typename T> void exchange(T &a, T &b) { T t = a; a = b; b = t; }
template <class T> T sum(T *v, int n)
{
    T s = 0;
    for (int i = 0; i < n; i++)
        s += v[i];
    return s;
}

template <class T, int N> class Stack {
    T items[N];
    int top;
public:
    Stack() { top = 0; }
    void push(T v) { if (top < N) items[top++] = v; }
    T pop() { return items[--top]; }
    bool empty() const { return top == 0; }
    int size() const { return top; }
};

template <class A, class B> struct Pair {
    A first;
    B second;
    Pair(A a, B b) : first(a), second(b) { }
    A sum() { return first + second; }
};

template <class T> class Box {
    T value;
public:
    Box(T v) : value(v) { }
    T get() { return value; }
    Box<T> twice() { return Box<T>(value + value); }
};

typedef Stack<int, 8> IntStack;

int main()
{
    int ints[5] = {3, 1, 4, 1, 5};
    float reals[3] = {1.5f, 2.25f, 0.25f};
    cout << biggest(3, 7) << " " << biggest(2.5f, -1.0f) << " " << biggest<long>(70000, 5) << endl;
    int a = 1, b = 2;
    exchange(a, b);
    float f = 1.5f, g = 2.5f;
    exchange(f, g);
    cout << a << b << " " << f << " " << g << " " << sum(ints, 5) << " " << sum(reals, 3) << endl;
    IntStack s;
    for (int i = 0; i < 10; i++)
        s.push(i * i);
    cout << s.size() << ":";
    while (!s.empty())
        cout << " " << s.pop();
    cout << endl;
    Stack<float, 4> fs;
    fs.push(0.5f);
    fs.push(1.25f);
    cout << fs.pop() + fs.pop() << " " << fs.empty() << endl;
    Pair<int, int> p(3, 4);
    Pair<float, int> q(1.5f, 2);
    cout << p.first << " " << p.second << " " << p.sum() << " " << q.sum() << " " << q.second << endl;
    Box<int> box(21);
    Box<Box<int>> nested(box.twice());
    cout << box.twice().get() << " " << nested.get().get() << endl;
    return 0;
}
