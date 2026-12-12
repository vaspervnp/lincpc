/* setjmp.h - leaving a function for one that called it, however far up */
#ifndef SETJMP_H
#define SETJMP_H
struct jmp_buf { unsigned w[4]; };      /* the stack, the frame, the place, the calls between parts */
int setjmp(unsigned *b);                /* 0 now; again, with longjmp's value, when that is called. Pass b.w */
void longjmp(unsigned *b, int value);   /* value: 1 to 255 */
#endif
