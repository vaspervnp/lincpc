// ldtime N program [arguments] - start a program N times and say how long that took, in jiffies
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc < 3) {
        printf("usage: ldtime N program [arguments]\n");
        return 2;
    }
    int n = atoi(argv[1]);
    int bad = 0;
    long t0 = jiffies();
    for (int i = 0; i < n; i++) {
        int pid = spawn(argv[2], argc > 3 ? argv[3] : "");
        if (pid < 0) {
            bad++;
            continue;
        }
        while (waitpid(pid, 0) != pid)
            ;
    }
    int t = (int)(jiffies() - t0);
    printf("\n@ %s %d jiffies %d starts %d failed\n", argv[2], t, n, bad);
    return 0;
}
