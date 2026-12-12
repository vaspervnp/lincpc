// code.cpp - code: an editor for C++ and C# projects.
//
//      code                    the project of this directory, or an empty text
//      code directory          the project in that directory
//      code name.csproj        that project (.csproj, .proj: C#; .cproj: C++)
//      code file               that file, with the project of its directory if there is one
//
// It edits the files of a project, makes new projects, builds them and runs
// the program: a C++ project here on the CPC with cc, or on the PC; a C#
// project on the PC, for which `rbuild` sends it to tools/rbuildd.py. ESC
// shows the commands. docs/CODE.md tells the whole story.
//
//      on LinCPC:  tools/lcc.py sdk/code/code.cpp -o CODE --pages 32
//      on Linux:   g++ -funsigned-char -o code sdk/code/code.cpp     (to try it in a terminal)
//
// This file is the whole program for the compiler: it takes the others in.
#include "code.h"
#ifdef __LINCPC__
#include "pf_lincpc.cpp"
#else
#include "pf_linux.cpp"
#endif
#include "text.cpp"
#include "screen.cpp"
#include "edit.cpp"
#include "ui.cpp"
#include "proj.cpp"
#include "build.cpp"

int main(int argc, char **argv)
{
    pf_size(&cols, &rows);
    if (cols < 30 || rows < 8) {
        puts("code: the terminal is too small");
        return 1;
    }
    H = rows - 2;
    text.init();
    getcwd(wd, PATHLEN);
    pf_tty(1);
    if (argc >= 3 && !strcmp(argv[1], "-r")) {  // back from a build or a run
        find_project();
        resume(argv[2], argc > 3 ? atoi(argv[3]) : 1);
    } else if (argc >= 2)
        open_project(argv[1]);
    else if (!open_project(wd))
        strcpy(msg, "ESC shows the commands: N makes a project, P opens one, O lists the files");
    edit();
    text.done();
    unlink(tmpname('c'));
    unlink(tmpname('l'));
    unlink(tmpname('s'));
    unlink(tmpname('j'));
    clear();
    at(0, 0);
    cursor(1);
    oflush();
    pf_tty(0);
    return 0;
}
