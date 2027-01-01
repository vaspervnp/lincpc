// pc.cpp - people.h and vcf.h (sdk/desk) on the PC, for tests/deskcont.py: what is done with the file named
#include <cstdio>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include "../../sdk/desk/people.h"
#include "../../sdk/desk/vcf.h"

int main(int argc, char **argv)
{
    char l[PE_LINE], t[160];
    if (!strcmp(argv[1], "in")) {               // a .vcf file: its people as lines
        if (pe_open(argv[2]) < 0)
            return 1;
        while (vc_card(l))
            puts(l);
    } else if (!strcmp(argv[1], "lines")) {     // the lines of a file, their parts
        if (pe_open(argv[2]) < 0)
            return 1;
        while (pe_line(l)) {
            for (int k = 0; k < PE_PARTS; k++)
                printf("%s|", pe_part(l, k, t, 12));
            int y = 0, m = 0, d = pe_born(pe_part(l, PE_BORN, t, 12), &y, &m);
            printf("%d/%d/%d\n", d, m, y);
        }
    } else if (!strcmp(argv[1], "tab")) {       // a line of addresses, what TAB makes of it (so often)
        int len, cur;
        strcpy(t, argv[3]);
        len = cur = strlen(t);
        for (int k = atoi(argv[4]); k; k--)
            printf("%d ", pe_tab(argv[2], t, &len, &cur, 0, 99));
        printf("%s|%d\n", t, cur == len && len == (int)strlen(t));
    }
    return 0;
}
