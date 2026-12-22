/* LinCPC SDK - string.h */
#ifndef STRING_H
#define STRING_H
#ifndef NULL
#define NULL 0
#endif

int strlen(const char *s);
char *strcpy(char *to, const char *from);
char *strcat(char *to, const char *from);
int strcmp(const char *a, const char *b);
char *strchr(const char *s, int c);
char *memcpy(char *to, const char *from, int n);
char *memset(char *to, int c, int n);
char *memchr(const char *s, int c, int n);    /* the first byte c of the n, or 0 */
char *memmove(char *to, const char *from, int n);       /* the two may overlap */
int memcmp(const char *a, const char *b, int n);
char *strerror_r(int err, char *buf, int size);    /* the text of an error number (40 bytes are enough) */
int memsum(const char *s, int n);       /* a sum of n bytes that depends on their order (two texts can share one, rarely); lcc only */
int memcount(const char *s, int n, int c);      /* how many of the n bytes at s are c; lcc only */
int grpack(char *s, int n);             /* UTF-8 of ASCII and Greek letters to a byte a character, in
                                           place: its length, or -1 (untouched); lcc only */
int grunpack(char *to, const char *from, int n, int max);  /* back to UTF-8: characters taken + 256 *
                                           bytes written, a 0 after them (n, max < 256); lcc only */
int memdiff(const char *a, const char *b, int n);   /* how many of the first n bytes of a and b are the
                                           same; lcc only (libx.asm), not cc */
int memrun(const char *s, int n, int lo, int hi);  /* how many of the n bytes from s, one after the
                                           other, are lo to hi (unsigned); lcc only (libx.asm), not cc */
int memfindi(const char *buf, int n, const char *q);  /* where q (small letters) first stands in the n
                                           bytes from buf, capitals there as small ones: how far in, or -1 */
int memcspn(const char *s, int n, const char *set);   /* how many of the n bytes from s, one after the
                                           other, are none of the bytes of set; lcc only (libx.asm), not cc */

#endif
