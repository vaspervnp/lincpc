// inherit.c - a class that extends another, virtual functions
#include <iostream>
using namespace std;

class Shape {
public:
    Shape(int id) : num(id) { cout << "shape " << num << endl; }
    virtual ~Shape() { cout << "~shape " << num << endl; }
    virtual int area() = 0;
    virtual void name() { cout << "shape"; }
    int id() { return num; }
    void show() {
        name();
        cout << " " << num << ": " << area() << endl;
    }
protected:
    int num;
};

class Rect : public Shape {
public:
    Rect(int id, int w, int h) : Shape(id), w(w), h(h) {}
    ~Rect() { cout << "~rect" << endl; }
    int area() { return w * h; }
    void name() { cout << "rect"; }
protected:
    int w, h;
};

class Square : public Rect {
public:
    Square(int id, int s) : Rect(id, s, s) {}
    void name() { cout << "square"; }
    int side() { return w; }
};

class Base {
public:
    int v;
    void set(int x) { v = x; }
    int twice() { return v * 2; }
};

class More : public Base {
public:
    int extra;
    void set(int x) {
        Base::set(x + 1);
        extra = x;
    }
    int sum() { return twice() + extra; }
};

int total(Shape **list, int n)
{
    int i, t = 0;
    for (i = 0; i < n; i++)
        t = t + list[i]->area();
    return t;
}

int main()
{
    Shape *list[3];
    More m;
    int i;
    list[0] = new Rect(1, 3, 4);
    list[1] = new Square(2, 5);
    list[2] = new Rect(3, 2, 2);
    for (i = 0; i < 3; i++)
        list[i]->show();
    cout << total(list, 3) << " " << list[1]->id() << endl;
    {
        Square s(4, 6);
        Shape *p = &s;
        p->show();
        cout << s.side() << " " << s.area() << endl;
    }
    m.set(10);
    cout << m.v << " " << m.extra << " " << m.sum() << " " << m.twice() << endl;
    for (i = 0; i < 3; i++)
        delete list[i];
    cout << "end" << endl;
    return 0;
}
