// netpace HOST PORT SECONDS - how long a program waits for the network (plan item 219), in jiffies: for the answer
// of a server (a byte there, a byte back), and for a read whose time limit is a second and that nothing ends. For so
// many seconds; 0: while a sync is written (from the moment one is seen to its end).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

static int saving()
{
    char p[64];
    for (int i = 0; i < 24; i++)
        if (sysinfo(1, i, p) >= 0 && p[0] && p[0] != 5 && !strcmp(p + 52, "sync"))
            return 1;
    return 0;
}

int main(int argc, char **argv)
{
    unsigned char ip[4];
    char c;
    int n = 0, most = 0, m = 0, mmost = 0, bad = 0, d;
    long sum = 0, msum = 0, t, t0, end;
    if (argc < 4)
        return 2;
    char *q = argv[1];                  // (a.b.c.d)
    for (d = 0; d < 4; d++) {
        ip[d] = atoi(q);
        while (*q && *q != '.')
            q++;
        if (*q)
            q++;
    }
    int s = socket(SOCK_STREAM);
    if (s < 0 || connect(s, (char *)ip, atoi(argv[2])) < 0) {
        printf("no connection: %d\n", errno);
        return 1;
    }
    int secs = atoi(argv[3]);
    if (!secs)
        while (!saving())
            msleep(20);
    t0 = jiffies();
    end = t0 + 50L * secs;
    while (secs ? jiffies() < end : saving()) {
        socktimeout(s, 3000);
        t = jiffies();
        write(s, "e", 1);
        if (read(s, &c, 1) != 1 || c != 'E')
            bad++;
        d = (int)(jiffies() - t);
        n++;
        sum += d;
        if (d > most)
            most = d;
        socktimeout(s, 50);
        t = jiffies();
        if (read(s, &c, 1) >= 0 || errno != ETIMEDOUT)
            bad++;
        d = (int)(jiffies() - t);
        m++;
        msum += d;
        if (d > mmost)
            mmost = d;
    }
    t = jiffies() - t0;
    printf("@ %d jiffies: %d answers, %d on average, %d at most; %d limits of 50: %d on average, %d at most; %d wrong\n",
           (int)t, n, (int)(n ? sum / n : 0), most, m, (int)(m ? msum / m : 0), mmost, bad);
    return 0;
}
