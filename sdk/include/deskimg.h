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

/* n bytes (56 at most) of a picture's line, from column col: four pixels each as Mode 1 has
   them, in the desktop's pens (what gifpic writes) */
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
