// clip.h - the desktop's clipboard (plan item 190): what Copy and Cut take and Paste puts, the
// same for every program of the user's. It is a file of text, UTF-8, /tmp/.clipN with N the
// user's number, so that what one program copies another pastes (the help's lines of a program
// into the editor, a paragraph of Notepad into a message of Mail). After util.h.
#ifndef DESK_CLIP_H
#define DESK_CLIP_H

int clip_open(int wr)                   // the clipboard to read (0) or to write anew (1): its descriptor, or -1
{
    char p[20];
    strcpy(p, "/tmp/.clip");
    u_num(p, getuid());
    return wr ? open(p, O_WRONLY | O_CREAT | O_TRUNC, 0600) : open(p, O_RDONLY, 0);
}
#endif
