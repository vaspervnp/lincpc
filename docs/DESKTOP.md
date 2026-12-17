# The desktop: windows on LinCPC

`startx` turns the console into a graphical desktop in the spirit of SymbOS: Mode 1, a taskbar with a start menu and a clock, windows with a title bar that programs open, and a mouse pointer. It needs a RAM expansion of 1MB or more. The design, and what is still to come, is in [desktop.md](../desktop.md).

It is the package `desk`: `cpk install desk`, as root. Installing it loads the desktop's kernel module at once, and `/etc/rc` loads it at every boot (`desk -k`; a system older than the desktop gets that line in its `/etc/rc` the first time).

```
cpc@lincpc:/home/cpc$ startx
```

## On the screen

- **The taskbar** at the bottom: `LinCPC` opens the start menu, each window has a button (black: the one in front), and on the right a small map of the desktop and the clock.
- **The start menu**: the programs installed for the desktop (`/usr/share/desk/apps`, in the order of their names): **About this CPC** (the system, its memory, how long it has been up), **Files**, **Hello** (the example), **Notepad**, **Settings**, **Tasks** (what runs, and End for the one chosen), **Terminal**, **Apps**, and **Leave the desktop**, which ends it: every program is told, and the console comes back in Mode 2, where the shell that ran `startx` goes on.
- **Terminal** (`deskterm`): your shell in a window of 80x24, with everything a console has: line editing, cursor keys, CTRL+C, `edit`, `top`. `exit` closes the window; its `x` hangs up what still runs in it. `deskterm program arguments` runs another program in one.
- **Notepad** (`desknote [file]`): a text file of up to 3000 bytes. Type into the page; RETURN makes a new line, DEL rubs out the character before the cursor, CLR the one under it, the cursor keys move, a click puts the cursor there. The field at the top holds the file's name (from your home directory unless it starts with `/`): RETURN there opens it. The **File** menu: New, Open (type the name, RETURN), Save (CTRL+S too; with no name it asks for one), Quit (twice, if the text was not saved).
- **Apps** (`deskapps`, plan item 89): the packages of LinCPC, for the terminal and for the desktop, over `cpk`. The list is what the sources of `/etc/cpk/sources` offer and what is installed: each package with a window icon when it has programs of the desktop, a terminal icon when it has programs of the terminal, both when it has both (the `B` lines of INDEX, a program each; an older INDEX: its `K` line), its version, a check and `here` when it is installed (an arrow and `update` when the source has a newer one), and its description; below the list the chosen one's whole description, then its programs, each with the icon of its kind (plan item 93). **Refresh** runs `cpk update`, **Install** and **Remove** the chosen package, or all that are marked (a click on a line's box `[ ]`, or SPACE, marks it; Install also updates a package installed; plan item 108), **Upgrade all** `cpk upgrade`; **Show** cycles through All, Terminal (the packages with programs of the terminal), Desktop (those with programs of the desktop), Installed. cpk runs on a remote terminal of yours, as Terminal runs the shell, and what it says shows at the bottom; as root it runs as it is, otherwise through `sudo`, whose password you type into the window. A desktop program installed puts its entry into the start menu at once. While cpk works the pointer is an hourglass.
- **HellenDB Workbench** (the package `workbench`): HellenDB's databases, tables and SQL in a window ([HELLENDB.md](HELLENDB.md), section 3a).
- **Markdown** (`deskmd [file]`, the package `markdown`): a Markdown (`.md`) file of up to 2600 bytes (what leaves it room beside the desktop and Files), typed as in Notepad (the same keys, the same File menu). CTRL+P, or **View**, Page, shows the page as it reads: the marks are gone, `# heading` is pale yellow on blue across the page, `## heading` blue and underlined, `###` and on blue; `**strong**` and `__strong__` blue, `*em*` and `_em_` orange, `` `code` `` and blocks between ```` ``` ```` lines black on orange, `[text](url)` and `<url>` underlined, `- * +` items with a bullet and `1.` items wrapped under their text, `> quotes` with a bar, `---` a rule, `\*` a mark as it is. Each line of the file starts a line on the page; a long one wraps at a space. The cursor keys, SPACE and the scroll bar move the page; RETURN, CTRL+P or a click go back to the text, at the line the page was at. Files opens `.md` files in it when it is installed.
- **Files** (`deskfiles [directory]`): the directory, directories first with a folder icon and a `/`, files with a file icon and their size, a scroll bar beside them. A click chooses a line, a second click (or Open, or RETURN) opens it: a directory is shown, a file opens in Notepad. Parent goes up (DEL too), Home to your home; the cursor keys move the choice.
- **Windows**: click one to bring it to the front, drag its title bar to move it, `x` on the right asks its program to close it. A window may have a menu bar under its title: a click on a title drops its menu, a click on an item chooses it, a click anywhere else closes it.
- **The pointer**: the SYMBiFACE II's mouse, or the cursor keys and the joystick; the left button, COPY or fire click. It moves at every frame, 50 times a second, by what the mouse moved meanwhile (with a program running beside the desktop, now and then a frame later). A click is not lost when the desktop is busy drawing: the kernel remembers that the button went down.
- **The keyboard** goes to the window in front: into its field, if it has one (a click on another field moves it there; DEL rubs out, RETURN hands the text to the program), else to its program. ESC closes the start menu.
- **A desktop larger than the screen**: 640×300, twice as wide and one and a half times as high. Push the pointer against an edge and it scrolls, 16 pixels across or 12 lines down a step; windows stay where they were put on it. **Settings** chooses it (it counts from the next `startx`; `desk -s` too).
- CTRL+f1 … f6 still switch consoles; coming back shows the desktop as it was.

**Settings** writes `~/.deskrc`: the desktop's size, the scroll step (16, 32 or 64 pixels across; 12, 24 or 48 lines down), and the four colours: the inside of windows, the text, the active title bar and the desktop, each one of the CPC's 27. The colours and the step change at once when it saves.

```
size large
pens 25 0 15 2
step 16
```

The whole desktop is kept as a picture in memory (three whole 16K banks for the larger one), so scrolling, coming back from a console and a menu that closes copy it, they do not draw it again. Each window has a picture of its own too, while there is room: up to four more banks, as many as leave 256K of RAM free (all four with 1MB). A window is drawn into its own picture, and the desktop's picture is made of copies of the windows' pictures, so bringing a window to the front or moving it copies, it does not draw. A window larger than a bank (16128 bytes: 80 columns by 200 lines, say), or one whose picture had to give way to a window in front when the banks were full, is drawn from its description as before.

## A program with windows

`sdk/include/desk.h` (C++, for `lcc`; not in the programs of `cc`):

```cpp
#include <desk.h>
int main() {
    if (desk_open() < 0) return 1;                  // no desktop runs
    int w = win_new("Hello", 20, 30, 34, 50);       // title, x, y, width, height
    int lab = ctl_label(w, 2, 6, "Hello from LinCPC");
    int ok = ctl_button(w, 18, 24, 12, "OK");       // x, y, width, its text
    win_show(w);
    struct DeskEvent e;
    while (desk_event(&e, -1) > 0)                  // waits; -1 when the desktop ends
        if (e.kind == EV_CLOSE || (e.kind == EV_CLICK && e.ctl == ok)) break;
    win_close(w);
    desk_close();
    return 0;
}
```

**Icons and scroll bars.** The desktop has 20 icons of 8x7 pixels in its four pens (`ICON_UP`, `ICON_DOWN`, `ICON_LEFT`, `ICON_RIGHT`, `ICON_CLOSE`, `ICON_FOLDER`, `ICON_FILE`, `ICON_TERMINAL`, `ICON_NOTEPAD`, `ICON_SETTINGS`, `ICON_TASKS`, `ICON_INFO`, `ICON_HELLO`, `ICON_OK`, `ICON_WARN`, `ICON_DISK`, `ICON_HOME`, `ICON_LEAVE`, `ICON_WINDOW`, `ICON_PLAY`; drawn in `tools/mkicons.py`). It uses them itself: the close box, the arrows of scroll bars, the start menu (a third line in a program's file in `/usr/share/desk/apps` names its icon: `terminal`, `folder`, `info` ...). A program shows one with `ctl_icon(win, x, y, icon)` (a click is `EV_CLICK`), or puts `icon_char(icon)` into the text of a grid (two cells wide: a space after it) or first in a list's line. `ctl_scroll(win, x, y, h)` is a scroll bar, 2 columns wide: its arrows and its track give `EV_SCROLL` with `e.key` `SCROLL_UP`, `SCROLL_DOWN`, `SCROLL_PAGEUP` or `SCROLL_PAGEDOWN`; the program moves and says where it is with `scroll_set(win, bar, top, total, shown)`, which places the thumb. A list with more lines than it shows has a scroll bar of its own, which the desktop works by itself (the arrows a line, the track a page). Notepad and Files have one.

Other controls: `ctl_grid(win, x, y, cols, rows)`, cells of text the program writes (80x25 at most, six on the desktop at once; cells of 4x7 pixels): `grid_put(win, grid, row, col, text)` (56 characters a call; bit 7 of a character is inverse video), `grid_cursor` (row -1: none), `grid_mark` (a row shown chosen, -1: none), `grid_scroll(win, grid, n)` (up n rows) and `grid_clear`; a click on it gives `EV_GRID` (`e.key` the row, `e.col` the column). `ctl_sgrid` makes one whose cells have styles too (desk 2.0; it takes two of the six): `grid_style(win, grid, row, col, styles, n)`, a byte a cell, `GA_PLAIN`, `GA_STRONG` (blue), `GA_EM` (orange), `GA_CODE` (black on orange), `GA_HEAD` (pale yellow on blue), each `+ GA_LINE` for a line under it; `grid_put` makes what it writes plain again, and the keys typed in its window come to the program (`EV_KEY`: `e.text` holds all the keys of the turn; a cursor key is `ESC [ A`, `B`, `C` or `D`). `win_menu(win, "File|Open|Save|Quit")` gives the window a menu (four at most, before `win_show`): a choice is `EV_MENU`, `e.ctl` the menu (0 the first), `e.key` the item. `win_keys(win, field)` sends what is typed to a field, `win_keys(win, 0)` to the program. `desk_join(pages)` is `desk_open` with a larger mailbox (each page four messages): a program that gets many keys wants 2. `ctl_field(win, x, y, w, text)`, a line to type in (32 characters; RETURN gives `EV_ENTER` with its text in `e.text`), and `ctl_list(win, x, y, w, rows)`, lines to choose from (24 at most, filled with `list_add` and emptied with `list_clear`; a click gives `EV_SELECT` with the line in `e.key`; arrows on its right scroll it when there are more lines than rows). A key typed in a window without a field comes as `EV_KEY` (`e.key`). `desk_reload()` has the desktop read `~/.deskrc` again. `desk_busy(1)` makes the pointer an hourglass while the program is at work, `desk_busy(0)` an arrow again (it is cleared too when the program ends; the desktop shows it also from a start in the menu until the program's window is there; plan item 107). A window holds 10 controls.

Places and widths are in columns of 4 pixels across (a character of the desktop's 4×8 font) and in lines down; a window's controls are placed from under its title bar, and a window first appears where the screen is on the desktop. The program does not draw: it says what its window holds (`ctl_label`, `ctl_button`, `ctl_text` to change a text), and the desktop draws it, presses its buttons and draws it again whenever needed. What comes back is what happened: `EV_CLICK` (`e.ctl` of `e.win`), `EV_CLOSE` (the window's `x`), and `EV_QUIT` when the desktop ends. `sdk/desk/hello.cpp` is the example (`deskhello`); `about.cpp`, `settings.cpp`, `tasks.cpp`, `term.cpp`, `notepad.cpp` and `files.cpp` beside it are the desktop's own programs.

**From C#**: `using LinCPC.Desktop;` ([CSHARP.md](CSHARP.md), section 5) has the same in C#'s manner: `Desk.Open()`, `new Window(title, x, y, width, height)` with `Label`, `Button`, `Field`, `List`, `Grid`, `IconAt`, `ScrollBar` (`SetScroll`, `EventKind.Scroll` with `Scrolling.Up` ...) and `Menu`, `Desk.IconChar(Icon.Folder)` for an icon in a text, `Show()`, and `Desk.Wait()`, which gives an `Event` (`Kind`, `Window`, `Control`, `Key`, `Column`, `Text`). `sdk/desk/hellocs.cs` is the example (`deskhellocs`, from Terminal); it uses all of the library.

```csharp
using LinCPC.Desktop;

if (!Desk.Open()) return;
var w = new Window("Hello", 20, 30, 34, 50);
int ok = w.Button(18, 24, 12, "OK");
w.Label(2, 6, "Hello from C#");
w.Show();
for (;;)
{
    Event e = Desk.Wait();
    if (e.Kind == EventKind.Quit || e.Kind == EventKind.Close) break;
    if (e.Kind == EventKind.Click && e.Control == ok) break;
}
w.Close();
Desk.Close();
```

A program appears in the start menu through a file in `/usr/share/desk/apps`: its name on the first line, the program and its arguments on the second.

## How it works

- **The kernel's desktop module** (`src/desk/kmod.asm`, system call 61): mailboxes for messages of up to 62 bytes between the desktop and its programs, and whole banks for the desktop's picture, one more, the text bank, for what grids and menus hold, and up to four for the windows' own pictures (eight in all). It is loaded like the language module, into pages of the pool, so a machine without it loses nothing.
- **Memory**: `desk` takes 86 of the 127 pages that all processes share (21K: its tables, the bands it draws in, its stack); each program on the desktop 8 to 26 more (Notepad the most, Terminal 14 and the shell in it). So a handful of programs run on it at once.
- **Terminal** runs the shell on a remote terminal of yours (`ptyopen` in `unistd.h`: a pts with no screen of its own, the kind `telnetd` serves), reads what programs write to it (`ptyread`) and types the keys into it (`ioctl(fd, TIOCSTI, c)`); it keeps the 80x24 cells and the ANSI sequences of the consoles, and sends the desktop only the columns of each row that changed, and a scroll as one message. While output streams in it sends what changed five times a second, rows and scrolls taken together, and at once when the output stops or a key comes.
- **`desk`**, the display server (`sdk/desk/desk.cpp`): holds the screen (`gfx`), reads the mouse (`GFX_MOUSE`, `gfx_mouse` in `gfx.h`) and the keys, draws everything into the picture in bands built in its memory, and copies what the screen shows to it with its own routines (`sdk/desk/pic.asm`), which run from its memory in HIGH because the picture, the screen and its own code are all seen through the same window.
- **What makes it quick** (plan items 100 and 101, measured in the 1MB emulator): the main loop of `desk` does next to nothing when nothing happened (it looked at every window's changes and at ten keys at every turn: 70% of the machine, and a pointer that moved every other frame); a change inside a window that nothing covers is drawn into the band and goes straight to the pictures and the screen, without the desktop's dots and the windows under it; a grid in such a window that scrolls moves its pixels (`copy` of `pic.asm`, bank to bank) and draws only the rows that came in, and the window's own picture is drawn again only when something is to be copied from it. Then a second round: a grid's glyphs come ready drawn for its pens (`ctext` of `pic.asm`, 7 bytes a character copied instead of the font turned into pixels a row at a time), the scan for icons is done only in a grid that has had any, Terminal turns its rows round on a scroll instead of moving the screen, and the kernel's scheduler steps through the process table instead of working out every slot's place (an eighth of a busy machine). 240 lines of `cat` in Terminal: 28.5 s, against more than 60 before the first round (on a console, without the desktop: 8.5 s). A third round (plan item 106): `desk` sleeps up to three jiffies while nothing happens and the mouse wakes it at once (the desktop's module keeps the channel it sleeps on in LOW's `in_wake`, and the kernel's mouse code wakes it), Terminal looks five times a second for output once it has been quiet, and the mouse is read between messages and between the controls drawn again, so the pointer moves while a Terminal prints. An idle desktop with a Terminal leaves 77% of the machine free (it was about half).
- **Messages are not lost**: a program whose message finds the desktop's mailbox full tries again for up to 10 seconds (it was one, and a Terminal showed empty rows where lines had gone while the desktop drew); keys for a program whose mailbox is full wait for the desktop's next turn.
- **`startx`** (`sdk/desk/startx.cpp`) checks the memory, runs `desk` and gives the picture's banks back after it, also if it crashed.

## Testing it

`make test-apps` checks Apps over a repository on the test's disc: its list with the icons of the kinds, a package's programs with theirs, Refresh, Install, Show, Remove, the hourglass while cpk works, two packages marked and installed at once and one marked and removed, and a desktop program's entry in the start menu once installed.

`make test-desk` (on a 1MB emulator, `build/cpcemu1m`, which `tools/cpcemu576.sh 1m` builds): the module, `startx`, the start menu, a program's window and a click on its button, typing into its field, scrolling the larger desktop and back, Tasks and a line chosen in its list, Settings saving `~/.deskrc`, About closed by a key, the start menu's icons (byte for byte), a command in Terminal and `exit`, typing into Notepad, its File menu and Save, Files listing the home directory and opening the saved file in Notepad, a C# program started in Terminal (its window, a click, a field, an icon control, its menu, a list's scroll bar, a scroll bar control), Files' icons, Leave the desktop, and the memory free again. The grids' text is read back from the screen with the desktop's font. The headless emulator has no mouse: the test writes what the mouse would give into the kernel's variables.
