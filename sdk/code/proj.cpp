// proj.cpp - projects: a directory with a project file in it.
//
//   name.csproj (or .proj)   a C# project, as .NET has it: every .cs file below the directory
//                            belongs to it. tools/lcs.py on the PC builds it.
//   name.cproj               a C++ project, in the same form:
//
//       <Project>
//         <PropertyGroup>
//           <AssemblyName>hello</AssemblyName>     the program (the project file's name if left out)
//           <Main>main.cpp</Main>                  the file the compiler is given; it includes the others
//           <Compiler>cc</Compiler>                cc: here on the CPC; pc: tools/lcc.py on the PC
//           <LinCPCPages>4</LinCPCPages>           the program's private memory, in pages of 256 bytes
//         </PropertyGroup>
//       </Project>
//
// The editor reads those four properties out of the first 767 bytes of the
// file and nothing else of it: what a C# project says beyond the program's
// name is the compiler's business.
#include "code.h"

char wd[PATHLEN];
char pfile[NAMELEN + 1];
char pkind;
char pout[NAMELEN + 1];
char pmain[PATHLEN];
int ppages;
char pwhere;
char stale;
char pargs[40];

int ends_with(const char *name, const char *ext)
{
    int n = strlen(name), e = strlen(ext);
    return n > e && !strcmp(name + n - e, ext);
}

void add_to(int fd, const char *s)
{
    write(fd, s, strlen(s));
}

// <name>value</name> in the project file, whose first bytes are in `scratch`:
// 1 and the value, or 0 and `value` as it was.
int prop(const char *name, char *value, int max)
{
    int n = strlen(name), len;
    char *p = scratch, *q;
    while ((p = strchr(p, '<')) != NULL) {
        p++;
        if (memcmp(p, name, n) || p[n] != '>')
            continue;
        p += n + 1;
        while (*p == ' ')
            p++;
        q = strchr(p, '<');
        if (!q)
            return 0;
        len = q - p;
        while (len > 0 && p[len - 1] == ' ')
            len--;
        if (len == 0)
            return 0;
        if (len >= max)
            len = max - 1;
        memcpy(value, p, len);
        value[len] = 0;
        return 1;
    }
    return 0;
}

void read_project()                     // what the project file `pfile` says
{
    char v[NAMELEN + 1];
    int fd, n = 0;
    char *q;
    pkind = ends_with(pfile, ".cproj") ? 'c' : 's';
    strcpy(pout, pfile);                // the program: the file's name in small letters, unless it says another
    q = pout + strlen(pout);
    while (*q != '.')
        q--;
    *q = 0;
    for (q = pout; *q; q++)
        if (*q >= 'A' && *q <= 'Z')
            *q += 32;
    strcpy(pmain, "main.cpp");
    ppages = 4;
    pwhere = pkind == 'c' ? 'c' : 'p';
    fd = open(pfile, O_RDONLY, 0);
    if (fd >= 0) {
        n = read(fd, scratch, 767);
        close(fd);
    }
    scratch[n > 0 ? n : 0] = 0;
    if (prop("AssemblyName", v, NAMELEN + 1))
        strcpy(pout, v);
    if (pkind == 'c') {
        prop("Main", pmain, PATHLEN);
        if (prop("LinCPCPages", v, 8)) {
            ppages = atoi(v);
            if (ppages < 1 || ppages > 96)
                ppages = 4;
        }
        if (prop("Compiler", v, 8))
            pwhere = strcmp(v, "cc") ? 'p' : 'c';
    } else if (prop("Compiler", v, 8) && !strcmp(v, "csc"))
        pwhere = 'c';                   // C# compiled here, by csc
}

int find_project()                      // the project file of the editor's directory: 1 if it has one
{
    char name[NAMELEN + 2];
    int d = pf_opendir(wd), found = 0;
    pfile[0] = 0;
    pkind = 0;
    if (d < 0)
        return 0;
    while (!found && pf_readdir(d, name) > 0)
        if (ends_with(name, ".csproj") || ends_with(name, ".cproj") || ends_with(name, ".proj")) {
            strcpy(pfile, name);
            found = 1;
        }
    pf_closedir(d);
    if (found)
        read_project();
    return found;
}

static void start_file()                // the file a project is opened with
{
    char name[NAMELEN + 2];
    int d;
    if (pkind == 'c') {
        open_file(pmain);
        return;
    }
    if (pf_filesize("Program.cs") >= 0) {
        open_file("Program.cs");
        return;
    }
    d = pf_opendir(wd);
    if (d >= 0) {
        while (pf_readdir(d, name) > 0)
            if (ends_with(name, ".cs")) {
                pf_closedir(d);
                open_file(name);
                return;
            }
        pf_closedir(d);
    }
    open_file(pfile);
}

// A directory: the project in it. A project file: that project. Another
// file: that file, in its directory (and the project of that directory, if
// there is one). The editor's directory becomes that one.
int open_project(const char *path)
{
    char dir[PATHLEN], name[PATHLEN];
    char *q;
    int k;
    if (strlen(path) >= PATHLEN) {
        strcpy(msg, "That path is too long");
        return 0;
    }
    strcpy(dir, path);
    name[0] = 0;
    k = pf_isdir(dir);
    if (k != 1) {                       // a file, or one that is not there yet: its directory, and its name
        q = dir + strlen(dir);
        while (q > dir && *q != '/')
            q--;
        if (*q == '/') {
            strcpy(name, q + 1);
            if (q == dir)
                q++;
            *q = 0;
        } else {
            strcpy(name, dir);
            dir[0] = 0;
        }
    }
    if (dir[0] && chdir(dir) < 0) {
        report(errno);
        return 0;
    }
    getcwd(wd, PATHLEN);
    stale = 1;
    pargs[0] = 0;
    if (name[0] && ends_with(name, "proj") && k == 0) {
        strcpy(pfile, name);
        read_project();
        start_file();
    } else if (name[0]) {
        find_project();
        open_file(name);
    } else if (find_project())
        start_file();
    else {
        open_file("");
        strcpy(msg, "No project file there. ESC, N makes a project");
        return 0;
    }
    return 1;
}

