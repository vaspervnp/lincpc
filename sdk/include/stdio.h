/* LinCPC SDK - stdio.h: text in and out */
#ifndef STDIO_H
#define STDIO_H
#ifndef NULL
#define NULL 0
#endif
#define EOF (-1)

int putchar(int c);
int puts(const char *s);                /* the string and a newline */
int printf(const char *format, ...);    /* %d %u %x %c %s %% */
int getchar(void);                      /* a character, or EOF */
int getline(char *buf, int size);       /* a line without its newline: its length, or EOF */

#endif
