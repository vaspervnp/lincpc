// look.h - where the kernel has what is shown and what is typed: the addresses GFX_LOOK gives (docs/API.md)
#ifndef MCP_LOOK_H
#define MCP_LOOK_H
enum { L_SHOWN, L_SCREEN, L_TERMS, L_LANG, L_KEYS, L_MOUSE, L_COUNTS, L_SEEN, L_N };
static u16 g_at[L_N];
enum { T_FLAGS = 0, T_H = 2, T_X = 5, T_Y = 6, T_BUF = 8, T_IQH = 14, T_IQT = 15, T_BIDX = 31 };        // a terminal (defs.asm)
static int peek(int what, int at) { return *(char *)(g_at[what] + at); }
static u16 peek2(int what, int at) { return *(u16 *)(g_at[what] + at); }
#endif
