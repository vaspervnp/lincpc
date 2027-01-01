// vcf.h - contacts out of a .vcf file and into one (contacts.cpp, plan item 236): vCard 2.1, 3.0 and 4.0 as phones and mail
// programs write them. After people.h, whose lines it makes and takes.
#ifndef DESK_VCF_H
#define DESK_VCF_H
#include "people.h"

char vc_l[256];                         // a line of the file, those that continue it put to it
int vc_peek = -2;                       // the byte that was looked at already

int vc_byte()
{
    int c = vc_peek;
    vc_peek = -2;
    return c == -2 ? pe_get() : c;
}

const char *vc_quoted()                 // "ENCODING=QUOTED-PRINTABLE" in the line: where it ends, or 0
{
    for (const char *p = vc_l; *p; p++)
        if (*p == 'P' && !memcmp(p, "PRINTABLE", 9))
            return p + 9;
    return 0;
}

int vc_line()                           // the next line: 0 at the end (what is longer, a photograph say, is cut)
{
    int n = 0, c, any = 0;
    for (;;) {
        c = vc_byte();
        if (c >= 0)
            any = 1;
        if (c == '\n' || c < 0) {
            vc_l[n] = 0;
            if (c < 0)
                return any;
            if (n && vc_l[n - 1] == '=' && vc_quoted()) {
                n--;
                continue;
            }
            vc_peek = pe_get();
            if (vc_peek != ' ' && vc_peek != '\t')
                return 1;
            vc_peek = -2;
        } else if (c != '\r' && n < (int)sizeof vc_l - 1)
            vc_l[n++] = c;
    }
}

int vc_hex(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 55 : c >= 'a' && c <= 'f' ? c - 87 : -1; }

const char *vc_is(const char *name)     // is the line this property's? Behind its colon
{
    const char *p = vc_l, *q;
    int i;
    for (q = p; *q && *q != ':' && *q != ';'; q++)
        if (*q == '.')                  // (item1.EMAIL: a group's)
            p = q + 1;
    for (i = 0; name[i]; i++)
        if (pe_low(p[i]) != pe_low(name[i]))
            return 0;
    if (p[i] != ':' && p[i] != ';')
        return 0;
    q = strchr(p, ':');
    return q ? q + 1 : 0;
}

void vc_value(const char *v, char *to, int size)        // as text of a contact's part
{
    const char *q = vc_quoted();
    int n = 0, qp = q && q <= v;
    while (*v && n < size - 1) {
        int c = *v++ & 255;
        if (qp && c == '=' && vc_hex(v[0]) >= 0 && vc_hex(v[1]) >= 0) {
            c = vc_hex(v[0]) << 4 | vc_hex(v[1]);
            v += 2;
        } else if (c == '\\' && *v) {
            c = *v++;
            if (c == 'n' || c == 'N')
                c = ' ';
        }
        if (c < 32)
            c = ' ';
        if (c != ' ' || (n && to[n - 1] != ' '))
            to[n++] = c;
    }
    while (n && (*v & 0xC0) == 0x80 && (to[n - 1] & 0x80))
        if ((to[--n] & 0xC0) == 0xC0)
            break;
    while (n && to[n - 1] == ' ')
        n--;
    to[n] = 0;
}

void vc_born(const char *v, char *to)   // 19800517, 1980-05-17T00:00:00Z, --0517: as people.h has it
{
    char d[9];
    int n = 0;
    to[0] = 0;
    for (; *v && *v != 'T' && *v != ' ' && n < 8; v++)
        if (*v >= '0' && *v <= '9')
            d[n++] = *v;
    d[n] = 0;
    if (n != 8 && n != 4)
        return;
    if (n == 8 && memcmp(d, "1604", 4)) {       // (1604: how some say that the year is not known)
        memcpy(to, d, 4);
        to[4] = '-';
        to += 5;
    }
    memcpy(to, d + n - 4, 2);
    to[2] = '-';
    memcpy(to + 3, d + n - 2, 2);
    to[5] = 0;
}

int vc_card(char *to)                   // the next person of the file that is open, as a line of people.h: 0 at the end
{
    char name[42], mail[50], phone[26], born[12], note[60], b[40];
    const char *v;
    int in = 0;
    while (vc_line()) {
        if (vc_is("BEGIN")) {
            in = 1;
            name[0] = mail[0] = phone[0] = born[0] = note[0] = 0;
        }
        if (!in)
            continue;
        if ((v = vc_is("FN")) != 0)
            vc_value(v, name, sizeof name);
        else if ((v = vc_is("N")) != 0 && !name[0]) {   // family;first;...
            char *f = strchr((char *)v, ';'), *e;
            if (f) {
                *f++ = 0;
                e = strchr(f, ';');
                if (e)
                    *e = 0;
                vc_value(f, name, 24);
            }
            vc_value(v, b, sizeof b);
            if (name[0] && b[0]) {
                strcat(name, " ");
                b[16] = 0;
            }
            strcat(name, b);
        } else if ((v = vc_is("EMAIL")) != 0 && !mail[0])
            vc_value(v, mail, sizeof mail);
        else if ((v = vc_is("TEL")) != 0 && !phone[0]) {
            vc_value(v, phone, sizeof phone);
            if (!memcmp(phone, "tel:", 4))
                memmove(phone, phone + 4, strlen(phone) - 3);
        } else if ((v = vc_is("BDAY")) != 0)
            vc_born(v, born);
        else if ((v = vc_is("NOTE")) != 0)
            vc_value(v, note, sizeof note);
        else if (vc_is("END")) {
            in = 0;
            if (!name[0])
                strcpy(name, mail[0] ? mail : phone);
            if (!name[0])
                continue;
            if (name[0] == '#')
                name[0] = '-';
            strcpy(to, name);
            strcat(strcat(to, "\t"), mail);
            strcat(strcat(to, "\t"), phone);
            strcat(strcat(to, "\t"), born);
            strcat(strcat(to, "\t"), note);
            for (v = to + strlen(to); v > to && v[-1] == '\t'; )
                *(char *)--v = 0;
            return 1;
        }
    }
    return 0;
}

// a property with a part of a person's line, for the file: into `to`, "" when the part is empty
void vc_put(char *to, const char *prop, const char *line, int part)
{
    char t[64], *p = t;
    pe_part(line, part, t, sizeof t);
    if (!t[0]) {
        to[0] = 0;
        return;
    }
    strcpy(to, prop);
    to += strlen(to);
    if (part == PE_BORN && t[2] == '-')         // (no year)
        *to++ = '-', *to++ = '-';
    for (; *p; p++) {
        if (*p == ',' || *p == ';' || *p == '\\')
            *to++ = '\\';
        *to++ = *p;
    }
    strcpy(to, "\r\n");
}
#endif
