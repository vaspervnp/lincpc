// about.cpp - About this CPC, a window on the desktop (plan item 87)
//
//      on the PC:   tools/lcc.py sdk/desk/about.cpp -o DESKABT --pages 8
#include <stdio.h>
#include <lincpc.h>
#include <desk.h>
#include "util.h"

int u16(const char *p)
{
    return (p[0] & 255) | (p[1] & 255) << 8;
}

int main()
{
    if (desk_open() < 0) {
        printf("about: no desktop runs (startx)\n");
        return 1;
    }
    char b[64], t[48];
    // (40 columns: it is whole on a desktop in Mode 0 too, plan item 174; its right edge where it was)
    int w = win_new("About this CPC", 22, 24, 40, 84);
    sysinfo(SI_UNAME, 0, b);            // four texts: system, release, version, machine
    char *rel = b + strlen(b) + 1;
    strcpy(t, b);
    strcat(t, " ");
    strcat(t, rel);
    ctl_label(w, 2, 4, t);
    char *ver = rel + strlen(rel) + 1;
    char *mach = ver + strlen(ver) + 1;
    strcpy(t, "Machine: ");
    strcat(t, mach);
    ctl_label(w, 2, 14, t);
    sysinfo(SI_MEM, 0, b);
    strcpy(t, "RAM: ");
    u_num(t, u16(b));
    strcat(t, "K in ");
    u_num(t, b[6] & 255);
    strcat(t, " banks");
    ctl_label(w, 2, 24, t);
    strcpy(t, "Free for files: ");
    u_num(t, u16(b + 4) / 4);
    strcat(t, "K, programs: ");
    u_num(t, b[8] & 255);
    ctl_label(w, 2, 34, t);
    int sec;
    unsigned min = uptime(&sec);
    strcpy(t, "Up for ");
    u_num(t, min / 60);
    strcat(t, " h ");
    u_num(t, min % 60);
    strcat(t, " min");
    ctl_label(w, 2, 44, t);
    int ok = ctl_button(w, 14, 58, 12, "OK");
    win_show(w);
    struct DeskEvent e;
    while (desk_event(&e, -1) > 0)
        if (e.kind == EV_CLOSE || (e.kind == EV_CLICK && e.ctl == ok) || (e.kind == EV_KEY && e.key == 13))
            break;
    win_close(w);
    desk_close();
    return 0;
}
