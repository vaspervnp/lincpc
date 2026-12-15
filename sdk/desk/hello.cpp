// hello.cpp - a window on the desktop (desk.h, plan item 87)
//
//      on the PC:   tools/lcc.py sdk/desk/hello.cpp -o DESKHELLO
#include <stdio.h>
#include <stdlib.h>
#include <desk.h>

int main()
{
    if (desk_open() < 0) {
        printf("hello: no desktop runs (startx)\n");
        return 1;
    }
    int w = win_new("Hello", 20, 30, 34, 64);
    int lab = ctl_label(w, 2, 6, "Hello from LinCPC");
    int more = ctl_button(w, 2, 24, 14, "Click");
    int ok = ctl_button(w, 18, 24, 12, "OK");
    ctl_label(w, 2, 44, "Name:");
    ctl_field(w, 9, 42, 22, "");
    win_show(w);
    struct DeskEvent e;
    int clicks = 0;
    char t[24];
    while (desk_event(&e, -1) > 0) {
        if (e.kind == EV_CLOSE || (e.kind == EV_CLICK && e.ctl == ok))
            break;
        if (e.kind == EV_ENTER) {       // RETURN in the field
            strcpy(t, "Hello, ");
            if (strlen(e.text) > 15)
                e.text[15] = 0;
            strcat(t, e.text);
            ctl_text(w, lab, t);
        }
        if (e.kind == EV_CLICK && e.ctl == more) {
            clicks++;
            strcpy(t, "Clicked ");
            itoa(clicks, t + 8);
            strcat(t, " times");
            ctl_text(w, lab, t);
        }
    }
    win_close(w);
    desk_close();
    return 0;
}
