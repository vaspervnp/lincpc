// keys.h - the keys that a window gets, a cursor key as one of them (Calendar, Contacts, News, Weather)
//
// A cursor key comes as ESC [ A, and desk reads eight bytes at a time: when several wait, one can come in two messages. So an ESC
// at the end of a message is the key ESC only if nothing follows soon:
//
//      got = desk_event(&e, k_wait());
//      if (got < 0) break;
//      if (!got) { k_alone(); continue; }
//      ... else if (e.kind == EV_KEY) k_text(e.text);
//
// and the program's key(c) is called with each: a byte, or K_UP and so on.
#ifndef DESK_KEYS_H
#define DESK_KEYS_H

enum { K_UP = 256 + 'A', K_DOWN = 256 + 'B', K_RIGHT = 256 + 'C', K_LEFT = 256 + 'D' };
int k_esc;                              // 1: an ESC came, 2: ESC [

void key(int c);                        // the program's

int k_wait() { return k_esc ? 15 : -1; }

void k_alone()                          // nothing followed
{
    if (k_esc) {
        k_esc = 0;
        key(27);
    }
}

void k_text(const char *s)
{
    for (; *s; s++) {
        int c = *s & 255;
        if (k_esc == 2) {
            k_esc = 0;
            key(256 + c);
        } else if (k_esc && c == '[')
            k_esc = 2;
        else {
            k_alone();
            if (c == 27)
                k_esc = 1;
            else
                key(c);
        }
    }
}
#endif
