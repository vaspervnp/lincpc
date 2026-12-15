// tasks.cpp - what runs, a window on the desktop (plan item 87)
//
//      on the PC:   tools/lcc.py sdk/desk/tasks.cpp -o DESKTSK --pages 10
//
// The processes as ps sees them (pid, name, private memory), looked at every two seconds; End sends
// the chosen one SIGTERM (as kill does: only one's own, unless root).
#include <stdio.h>
#include <lincpc.h>
#include <desk.h>
#include "util.h"

int g_pid[24], g_n;

// the processes again: 1 if the list changed (and was filled anew), 0 if they are the same
int fill(int w, int list)
{
    char b[64], t[40];
    int pid[24], n = 0;
    for (int slot = 0; slot < 24; slot++)
        if (sysinfo(SI_PROC, slot, b) >= 0 && b[0] && b[0] != 5)   // not free, not a zombie
            pid[n++] = b[1] & 255;
    int same = n == g_n;
    for (int i = 0; same && i < n; i++)
        same = pid[i] == g_pid[i];
    if (same)
        return 0;
    list_clear(w, list);
    g_n = 0;
    for (int slot = 0; slot < 24; slot++) {
        if (sysinfo(SI_PROC, slot, b) < 0 || !b[0] || b[0] == 5)
            continue;
        int pid = b[1] & 255;
        strcpy(t, "");
        u_num(t, pid);
        while (strlen(t) < 5)
            strcat(t, " ");
        char name[9];
        memcpy(name, b + 52, 8);
        name[8] = 0;
        strcat(t, name);
        while (strlen(t) < 15)
            strcat(t, " ");
        u_num(t, (b[13] & 255) / 4);
        strcat(t, "K");
        list_add(w, list, t);
        g_pid[g_n++] = pid;
    }
    return 1;
}

int main()
{
    if (desk_open() < 0) {
        printf("tasks: no desktop runs (startx)\n");
        return 1;
    }
    int w = win_new("Tasks", 24, 20, 40, 120);
    ctl_label(w, 2, 2, "pid  name      memory");
    int list = ctl_list(w, 2, 12, 36, 10);
    int end = ctl_button(w, 2, 104, 12, "End");
    int msg = ctl_label(w, 16, 106, "");
    fill(w, list);
    win_show(w);
    struct DeskEvent e;
    int sel = -1, r;
    while ((r = desk_event(&e, 100)) >= 0) {
        if (r == 0) {                   // two seconds without anything: again, if it changed
            if (fill(w, list))
                sel = -1;
            continue;
        }
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_SELECT)
            sel = e.key;
        else if (e.kind == EV_CLICK && e.ctl == end && sel >= 0 && sel < g_n) {
            ctl_text(w, msg, kill(g_pid[sel], SIGTERM) < 0 ? "Not allowed" : "Ended");
            fill(w, list);
            sel = -1;
        }
    }
    win_close(w);
    desk_close();
    return 0;
}
