// bin.cpp - sdk/desk/bin.h by words, for tests/bin.py
//      bin put PATH | list | back K NO | drop K NO | wipe PATH
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include "../../sdk/desk/bin.h"

int main(int argc, char **argv)
{
    char p[BIN_PATH + 8], t[40];
    int r = 0, k, no;
    if (!strcmp(argv[1], "list")) {
        for (k = 0; bin_which(k); k++)
            if (bin_open())
                while ((no = bin_line(p)))
                    printf("%d %d %s\n", k, no, p);
        return 0;
    }
    if (!strcmp(argv[1], "put"))
        r = bin_put(argv[2]);
    else if (!strcmp(argv[1], "wipe")) {
        strcpy(p, argv[2]);
        r = bin_wipe(p);
    } else {
        bin_which(atoi(argv[2]));
        if (!strcmp(argv[1], "back")) {
            r = bin_back(atoi(argv[3]), p);
            printf("%s ", p);
        } else {
            bin_no(p, atoi(argv[3]));
            r = bin_wipe(p);
            bin_drop(atoi(argv[3]));
        }
    }
    printf("%s %s\n", argv[1], r < 0 ? strerror_r(errno, t, 40) : "ok");
    return r < 0;
}
