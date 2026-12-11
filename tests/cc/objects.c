// objects.c - more of classes: a list, a table of objects, objects inside loops
#include <iostream>
#include <string.h>
using namespace std;

class Node;                     // announced: List points at it before it is described

class List {
    Node *first;
    int count;
public:
    List() : first(0), count(0) {}
    ~List();
    void add(int v);
    int sum();
    int size() { return count; }
};

class Node {
public:
    int value;
    Node *next;
    Node(int v, Node *n) : value(v), next(n) {}
};

List::~List()
{
    Node *p = first;
    while (p) {
        Node *q = p->next;
        delete p;
        p = q;
    }
    cout << "list of " << count << " freed" << endl;
}

void List::add(int v)
{
    first = new Node(v, first);
    count++;
}

int List::sum()
{
    int s = 0;
    Node *p;
    for (p = first; p; p = p->next)
        s = s + p->value;
    return s;
}

struct Entry {
    char name[10];
    int size;
};

class Table {
    Entry rows[5];
    int n;
public:
    Table() { n = 0; }
    void put(const char *name, int size) {
        strcpy(rows[n].name, name);
        rows[n].size = size;
        n++;
    }
    Entry *at(int i) { return &rows[i]; }
    int largest() {
        int i, best = 0;
        for (i = 1; i < n; i++)
            if (rows[i].size > rows[best].size)
                best = i;
        return best;
    }
    void sort();
    int count() { return n; }
};

void Table::sort()              // by size, the smallest first
{
    int i, j;
    Entry t;
    for (i = 0; i < n; i++)
        for (j = i + 1; j < n; j++)
            if (rows[j].size < rows[i].size) {
                t = rows[i];
                rows[i] = rows[j];
                rows[j] = t;
            }
}

class Trace {
    int id;
public:
    Trace(int i) : id(i) { cout << "+" << id << " "; }
    ~Trace() { cout << "-" << id << " "; }
};

int main()
{
    int i;
    struct Entry *e;
    Table t;
    {
        List l;
        for (i = 1; i <= 10; i++)
            l.add(i * 3);
        cout << l.size() << " " << l.sum() << endl;
    }
    t.put("readme", 120);
    t.put("kernel", 16128);
    t.put("notes", 7);
    t.put("hello", 859);
    e = t.at(t.largest());
    cout << e->name << " " << e->size << endl;
    t.sort();
    for (i = 0; i < t.count(); i++)
        cout << t.at(i)->name << " ";
    cout << endl;
    for (i = 0; i < 5; i++) {
        Trace a(i);
        if (i == 1)
            continue;           // the object of this turn is ended first
        if (i == 3)
            break;
        Trace b(i + 10);
    }
    cout << endl;
    cout << (int)(sizeof(t) / sizeof(Entry)) << endl;
    return 0;
}
