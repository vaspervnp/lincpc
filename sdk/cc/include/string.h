#ifndef STRING_H
#define STRING_H
#ifndef NULL
#define NULL 0
#endif
char *strcpy(char *, char *);
char *strcat(char *, char *);
char *strchr(char *, int);
char *memcpy(char *, char *, int);
char *memset(char *, int, int);
char *strerror_r(int, char *, int);
#endif
