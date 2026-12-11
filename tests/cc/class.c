// class.c - classes: fields, member functions, constructors and destructors
#include <stdio.h>
#include <iostream>
using namespace std;

struct Point {
    int x, y;
};

class Counter {
public:
    Counter(int start) : n(start), step(1) { cout << "counter " << n << endl; }
    ~Counter() { cout << "~counter " << n << endl; }
    void inc() { n = n + step; }        // n and step are declared further down
    void by(int s) { step = s; }
    int get() const { return n; }
    Counter *self() { return this; }
private:
    int n;
    int step;
};

class Tally {
    int n;
public:
    Tally(int start) { n = start; }
    void add(int v) { n = n + v; }
    int get() { return n; }
};

class Stack {
    int data[8];
    int top;
public:
    Stack();
    void push(int v);
    int pop();
    int size() { return top; }
};

Stack::Stack() { top = 0; }
void Stack::push(int v) { data[top++] = v; }
int Stack::pop() { return data[--top]; }

class Name {
    char text[12];
    int len;
public:
    void set(const char *s) {
        len = 0;
        while (s[len]) {
            text[len] = s[len];
            len++;
        }
        text[len] = 0;
    }
    char *get() { return text; }
    int length() { return len; }
};

Tally total(100);               // made before main() starts
Point origin;
Point grid[4];

int sum(Point *p, int n)
{
    int i, s = 0;
    for (i = 0; i < n; i++)
        s = s + p[i].x * 10 + p[i].y;
    return s;
}

int early(int k)
{
    Counter c(k);
    if (k > 5)
        return c.get() * 2;     // the destructor runs before the function is left
    c.inc();
    return c.get();
}

int main()
{
    Point a, b;
    Point *p;
    Stack st;
    Name nm;
    int i;

    a.x = 3;
    a.y = 4;
    b = a;                      // the whole object
    b.x++;
    printf("%d %d %d %d\n", a.x, a.y, b.x, b.y);
    p = &b;
    p->y = p->x * 2;
    cout << p->y << " " << (*p).x << " " << origin.x + origin.y << endl;
    for (i = 0; i < 4; i++) {
        grid[i].x = i;
        grid[i].y = i * i;
    }
    cout << sum(grid, 4) << " " << grid[3].y << " " << (&grid[2])->x << endl;

    total.add(11);
    cout << total.get() << endl;
    {
        Counter c(10);
        c.by(5);
        c.inc();
        c.inc();
        cout << c.get() << " " << c.self()->get() << endl;
    }
    cout << early(1) << endl;
    cout << early(7) << endl;

    for (i = 1; i <= 5; i++)
        st.push(i * i);
    cout << st.size() << " " << st.pop() << " " << st.pop() << " " << st.size() << endl;

    nm.set("LinCPC");
    cout << nm.get() << " " << nm.length() << endl;

    Counter *h = new Counter(50);
    h->by(25);
    h->inc();
    cout << h->get() << endl;
    delete h;
    Point *pts = new Point[3];
    pts[2].x = 7;
    pts[1].y = 9;
    cout << pts[2].x + pts[1].y << endl;
    delete[] pts;
    cout << "end" << endl;
    return 0;
}
