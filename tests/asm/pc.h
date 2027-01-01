/* pc.h - the assembler on the PC (tests/asm.py), after tests/utils/pc.h: what it lacks for this one */
static int stackroom(void) { static char *top; char c; if (!top) top = &c; return top - &c > 60000 ? 0 : 9999; }
static int memcspn(const char *s, int n, const char *set)
{
    int k = 0;
    while (k < n && !memchr(set, s[k], strlen(set)))
        k++;
    return k;
}
