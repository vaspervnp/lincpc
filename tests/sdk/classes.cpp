// classes.cpp - C++: classes, constructors, new and delete, cout
#include <iostream>
#include <string.h>
using namespace std;

class Counter {
public:
    Counter(int start) { value = start; step = 1; }
    void setStep(int s) { step = s; }
    int next() { value += step; return value; }
    int get();
private:
    int value;
    int step;
};

int Counter::get() { return value; }

struct Point {
    int x, y;
    Point() { x = 0; y = 0; }
    void move(int dx, int dy) { x += dx; y += dy; }
    int dist2(Point *o) { int dx = x - o->x; int dy = y - o->y; return dx * dx + dy * dy; }
};

struct Node {
    int value;
    Node *next;
};

class Stack {
    int data[8];
    int top;
public:
    Stack() { top = 0; }
    bool empty() { return top == 0; }
    void push(int v) { data[top++] = v; }
    int pop() { return data[--top]; }
};

Counter global(100);

int sum(Node *n)
{
    int s = 0;
    for (; n; n = n->next)
        s += n->value;
    return s;
}

int main()
{
    Counter c(10);
    c.setStep(5);
    c.next();
    c.next();
    cout << "counter " << c.get() << " " << global.next() << endl;
    Point a, b;
    a.move(3, 4);
    b.move(-1, 1);
    Point *p = &a;
    p->move(1, 0);
    cout << "point " << a.x << "," << p->y << " d2=" << a.dist2(&b) << endl;
    Node *head = NULL;
    for (int i = 1; i <= 5; i++) {
        Node *n = new Node;
        n->value = i * i;
        n->next = head;
        head = n;
    }
    cout << "list " << sum(head) << " first " << head->value << endl;
    Stack s;
    for (int i = 0; i < 5; i++)
        s.push(i * 3);
    cout << "stack";
    while (!s.empty())
        cout << " " << s.pop();
    cout << endl;
    Counter *h = new Counter(1000);
    h->setStep(-1);
    h->next();
    char *text = new char[16];
    strcpy(text, "heap");
    unsigned big = 60000;
    char ch = 'Z';
    cout << "new " << h->get() << " " << text << " " << big << " " << ch << endl;
    delete h;
    delete[] text;
    bool yes = true;
    cout << "bool " << (yes ? "true" : "false") << " " << (int)sizeof(Point) / (int)sizeof(int) << endl;
    return 0;
}
