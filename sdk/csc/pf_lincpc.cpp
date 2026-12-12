// pf_lincpc.cpp - csc on LinCPC: what it needs of the kernel.
void lseek_to(int fd, unsigned pos)
{
    lseek(fd, pos);
}

// csc is done: cc takes over, with the program's C++ (exec: csc's memory is free for cc then).
int pf_run_cc(const char *src, const char *out, int pages)
{
    char args[80], num[8];
    strcpy(args, src);
    strcat(args, " -o ");
    strcat(args, out);
    strcat(args, " -m ");
    itoa(pages, num);
    strcat(args, num);
    exec("/usr/bin/cc", args);
    return -1;
}
