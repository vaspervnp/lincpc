// several functions of one name: which of them a call means
#include <stdio.h>
#include <string.h>

void show(int n) { printf("int %d\n", n); }
void show(unsigned n) { printf("unsigned %u\n", n); }
void show(char c) { printf("char %c\n", c); }
void show(bool b) { printf("bool %d\n", b); }
void show(const char *s) { printf("text %s\n", s); }
void show(int *p) { printf("pointer to %d\n", *p); }
void show(int a, int b) { printf("%d and %d\n", a, b); }
void show(int a, const char *b) { printf("%d and %s\n", a, b); }
void show() { printf("nothing\n"); }


int main()
{
    int n = 5;
    unsigned u = 50000;
    char c = 'x';
    bool b = true;
    short sh = 9;
    int arr[3];
    char text[8];
    show();
    show(n);
    show(3);
    show(n + 1);
    show(u);
    show(u / 7);
    show(c);
    show('q');
    show(b);
    show(n < 3);
    show(!n);
    show(true && b);
    show(sh);
    show("hi");
    strcpy(text, "array");
    show(text);
    arr[0] = 77;
    show(arr);
    show(&n);
    show(1, 2);
    show(1, "two");
    show(c, c);
    return 0;
}
