/* deskcs.h - the C side of LinCPC.Desktop (LinCPC.Desktop.cs): what C# cannot say, an event of
   the desktop (struct DeskEvent of desk.h) as bytes, and its text. The library names this header
   for every routine of desk.h it uses, so that desk.h is read here, with DESK_SIZE: the event of
   a window's size (EventKind.Size) and ctl_place (Window.Place). */
#define DESK_SIZE
#include <desk.h>

struct DeskEvent deskcs_e;

/* the next event into b: kind, window, control, key, column (bytes); 1, 0 none in that time,
   -1 when the desktop is gone */
int deskcs_event(char *b, int ticks)
{
    int r = desk_event(&deskcs_e, ticks);
    b[0] = r < 0 ? EV_QUIT : r == 0 ? EV_NONE : deskcs_e.kind;
    b[1] = deskcs_e.win;
    b[2] = deskcs_e.ctl;
    b[3] = deskcs_e.key;
    b[4] = deskcs_e.col;
    return r;
}

char *deskcs_text(void)                 /* the text of the last event */
{
    return deskcs_e.text;
}
