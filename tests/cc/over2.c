// several functions of one name: members, constructors, virtual ones, objects as arguments
#include <stdio.h>
#include <string.h>
#include <iostream>
using namespace std;

class Animal {
public:
    int legs;
    Animal() { legs = 4; }
    Animal(int n) : legs(n) { }
    Animal(const char *s) { legs = strlen(s); }
    Animal(const Animal &a, int more) { legs = a.legs + more; }
    virtual const char *say() { return "..."; }
    virtual const char *say(int times) { return times > 1 ? "......" : "..."; }
    int walk() { return walk(1); }
    int walk(int steps) { return steps * legs; }
    int walk(int steps, const char *how) { return steps * legs * (how[0] == 'f' ? 2 : 1); }
    int walk(char *) ;
};

int Animal::walk(char *s) { return -strlen(s); }

class Dog : public Animal {
public:
    Dog() : Animal(4) { }
    Dog(const char *name, int n) : Animal(n) { print(name); }
    const char *say() { return "woof"; }
    void print(const char *s) { printf("(%s)", s); }
    void print(int n) { printf("(%d)", n); }
};

void show(Animal &a) { printf("animal with %d legs\n", a.legs); }
void show(Dog &d) { printf("dog with %d legs\n", d.legs); }
void show(Animal *a) { printf("at an animal: %s\n", a->say()); }

int larger(int a, int b);
int larger(int a, int b, int c);
const char *larger(const char *a, const char *b) { return strcmp(a, b) > 0 ? a : b; }
int larger(int a, int b, int c) { return larger(larger(a, b), c); }
int larger(int a, int b) { return a > b ? a : b; }

void put(const int &n) { printf("const %d\n", n); }
void put(char &c) { c++; printf("char now %c\n", c); }
int bits(void *p) { return 1; }
int bits(int n) { return 2; }

int main()
{
    int n = 5;
    char c = 'x';
    int arr[3];
    char text[8];
    Animal a, bird(2), snake("");
    Animal more(bird, 3);
    Dog d;
    Dog e("rex", 3);
    printf("\n");
    show(a);
    show(bird);
    show(snake);
    show(more);
    show(d);
    show(e);
    show(&a);
    show(&d);
    Animal *p = &e;
    show(*p);
    show(p);
    printf("%d %d %d %d\n", a.walk(), bird.walk(3), a.walk(2, "fast"), p->walk(5));
    printf("%s %s %s\n", p->say(), d.say(), a.say(2));
    d.print(4);
    d.print("four");
    printf("\n");
    printf("%d %d %s\n", larger(3, 9), larger(3, larger(1, 20), 9), larger("pear", "apple"));
    put(12);
    put(n);
    put(c);
    printf("%d %d %d\n", bits(arr), bits(c), bits(text));
    Animal *made = new Animal(8);
    Animal *kin = new Animal(*made, larger(1, 2));
    cout << made->legs << " " << kin->legs << " " << larger(made->legs, kin->legs) << endl;
    return 0;
}
