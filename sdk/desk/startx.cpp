// startx.cpp - the desktop on this console (desktop.md section 2, plan item 87)
//
//      startx                  runs the desktop (/usr/bin/desk) and waits for it to end
//      startx -f               with less than 1MB of RAM too (for tests)
//
//      on the PC:   tools/lcc.py sdk/desk/startx.cpp -o STARTX
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <lincpc.h>

int desk_sys(int op, const void *p, int de, int bc);

int main(int argc, char **argv)
{
    int force = argc > 1 && !strcmp(argv[1], "-f");
    char b[64];
    int k = sysinfo(SI_MEM, 0, b) < 0 ? 0 : (b[0] & 255) | (b[1] & 255) << 8;
    if (!force && k < 1024) {
        printf("startx: the desktop needs 1MB of RAM or more (this machine has %dK)\n", k);
        return 1;
    }
    if (desk_sys(8, 0, 0, 0) < 0) {
        printf("startx: the desktop's module is not loaded (/etc/rc loads it at boot: desk -k)\n");
        return 1;
    }
    int pid = spawn("/usr/bin/desk", "");
    if (pid < 0) {
        printf("startx: cannot start /usr/bin/desk\n");
        return 1;
    }
    int st = 0;
    while (wait(&st) != pid)
        ;
    desk_sys(10, 0, 0, 0);              // the picture's banks back, also after a crash
    return st;
}