// A new project: a directory beside the project that is open (or in the
// editor's directory), with a project file and a first source file in it.
void new_project()
{
    char name[12], low[12], dir[PATHLEN + 16];
    int k, i, fd, max;
    char *q;
    cursor(0);
    clear();
    at(0, 0);
    inverse(1);
    outpad(" A new project", cols);
    inverse(0);
    at(2, 0);
    out("   1  C++, compiled here by cc\r\n");
    out("   2  C++, compiled on the PC\r\n");
    out("   3  C#, compiled here by csc\r\n");
    out("   4  C#, compiled on the PC\r\n");
    at(rows - 1, 0);
    out(" 1, 2, 3, 4 or ESC");
    k = key();
    if (k < '1' || k > '4')
        return;
    max = k >= '3' ? 7 : 8;             // (name.csproj and name.cproj are names of 14 characters then)
    name[0] = 0;
    strcpy(msg, "Its name, up to 8 letters and digits: ");
    if (k >= '3')
        msg[17] = '7';
    cursor(1);
    if (!ask(name, max + 1) || !name[0])
        return;
    for (i = 0; name[i]; i++) {
        low[i] = name[i];
        if (name[i] >= 'A' && name[i] <= 'Z')
            low[i] += 32;
        if ((low[i] < 'a' || low[i] > 'z') && (i == 0 || name[i] < '0' || name[i] > '9')) {
            strcpy(msg, "A name is letters and digits, a letter first");
            return;
        }
    }
    low[i] = 0;
    if (!leave_file())
        return;
    strcpy(dir, wd);
    if (pfile[0]) {                     // beside the project that is open
        q = dir + strlen(dir);
        while (q > dir && *q != '/')
            q--;
        if (q == dir)
            q++;
        *q = 0;
    }
    if (strlen(dir) + strlen(name) + 2 > PATHLEN) {
        strcpy(msg, "That path is too long");
        return;
    }
    if (dir[1])
        strcat(dir, "/");
    strcat(dir, name);
    if (pf_mkdir(dir) < 0 || chdir(dir) < 0) {
        report(errno);
        return;
    }
    getcwd(wd, PATHLEN);
    strcpy(pfile, name);
    strcat(pfile, k >= '3' ? ".csproj" : ".cproj");
    fd = open(pfile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (k >= '3') {
        add_to(fd, "<Project Sdk=\"Microsoft.NET.Sdk\">\n  <PropertyGroup>\n    <OutputType>Exe</OutputType>\n");
        add_to(fd, "    <TargetFramework>net10.0</TargetFramework>\n    <AssemblyName>");
        add_to(fd, low);
        add_to(fd, "</AssemblyName>\n    <LinCPCPages>24</LinCPCPages>\n");
        if (k == '3')
            add_to(fd, "    <Compiler>csc</Compiler>\n");
        add_to(fd, "  </PropertyGroup>\n</Project>\n");
    } else {
        add_to(fd, "<Project>\n  <PropertyGroup>\n    <AssemblyName>");
        add_to(fd, low);
        add_to(fd, "</AssemblyName>\n    <Main>main.cpp</Main>\n    <Compiler>");
        add_to(fd, k == '1' ? "cc" : "pc");
        add_to(fd, "</Compiler>\n    <LinCPCPages>4</LinCPCPages>\n  </PropertyGroup>\n</Project>\n");
    }
    close(fd);
    fd = open(k >= '3' ? "Program.cs" : "main.cpp", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (k >= '3') {
        add_to(fd, "using System;\n\nConsole.WriteLine(\"Hello from ");
        add_to(fd, name);
        add_to(fd, "!\");\n");
    } else {
        add_to(fd, "// ");
        add_to(fd, low);
        add_to(fd, ": a program for LinCPC\n#include <stdio.h>\n\nint main(int argc, char **argv)\n{\n    printf(\"Hello from ");
        add_to(fd, name);
        add_to(fd, "!\\n\");\n    return 0;\n}\n");
    }
    close(fd);
    read_project();
    stale = 1;
    pargs[0] = 0;
    start_file();
    strcpy(msg, "A new project. CTRL+B builds it, CTRL+R runs it");
}

// What a build makes of the file that is edited when there is no project:
// a C or C++ file is compiled here, a C# file on the PC. 0: nothing to build.
int target()
{
    char *p, *q;
    if (pkind)
        return 1;
    if (ends_with(fname, ".cpp") || ends_with(fname, ".c") || ends_with(fname, ".asm"))
        pwhere = 'c';
    else if (ends_with(fname, ".cs"))
        pwhere = pf_filesize("/usr/bin/csc") >= 0 ? 'c' : 'p';     // here if csc is installed
    else
        return 0;
    strcpy(pmain, fname);
    ppages = 4;
    p = fname + strlen(fname);
    while (p > fname && p[-1] != '/')
        p--;
    q = pout;
    while (*p != '.' && q < pout + NAMELEN)
        *q++ = *p++;
    *q = 0;
    return 1;
}
