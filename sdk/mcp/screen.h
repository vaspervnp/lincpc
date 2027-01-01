// screen.h - what mcpd (plan item 218) and webscreen (item 235) say of the screen
#ifndef MCP_SCREEN_H
#define MCP_SCREEN_H
#ifdef __LINCPC__
typedef unsigned long u32;
typedef unsigned u16;
#else
typedef unsigned int u32;
typedef unsigned short u16;
#endif

struct Screen {
    char shown;                         // 0-5 the consoles, 6-9 the desktops
    char drawn;                         // 1: a program draws on it (the desktop, a game)
    char mode;                          // 0, 1, 2
    char ink[17];                       // the colours of its pens and of the border, as the gate array has them
};
#endif
