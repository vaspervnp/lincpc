// settings.cpp - the desktop's Settings (plan item 87): ~/.deskrc
//
//      on the PC:   tools/lcc.py sdk/desk/settings.cpp -o DESKSET --pages 10
//
// The desktop's size (640x300, scrolled, or the screen's), the scroll step and the four pens.
// Save writes ~/.deskrc and tells the desktop, which takes the colours and the step at once;
// the size counts from the next startx.
#include <stdio.h>
#include <desk.h>
#include "util.h"

const char *g_col[27] = {"Black", "Blue", "Bright blue", "Red", "Magenta", "Mauve", "Bright red",
    "Purple", "Br. magenta", "Green", "Cyan", "Sky blue", "Yellow", "White", "Pastel blue", "Orange",
    "Pink", "Pastel mag.", "Br. green", "Sea green", "Bright cyan", "Lime", "Pastel green",
    "Pastel cyan", "Br. yellow", "Pastel yel.", "Bright white"};
const char *g_what[4] = {"Windows", "Text", "Active", "Desktop"};
int g_pen[4] = {25, 0, 15, 2};
int g_small, g_step = 16;
char g_rc[64];

int num(const char *p)
{
    while (*p == ' ')
        p++;
    return atoi(p);
}

void load()
{
    char b[160];
    int fd = open(g_rc, O_RDONLY, 0);
    int n = fd < 0 ? 0 : read(fd, b, 159);
    if (fd >= 0)
        close(fd);
    b[n > 0 ? n : 0] = 0;
    for (char *l = b; *l;) {
        char *e = strchr(l, '\n');
        if (e)
            *e = 0;
        if (!memcmp(l, "size screen", 11))
            g_small = 1;
        else if (!memcmp(l, "step ", 5))
            g_step = num(l + 5);
        else if (!memcmp(l, "pens ", 5)) {
            char *p = l + 5;
            for (int k = 0; k < 4 && *p; k++) {
                int v = num(p);
                if (v >= 0 && v <= 26)
                    g_pen[k] = v;
                while (*p == ' ')
                    p++;
                while (*p >= '0' && *p <= '9')
                    p++;
            }
        }
        if (!e)
            break;
        l = e + 1;
    }
    if (g_step != 32 && g_step != 64)
        g_step = 16;
}

int save()
{
    char t[64];
    int fd = open(g_rc, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return -1;
    strcpy(t, g_small ? "size screen\n" : "size large\n");
    write(fd, t, strlen(t));
    strcpy(t, "pens");
    for (int k = 0; k < 4; k++) {
        strcat(t, " ");
        u_num(t, g_pen[k]);
    }
    strcat(t, "\nstep ");
    u_num(t, g_step);
    strcat(t, "\n");
    write(fd, t, strlen(t));
    close(fd);
    return 0;
}

void step_text(char *t)
{
    strcpy(t, "Scroll step: ");
    u_num(t, g_step);
    strcat(t, " pixels");
}

void pen_text(char *t, int k)
{
    strcpy(t, g_what[k]);
    strcat(t, ": ");
    strcat(t, g_col[g_pen[k]]);
}

int main()
{
    if (desk_open() < 0) {
        printf("settings: no desktop runs (startx)\n");
        return 1;
    }
    u_home(g_rc);
    strcat(g_rc, "/.deskrc");
    load();
    // (a window holds 10 controls: each button says what it is)
    int w = win_new("Settings", 16, 16, 44, 112);
    char t[40];
    int size = ctl_button(w, 2, 2, 40, g_small ? "Desktop: the screen's size" : "Desktop: 640 x 300, scrolled");
    step_text(t);
    int step = ctl_button(w, 2, 16, 40, t);
    ctl_label(w, 2, 32, "Colours (a click: the next one)");
    int pen[4];
    for (int k = 0; k < 4; k++) {
        pen_text(t, k);
        pen[k] = ctl_button(w, 2, 42 + 12 * k, 40, t);
    }
    int msg = ctl_label(w, 2, 94, "");
    int ok = ctl_button(w, 30, 92, 12, "Save");
    win_show(w);
    struct DeskEvent e;
    while (desk_event(&e, -1) > 0) {
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind != EV_CLICK)
            continue;
        if (e.ctl == size) {
            g_small = !g_small;
            ctl_text(w, size, g_small ? "Desktop: the screen's size" : "Desktop: 640 x 300, scrolled");
        } else if (e.ctl == step) {
            g_step = g_step == 16 ? 32 : g_step == 32 ? 64 : 16;
            step_text(t);
            ctl_text(w, step, t);
        } else if (e.ctl == ok) {
            if (save() < 0)
                ctl_text(w, msg, "Cannot write ~/.deskrc");
            else {
                desk_reload();
                ctl_text(w, msg, "Saved");
            }
        } else
            for (int k = 0; k < 4; k++)
                if (e.ctl == pen[k]) {
                    g_pen[k] = (g_pen[k] + 1) % 27;
                    pen_text(t, k);
                    ctl_text(w, pen[k], t);
                }
    }
    win_close(w);
    desk_close();
    return 0;
}
