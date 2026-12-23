// upt - how long the system has been up, in seconds
#include <stdio.h>
#include <unistd.h>

int main()
{
    int s;
    unsigned m = uptime(&s);
    printf("@ up %u %d\n", m, s);
    return 0;
}
