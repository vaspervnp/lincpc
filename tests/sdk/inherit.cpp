// inheritance, virtual functions, constructors and destructors
#include <iostream>
using namespace std;

class Shape {
protected:
    int id;
public:
    Shape(int n) : id(n) { cout << "shape " << id << endl; }
    virtual ~Shape() { cout << "~shape " << id << endl; }
    virtual int area() const { return 0; }
    virtual const char *name() const { return "shape"; }
    int twice() const { return area() * 2; }            // calls the virtual one
    void show() const { cout << name() << " " << id << ": " << area() << endl; }
};

class Rect : public Shape {
    int w, h;
public:
    Rect(int n, int a, int b) : Shape(n), w(a), h(b) { }
    ~Rect() { cout << "~rect" << endl; }
    int area() const { return w * h; }
    const char *name() const { return "rect"; }
};

class Square : public Rect {
public:
    Square(int n, int s) : Rect(n, s, s) { }
    const char *name() const { return "square"; }
};

class Counter {
    int n;
public:
    Counter() { n = 0; }
    virtual void step() { n++; }
    int get() { return n; }
};

class ByTwo : public Counter {
public:
    void step() { Counter::step(); Counter::step(); }
};

int total(Shape *list[], int n)
{
    int s = 0;
    for (int i = 0; i < n; i++)
        s += list[i]->area();
    return s;
}

void describe(Shape &s) { s.show(); }

int main()
{
    Shape *list[3];
    list[0] = new Shape(1);
    list[1] = new Rect(2, 3, 4);
    list[2] = new Square(3, 5);
    for (int i = 0; i < 3; i++)
        list[i]->show();
    cout << total(list, 3) << " " << list[2]->twice() << endl;
    {
        Rect local(4, 2, 2);
        describe(local);
        cout << "end of block" << endl;
    }
    ByTwo c;
    Counter *pc = &c;
    pc->step();
    pc->step();
    cout << c.get() << endl;
    for (int i = 0; i < 3; i++)
        delete list[i];
    return 0;
}
