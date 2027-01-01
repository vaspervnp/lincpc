// settings.cpp - the desktop's Settings (plan item 87): ~/.deskrc
//
//      on the PC:   tools/lcc.py sdk/desk/settings.cpp -o DESKSET --pages 10
//
// The four pens, which of them is the background (black, the text's, unless chosen), and the
// screen's mode: Mode 1, 80 columns, Mode 0, 40 columns of pixels twice as wide (plan item 170),
// or Mode 2, 80 columns in two colours with letters of eight pixels (plan item 171). Each of the
// four desktops has its own mode (plan item 177): the button is for the desktop Settings was
// started on, which /tmp/.deskmode names (the desktop writes it), and ~/.deskrc has
// "mode a b c d". And the sound of the desktop's start (plan item 180: "sound N", jingle.h): a click
// on its button is the next one, played at once; "desksettings -s", which startx runs, plays the one
// saved and ends. "Desktop at boot" (plan item 185) is the system's and root's to change: the file
// /etc/deskboot, with which the first console asks for the user on the screen itself (desklogin).
// Save writes ~/.deskrc and tells the desktop, which takes them at once. (The desktop is the
// screen's size: the "size" and "step" of a larger one, before plan item 115, are left out when it
// writes the file.) The window is 38 columns wide: it has to fit the 40 of Mode 0, to leave it.
#include <stdio.h>
#include <desk.h>
#include "util.h"
#include "jingle.h"                     // the sounds of the desktop's start (plan item 180)

const char *g_col[27] = {"Black", "Blue", "Bright blue", "Red", "Magenta", "Mauve", "Bright red",
    "Purple", "Br. magenta", "Green", "Cyan", "Sky blue", "Yellow", "White", "Pastel blue", "Orange",
    "Pink", "Pastel mag.", "Br. green", "Sea green", "Bright cyan", "Lime", "Pastel green",
    "Pastel cyan", "Br. yellow", "Pastel yel.", "Bright white"};
const char *g_what[4] = {"Windows", "Text", "Active", "Titles, blue"};
int g_pen[4] = {25, 0, 15, 2};
int g_bg = 1;                           // the pen behind the windows: the text's (black)
int g_mode[4] = {1, 1, 1, 1};           // each desktop's screen mode: 0, 1 or 2
int g_desk;                             // the desktop this is about, 0-3
int g_sound;                            // the tune startx plays as the desktop starts: 0 none, 1-4
int g_boot;                             // the desktop's login at boot (plan item 185): /etc/deskboot is there
int g_lang;                             // the menus' language: 0 English, then the files of LANGS (plan item 248)
char g_lng[6][3];                       // their names, "el"
int g_nlang = 1;
const char *LANGS = "/usr/share/desk/lang";
const char *BOOT = "/etc/deskboot";
char g_rc[64], g_rest[80];              // lines of ~/.deskrc that are another program's (Screen): they stay

int num(const char *p)
{
    while (*p == ' ')
        p++;
    return atoi(p);
}

void load(const char *file)
{
    char b[160];
    int fd = open(file, O_RDONLY, 0);
    int n = fd < 0 ? 0 : read(fd, b, 159);
    if (fd >= 0)
        close(fd);
    b[n > 0 ? n : 0] = 0;
    for (char *l = b; *l;) {
        char *e = strchr(l, '\n');
        if (e)
            *e = 0;
        if (!memcmp(l, "saver ", 6) || !memcmp(l, "saving ", 7) || !memcmp(l, "reopen ", 7) || !memcmp(l, "wall ", 5)) {
            if (strlen(g_rest) + strlen(l) < 78) {
                strcat(g_rest, l);
                strcat(g_rest, "\n");
            }
        } else if (!memcmp(l, "background ", 11))
            g_bg = num(l + 11) & 3;
        else if (!memcmp(l, "sound ", 6)) {
            g_sound = num(l + 6);
            if (g_sound < 0 || g_sound > NJINGLE)
                g_sound = 0;
        }
        else if (!memcmp(l, "lang ", 5)) {
            for (int k = 1; k < g_nlang; k++)
                if (!memcmp(l + 5, g_lng[k], 2))
                    g_lang = k;
        } else if (!memcmp(l, "desk ", 5))        // (/tmp/.deskmode's: the desktop on the screen)
            g_desk = (num(l + 5) - 1) & 3;
        else if (!memcmp(l, "mode ", 5)) {      // (one number: all four desktops in it)
            char *p = l + 5;
            int v = 1;
            for (int k = 0; k < 4; k++) {
                while (*p == ' ')
                    p++;
                if (*p >= '0' && *p <= '2')
                    v = *p - '0';
                g_mode[k] = v;
                while (*p >= '0' && *p <= '9')
                    p++;
            }
        } else if (!memcmp(l, "pens ", 5)) {
            char *p = l + 5;
            for (int k = 0; k < 4 && *p; k++) {
                int v = num(p);
                if (v >= 0 && v <= 26)
                    g_pen[k] = v;
                while (*p == ' ')
                    p++;
                while (*p >= '0' && *p <= '9')
                    p++;
            }
        }
        if (!e)
            break;
        l = e + 1;
    }
}

