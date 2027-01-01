// sbimage.h - what the SuperBASIC compiler (sbc.cpp) and the runtime (sbrun.cpp) agree on (plan item 240)
#ifndef SBIMAGE_H
#define SBIMAGE_H

enum { CODE_ROOM = 14400, IMAGE_ROOM = 14464, STACK_ROOM = 512 };       // the machine code, the data, the program's own stack

// nrt.asm, in front of the machine code: its variables, its routines
enum { N_REQ = 3, N_WORD = 4, N_HL = 6, N_SP = 10, N_ARGS = 13, N_TWO = 29,
       N_SEED = 33, N_LOW = 35, N_SVC = 37, N_EXIT = 40, N_IDX = 43, N_MUL = 46, N_DIV = 49, N_MOD = 52,
       N_SHL = 55, N_SHR = 58, N_LT = 61, N_EQ = 64, N_NE = 67, N_NEG = 70, N_ABS = 73, N_SGN = 76, N_MIN = 79,
       N_MAX = 82, N_FIX = 85, N_INT = 88, N_POLL = 91, N_PEEK = 94, N_NEXT = 97, N_RND = 100, N_DEEP = 103 };

enum { S_STMT = 1, S_PRIM, S_BIN, S_GSTMT, S_GFUNC, S_FRAMES, S_END, S_ERROR, S_BACK, S_POLL, S_PARAM, S_FIXED, S_FAIL };

// The data: this, then the included files' lines (g_incat, g_incn), the symbols (g_skind, g_stype, g_scap, g_saddr, g_sd1,
// g_sd2), the labels (g_lpos, g_laddr), for each label where its machine code is, for each line the same, and the pool as far
// as it is not empty
struct Image {
    unsigned ptop, mtop, dbase, nline, nsym, nlab, ninc, filled, start;
};
#endif
