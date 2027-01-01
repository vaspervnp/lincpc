// job.h - a job of the printer's (plan item 233): a file /tmp/.lpNNN, its first 64 bytes this, then what the
// printer gets. lpr writes it and starts lpjob, which prints it when the jobs before it are done
#ifndef PRINT_JOB_H
#define PRINT_JOB_H
enum { J_HEAD = 64, J_COPIES = 3, J_STATE = 4, J_PID = 5, J_TO = 8, J_TITLE = 40, J_TITLEN = 23 };
// J_STATE: what lpjob is at
enum { JS_WAIT, JS_PRINT, JS_BUSY, JS_NET };

// Whose turn it is: a file for each printer with the number of the process that prints on it, so that one that
// does not answer keeps nobody from another
void j_lock(char *to, const char *printer)      // 16 bytes
{
    unsigned n = 0;
    while (*printer)
        n = (n * 31 + (*printer++ & 255)) & 0x7FFF;
    strcpy(to, "/tmp/.ll");
    itoa(n, to + 8);
}
#endif