int save()
{
    char t[64];
    int fd = open(g_rc, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return -1;
    strcpy(t, "pens");
    for (int k = 0; k < 4; k++) {
        strcat(t, " ");
        u_num(t, g_pen[k]);
    }
    strcat(t, "\nbackground ");
    u_num(t, g_bg);
    strcat(t, "\nmode");
    for (int k = 0; k < 4; k++) {
        strcat(t, " ");
        u_num(t, g_mode[k]);
    }
    strcat(t, "\nsound ");
    u_num(t, g_sound);
    if (g_lang) {
        strcat(t, "\nlang ");
        strcat(t, g_lng[g_lang]);
    }
    strcat(t, "\n");
    write(fd, t, strlen(t));
    write(fd, g_rest, strlen(g_rest));
    close(fd);
    return 0;
}

void bg_text(char *t)                  // the background: the colour of one of the four
{
    strcpy(t, "Background: ");
    strcat(t, g_col[g_pen[g_bg]]);
}

void mode_text(char *t)                 // (a button's text: 32 characters)
{
    int m = g_mode[g_desk];
    strcpy(t, "Desktop 1: ");
    t[8] += g_desk;
    strcat(t, m == 0 ? "Mode 0, 40 columns" : m == 1 ? "Mode 1, 80 columns" : "Mode 2, black/white");
}

void boot_text(char *t)
{
    strcpy(t, "Desktop at boot: ");
    strcat(t, g_boot ? "on" : "off");
}

// The desktop's login at boot is the system's, not a user's: a file of /etc that root makes or
// takes away (`desk -k`, which /etc/rc runs at boot, looks for it). 0, or -1: not root's to do.
int boot_save()
{
    int fd = open(BOOT, O_RDONLY, 0), has = fd >= 0;
    if (has)
        close(fd);
    if (has == g_boot)
        return 0;
    if (!g_boot)
        return unlink(BOOT) < 0 ? -1 : 0;
    fd = open(BOOT, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return -1;
    write(fd, "1\n", 2);
    close(fd);
    return 0;
}

void sound_text(char *t)
{
    strcpy(t, "Sound at start: ");
    strcat(t, jingle_name[g_sound]);
}

void pen_text(char *t, int k)
{
    strcpy(t, g_what[k]);
    strcat(t, ": ");
    strcat(t, g_col[g_pen[k]]);
}

const char *lang_name(int k) { return !k ? "English" : !strcmp(g_lng[k], "el") ? "Greek" : g_lng[k]; }

void languages()                        // which there are
{
    char n[20];
    int d = opendir(LANGS);
    while (d >= 0 && g_nlang < 6 && readdir(d, n))
        if (strlen(n) == 2 && n[0] != '.')
            strcpy(g_lng[g_nlang++], n);
    if (d >= 0)
        close(d);
}

int main(int argc, char **argv)
{
    languages();
    u_home(g_rc);
    strcat(g_rc, "/.deskrc");
    load(g_rc);
    if (argc > 1 && !strcmp(argv[1], "-s")) {   // desksettings -s: the tune of the desktop's start,
        if (g_sound) {                          // for startx, which runs this as the desktop loads
            jingle_play(g_sound);               // (no window: no desktop is needed, or there yet)
            for (int t = 0; t < 250 && !jingle_over(); t++)
                msleep(20);
            snd_close();
        }
        return 0;
    }
    if (desk_open() < 0) {
        printf("settings: no desktop runs (startx)\n");
        return 1;
    }
    int own[4];                         // (which desktop: /tmp/.deskmode's "mode" is that one's alone)
    for (int k = 0; k < 4; k++)
        own[k] = g_mode[k];
    load("/tmp/.deskmode");
    for (int k = 0; k < 4; k++)
        g_mode[k] = own[k];
    int bfd = open(BOOT, O_RDONLY, 0);
    g_boot = bfd >= 0;
    if (g_boot)
        close(bfd);
    // (a window holds 10 controls: each button says what it is, and the line beside Save says
    // how they work until it has something else to say)
    int w = win_new("Settings", 16, 12, 38, 122);
    char t[40];
    boot_text(t);
    int boot = ctl_button(w, 2, 1, 34, t);      // (the system's; the rest, under it, is the user's)
    int pen[4];
    for (int k = 0; k < 4; k++) {
        pen_text(t, k);
        pen[k] = ctl_button(w, 2, 14 + 12 * k, 34, t);
    }
    bg_text(t);
    int bg = ctl_button(w, 2, 64, 34, t);
    mode_text(t);
    int mode = ctl_button(w, 2, 76, 34, t);
    sound_text(t);
    int sound = ctl_button(w, 2, 88, 34, t);
    int was = g_lang;
    int msg = ctl_label(w, 2, 106, "A click: the next one");
    int ok = ctl_button(w, 26, 104, 10, "Save");
    char m[60];                         // (the languages: a menu, for the window has its ten controls)
    strcpy(m, "Language");
    for (int k = 0; k < g_nlang; k++) {
        strcat(m, "|");
        strcat(m, lang_name(k));
    }
    win_menu(w, m);
    win_show(w);
    struct DeskEvent e;
    int playing = 0, got;               // playing: a tune is heard, and the sound is this program's
    while ((got = desk_event(&e, playing ? 5 : -1)) >= 0) {
        if (playing && jingle_over()) { // (given back: a game wants it)
            snd_close();
            playing = 0;
        }
        if (!got)
            continue;
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_MENU) {
            g_lang = e.key;
            ctl_text(w, msg, g_nlang == 1 ? "cpk install desk-el" : lang_name(g_lang));
        }
        if (e.kind != EV_CLICK)
            continue;
        if (e.ctl == boot) {
            g_boot = !g_boot;
            boot_text(t);
            ctl_text(w, boot, t);
        } else if (e.ctl == sound) {    // the next one, and how it sounds
            g_sound = (g_sound + 1) % (NJINGLE + 1);
            sound_text(t);
            ctl_text(w, sound, t);
            snd_stop(3);
            jingle_play(g_sound);
            playing = g_sound != 0;
            if (!playing)
                snd_close();
        } else if (e.ctl == bg) {
            g_bg = (g_bg + 1) & 3;
            bg_text(t);
            ctl_text(w, bg, t);
        } else if (e.ctl == mode) {
            g_mode[g_desk] = g_mode[g_desk] == 1 ? 0 : g_mode[g_desk] == 0 ? 2 : 1;      // 1, 0, 2
            mode_text(t);
            ctl_text(w, mode, t);
        } else if (e.ctl == ok) {
            if (save() < 0)
                ctl_text(w, msg, "Cannot write ~/.deskrc");
            else {
                desk_reload();
                if (boot_save() < 0) {  // (the rest is saved; this one is as it was)
                    g_boot = !g_boot;
                    boot_text(t);
                    ctl_text(w, boot, t);
                    ctl_text(w, msg, "Saved; boot: root's");
                } else                  // (the words are read when the desktop starts)
                    ctl_text(w, msg, g_lang == was ? "Saved" : "Saved: startx again");
            }
        } else
            for (int k = 0; k < 4; k++)
                if (e.ctl == pen[k]) {
                    g_pen[k] = (g_pen[k] + 1) % 27;
                    pen_text(t, k);
                    ctl_text(w, pen[k], t);
                    if (k == g_bg) {    // (the background is that colour too)
                        bg_text(t);
                        ctl_text(w, bg, t);
                    }
                }
    }
    win_close(w);
    desk_close();
    return 0;
}
