// story.cpp - text adventures: an interpreter for the story files of Infocom's Z-machine (plan item 250)
//
//      story file.z5               versions 3, 4, 5, 7 and 8, as Infocom's games are, and those of Inform's writers
//      story -s 12 file            a seed for its dice: the same game each time
//      story                       the stories there are here and in /usr/share/story
//      ... with its output to a file or a pipe: the text alone, with no screen
//
// A story is a program for a machine that was never built: 64K that it can write to or look up words in, and up to 512K of
// code and texts. It does not fit in a program's memory here, so it is read from its file in blocks of 256 bytes as they are
// needed, and those that were not asked for lately make room for others (fault). What the story writes (its "dynamic"
// memory: where things are, what has happened) stays in memory, or, where that is too large, goes to a file of /tmp.
//
// zcore.asm is the same machine's commonest steps in assembly, which zmachine.h calls: see there for what it gains.
//
//      tools/lcc.py sdk/story/story.cpp -o STORY -I build/story --pages 110
#include "../utils/out.h"

#ifdef __LINCPC__
#define s16 int
#define u16 unsigned
#else
#define s16 short
#define u16 unsigned short
#include "../../tests/story/pc.h"
#endif
#pragma everypart blk rb rw nb low_of

int g_ver;                              // the story's version
const char *g_path;                     // its file
int g_over;                             // 1: it has ended

#include "zscreen.h"
#include "zmemory.h"
#include "zmachine.h"
#include "ztext.h"
#include "zsave.h"
#include "zsteps.h"

int is_story(const char *n)             // by the end of its name
{
    int k = strlen(n);
    return k > 3 && n[k - 3] == '.' && (n[k - 2] | 32) == 'z' && n[k - 1] >= '3' && n[k - 1] <= '8' && n[k - 1] != '6';
}

int list_of(const char *dir)            // the stories of a directory: how many
{
    char n[20];
    int d = opendir(dir), k = 0;
    while (d >= 0 && readdir(d, n))
        if (is_story(n)) {
            o_text("  ");
            o_text(dir);
            if (dir[strlen(dir) - 1] != '/')
                o_text("/");
            o_text(n);
            o_text("\n");
            k++;
        }
    if (d >= 0)
        close(d);
    return k;
}

int main(int argc, char **argv)
{
    int seed = 0;
    for (int k = 1; k < argc; k++)
        if (!strcmp(argv[k], "-s") && k + 1 < argc)
            seed = atoi(argv[++k]);
        else
            g_path = argv[k];
    if (!g_path) {
        o_text("story file      plays a story file (.z3 to .z8)\n");
        if (!(list_of(".") + list_of("/usr/share/story")))
            o_text("There are none here, nor in /usr/share/story.\n");
        o_flush();
        return 1;
    }
    screen_open();
    if (story_open()) {
        machine_open(seed);
        run();
    }
    screen_close();
    memory_close();
    if (v_undo[0])
        unlink(v_undo);
    return g_bad;
}
