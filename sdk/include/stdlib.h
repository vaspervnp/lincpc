/* LinCPC SDK - stdlib.h */
#ifndef STDLIB_H
#define STDLIB_H
#ifndef NULL
#define NULL 0
#endif

void exit(int status);
char *malloc(int n);                    /* from the program's private memory; NULL when it is used up */
void free(char *p);                     /* (the memory comes back when the program ends) */
int atoi(const char *s);
long atol(const char *s);
float atof(const char *s);
long labs(long n);
char *itoa(int n, char *buf);
int abs(int n);
int rand(void);                         /* 0 to 32767 */
void srand(int seed);
void div64(unsigned *a, unsigned *b, unsigned *r);     /* numbers of 64 bits, four words each, the lowest
                                           first: a becomes a / b, r gets a % b; b is not 0 */

#endif
