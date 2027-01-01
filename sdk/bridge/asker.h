// asker.h - a conversation with a model, by LinCPC Bridge (plan item 256), for the window Assistant and the command ask
//
// After brask.h. bridge/LinCPC.Bridge/Api/AssistantApi.cs has what goes over the line:
//
//      r = ak_new(which, about);       // a conversation with model `which` of the list; about 1: SuperBASIC. 200, or ak_why
//      r = ak_say(question, file);     // file: a path whose text goes along, 0 none. 200: the answer comes
//      while ((c = ak_next()) >= 0)    // its bytes (UTF-8; 3 and 4 around a program); ak_ready() first, for who may not wait
//      ak_why                          // then: "" it came to its end, else why it did not
#ifndef ASKER_H
#define ASKER_H
#include <errno.h>

enum { AK_MOST = 48000 };               // so much of a file goes along
char ak_id[16], ak_who[24], ak_model[40], ak_why[82];
struct http ak_h;
char ak_buf[300];
int ak_n, ak_at, ak_end;                // ak_end: 1 the answer is at its end, and why it ended comes

int ak_bad(int r)                       // not 200: why, in ak_why
{
    br_why(&ak_h, r, "The bridge has no assistant", ak_why, 80);
    return r;
}

int ak_new(int which, int about)
{
    int r = br_open();
    if (!r)
        r = br_begin(&ak_h, "POST /api/assistant/new");
    if (!r) {
        br_num("?m=", which);
        br_num("&a=", about);
        br_head(0);
        r = br_answer(&ak_h);
    }
    ak_id[0] = 0;
    if (r != 200)
        return ak_bad(r);
    http_line(&ak_h, ak_id, 16);
    http_line(&ak_h, ak_who, 24);
    http_line(&ak_h, ak_model, 40);
    http_close(&ak_h);
    return r;
}

int ak_say(const char *question, const char *file)
{
    struct stat st;
    int fd = -1, n = strlen(question), k, r;
    unsigned size = 0;
    if (file) {
        fd = open(file, O_RDONLY, 0);
        if (fd < 0 || stat(file, &st) < 0) {
            strerror_r(errno, ak_why, 60);
            return -1;
        }
        size = st.st_sizehi || st.st_size > AK_MOST ? 0 : st.st_size;
        if (!size) {
            close(fd);
            strcpy(ak_why, st.st_size ? "The file is too long for that" : "The file is empty");
            return -1;
        }
    }
    r = br_begin(&ak_h, "POST /api/assistant/say?c=");
    if (!r) {
        br_put(ak_id);
        br_head((long)n + (fd < 0 ? 0 : 1) + size);
        write(ak_h.fd, question, n);
        if (fd >= 0) {
            ak_buf[0] = 0;
            write(ak_h.fd, ak_buf, 1);
            while (size && (k = read(fd, ak_buf, 256)) > 0) {
                if ((unsigned)k > size)
                    k = size;
                if (write(ak_h.fd, ak_buf, k) != k)
                    break;
                size -= k;
            }
            for (ak_buf[0] = ' '; size; size--)         // (it has become shorter meanwhile)
                write(ak_h.fd, ak_buf, 1);
        }
        r = br_answer(&ak_h);
    }
    if (fd >= 0)
        close(fd);
    ak_n = ak_at = ak_end = 0;
    ak_why[0] = 0;
    return r == 200 ? r : ak_bad(r);
}

int ak_ready()                          // is there something of the answer? (also: its end)
{
    if (ak_at < ak_n || ak_h.at < ak_h.n || sockavail(ak_h.fd) > 0)
        return 1;
    int n = ioctl(ak_h.fd, 0, 0);       // (3: the other side has closed it; above: an error)
    return n == 3 || n < 0 || n >= 0xF0;
}

int ak_next()                           // the next byte of the answer, 1: it is being thought, -1: its end
{
    int c;
    if (ak_end)
        return -1;
    if (ak_at == ak_n) {
        ak_at = 0;
        if (ak_h.at < ak_h.n) {         // (what came with the head)
            ak_n = ak_h.n - ak_h.at;
            memcpy(ak_buf, ak_h.buf + ak_h.at, ak_n);
            ak_h.at = ak_h.n;
        } else
            ak_n = read(ak_h.fd, ak_buf, 256);
        if (ak_n <= 0) {
            ak_n = 0;
            ak_end = 1;
            http_close(&ak_h);
            strcpy(ak_why, "The network stopped half way");
            return -1;
        }
    }
    c = ak_buf[ak_at++] & 255;
    if (c != 2)
        return c;
    // the end: the rest of the line says why
    ak_end = 1;
    int n = 0;
    while (n < 80) {
        if (ak_at == ak_n) {
            ak_at = 0;
            ak_n = read(ak_h.fd, ak_buf, 256);
            if (ak_n <= 0)
                break;
        }
        c = ak_buf[ak_at++];
        if (c == '\n')
            break;
        ak_why[n++] = c;
    }
    ak_why[n] = 0;
    ak_n = ak_at = 0;
    http_close(&ak_h);
    return -1;
}

void ak_stop()                          // nobody wants to hear the rest
{
    if (!ak_end)
        http_close(&ak_h);
    ak_end = 1;
}

void ak_line(int k, char *t);           // the program's: model k of the list, "Ollama llama3.2"

int ak_models()                         // the models that can be asked, each to ak_line: how many, or -1 and ak_why
{
    char t[80], *p;
    int r = br_open(), n = 0;
    if (!r)
        r = br_begin(&ak_h, "GET /api/assistant/models");
    if (!r) {
        br_head(-1);
        r = br_answer(&ak_h);
    }
    if (r != 200) {
        ak_bad(r);
        return -1;
    }
    while (http_line(&ak_h, t, 78) > 0 && strcmp(t, "end")) {
        p = strchr(t, '\t');
        if (p) {
            *p++ = ' ';
            p = strchr(p, '\t');
            if (p)
                *p = 0;
        }
        ak_line(n++, t);
    }
    http_close(&ak_h);
    return n;
}
#endif
