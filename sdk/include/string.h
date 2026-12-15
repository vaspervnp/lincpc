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

#endif
