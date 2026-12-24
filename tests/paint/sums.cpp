// sums.cpp FILE - its length, two running sums of its bytes (Fletcher's, 16 bits), its AMSDOS header
// and the bytes that Paint puts where no line of the screen is, for tests/paint.py
// sums.cpp FILE TO - the screen alone, without the header and without what Paint puts there
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>

char b[512];

int main(int argc, char **argv)
{
    int fd = open(argv[1], O_RDONLY, 0), n;
    if (argc > 2) {
        int to = open(argv[2], O_WRONLY | O_CREAT | O_TRUNC, 0644);
        lseek(fd, 128);
        for (int k = 0; k < 32; k++) {
            read(fd, b, 512);
            if (k == 3)                 // (2000 - 3 * 512: the mode, the colours, "LCP")
                for (int i = 464; i < 484; i++)
                    b[i] = 0;
            write(to, b, 512);
        }
        close(to);
        return 0;
    }
    unsigned a = 0, c = 0, len = 0;
    while (fd >= 0 && (n = read(fd, b, 512)) > 0) {
        for (char *p = b, *e = b + n; p < e; p++) {
            a += *p;
            c += a;
        }
        len += n;
    }
    printf("sums %u %u %u\n", len, a, c);
    lseek(fd, 0);
    read(fd, b, 80);
    for (int i = 0; i < 70; i++)
        printf("%d ", b[i]);
    printf("\n");
    lseek(fd, 128 + 2000);
    read(fd, b, 48);
    for (int i = 0; i < 21; i++)
        printf("%d ", b[i]);
    printf("\nend\n");
    return 0;
}
