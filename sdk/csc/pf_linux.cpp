// pf_linux.cpp - csc on Linux, where it is tested: it writes the C++ and stops.
char *itoa(int n, char *buf)
{
    sprintf(buf, "%d", n);
    return buf;
}

void lseek_to(int fd, unsigned pos)
{
    lseek(fd, pos, SEEK_SET);
}

int pf_run_cc(const char *src, const char *out, int pages)
{
    return 0;
}

int pf_listdir(const char *path, char names[][16], int max, int *isdir)
{
    return 0;
}
