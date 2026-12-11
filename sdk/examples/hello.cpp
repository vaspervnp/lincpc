// hello.cpp - the first program:  tools/lcc.py sdk/examples/hello.cpp -o hello
#include <iostream>
#include <stdio.h>
#include <unistd.h>
using namespace std;

int main(int argc, char **argv)
{
    cout << "Hello from C++ on LinCPC!" << endl;
    printf("I am process %d and got %d argument%s\n", getpid(), argc - 1, argc == 2 ? "" : "s");
    for (int i = 1; i < argc; i++)
        cout << "  " << i << ": " << argv[i] << endl;
    return 0;
}
