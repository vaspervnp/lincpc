/* deskimg.h - a picture in a window of the desktop (desk 2.19, plan item 169)

       #include <desk.h>
       #include <deskimg.h>

   A header of its own: a program carries the functions of the headers it includes, used or
   not, and of the desktop's programs only Web shows pictures.
*/
#ifndef _DESKIMG_H
#define _DESKIMG_H

/* a picture, w columns (4 pixels each) by h lines (200 at most, and 16128 bytes): the program
   fills it with image_put, the desktop keeps it while the window is open and shows its lines as
   they come, from the top. With no memory for it (the desktop keeps two such pictures at most,
   in the banks of the windows' own) a box stands there. desk 2.19; an older desktop shows
   nothing (plan item 169). */
int ctl_image(int win, int x, int y, int w, int h)
{
    int id = ++desk_nctl[win & 15];
    desk_msg[0] = 'C';
    desk_msg[1] = win;
    desk_msg[2] = id;
    desk_msg[3] = x;
    desk_msg[4] = y;
    desk_msg[5] = w;
    desk_msg[6] = h;
    return desk_send(7) < 0 ? -1 : id;
}

/* a picture in the sixteen pens of Mode 0 (desk 2.21, plan item 175), w columns by h lines: two
   bytes a column, two pixels a byte as Mode 0 has them (pen bits 0, 2, 1, 3 of the left pixel in
   bits 7, 5, 3, 1; the right pixel's a bit lower), so a line is 2 * w bytes for image_put. Pens
   0 to 3 are the desktop's own; `inks` are the colours (0-26) of pens 4 to 15, which the desktop
   takes when the picture is made: those of the picture made last. Only while the desktop is in
   Mode 0 ("mode 0" in ~/.deskrc); in Mode 1 a box stands there. gifpic writes such a picture. */
int ctl_image16(int win, int x, int y, int w, int h, const char *inks)
{
    int id = ++desk_nctl[win & 15];
    desk_msg[0] = 'C';
    desk_msg[1] = win;
    desk_msg[2] = id;
    desk_msg[3] = x;
    desk_msg[4] = y;
    desk_msg[5] = w;
    desk_msg[6] = h;
    desk_msg[7] = 1;
    memcpy(desk_msg + 8, inks, 12);
    return desk_send(20) < 0 ? -1 : id;
}

/* a picture in the two pens of Mode 2 (desk 2.22, plan item 171), w columns by h lines: a byte a
   column, eight pixels of pen 0 or 1 (a bit set: pen 1), as Mode 2 has them. It shows while the
   desktop its window is on is in Mode 2; in the other modes a box stands there, as one stands in
   Mode 2 for a picture of ctl_image. gifpic writes such a picture ('L', '2'). */
int ctl_image2(int win, int x, int y, int w, int h)
{
    int id = ++desk_nctl[win & 15];
    desk_msg[0] = 'C';
    desk_msg[1] = win;
    desk_msg[2] = id;
    desk_msg[3] = x;
    desk_msg[4] = y;
    desk_msg[5] = w;
    desk_msg[6] = h;
    desk_msg[7] = 2;
    return desk_send(8) < 0 ? -1 : id;
}

/* Another picture in a picture's control (desk 2.28, plan item 182): w columns by h lines at
   x, y, of kind 0 (four pens, as ctl_image), 1 (sixteen: `inks` its twelve colours, as
   ctl_image16) or 2 (Mode 2's, as ctl_image2). The picture the control had is gone, and all of
   the new one's lines show. A window holds ten controls: a program that shows one picture after
   another makes its control once. */
void image_again(int win, int ctl, int kind, int x, int y, int w, int h, const char *inks)
{
    desk_msg[0] = 'C';
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_msg[3] = x;
    desk_msg[4] = y;
    desk_msg[5] = w;
    desk_msg[6] = h;
    desk_msg[7] = kind;
    if (kind == 1)
        memcpy(desk_msg + 8, inks, 12);
    desk_send(kind == 1 ? 20 : 8);
}

/* Where a picture stands and which of its lines show (desk 2.28, plan item 182): at x, y, from
   its line `first` on, `lines` of them at most (0: it does not show; 255: all the rest). For a
   picture inside a text that scrolls: it moves with the text and is cut where the text's window
   ends. The desktop draws again what the picture covered and what it covers now. */
void image_view(int win, int ctl, int x, int y, int first, int lines)
{
    desk_msg[0] = 'v';
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_msg[3] = x;
    desk_msg[4] = y;
    desk_msg[5] = first;
    desk_msg[6] = lines;
    desk_send(7);
}

/* n bytes (56 at most) of a picture's line, from byte col of it: four pixels each as Mode 1 has
   them, in the desktop's pens; of a picture in sixteen pens, two pixels each (what gifpic writes) */
void image_put(int win, int ctl, int line, int col, const char *px, int n)
{
    desk_msg[0] = 'Q';
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_msg[3] = line;
    desk_msg[4] = col;
    if (n > 56)
        n = 56;
    memcpy(desk_msg + 5, px, n);
    desk_send(5 + n);
}

#endif
