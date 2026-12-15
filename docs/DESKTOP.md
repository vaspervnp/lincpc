# The desktop: windows on LinCPC

`startx` turns the console into a graphical desktop in the spirit of SymbOS: Mode 1, a taskbar with a start menu and a clock, windows with a title bar that programs open, and a mouse pointer. It needs a RAM expansion of 1MB or more. The design, and what is still to come, is in [desktop.md](../desktop.md).

It is the package `desk`: `cpk install desk`, as root. Installing it loads the desktop's kernel module at once, and `/etc/rc` loads it at every boot (`desk -k`; a system older than the desktop gets that line in its `/etc/rc` the first time).

```
cpc@lincpc:/home/cpc$ startx
```

## On the screen

- **The taskbar** at the bottom: `LinCPC` opens the start menu, each window has a button (black: the one in front), and on the right a small map of the desktop and the clock.
- **The start menu**: the programs installed for the desktop (`/usr/share/desk/apps`, in the order of their names): **About this CPC** (the system, its memory, how long it has been up), **Settings**, **Tasks** (what runs, and End for the one chosen), **Hello** (the example), and **Leave the desktop**, which ends it: every program is told, and the console comes back in Mode 2, where the shell that ran `startx` goes on.
- **Windows**: click one to bring it to the front, drag its title bar to move it, `x` on the right asks its program to close it.
- **The pointer**: the SYMBiFACE II's mouse, or the cursor keys and the joystick; the left button, COPY or fire click. A click is not lost when the desktop is busy drawing: the kernel remembers that the button went down.
- **The keyboard** goes to the window in front: into its field, if it has one (a click on another field moves it there; DEL rubs out, RETURN hands the text to the program), else to its program. ESC closes the start menu.
- **A desktop larger than the screen**: 640×300, twice as wide and one and a half times as high. Push the pointer against an edge and it scrolls, 16 pixels across or 12 lines down a step; windows stay where they were put on it. **Settings** chooses it (it counts from the next `startx`; `desk -s` too).
- CTRL+f1 … f6 still switch consoles; coming back shows the desktop as it was.

**Settings** writes `~/.deskrc`: the desktop's size, the scroll step (16, 32 or 64 pixels across; 12, 24 or 48 lines down), and the four colours: the inside of windows, the text, the active title bar and the desktop, each one of the CPC's 27. The colours and the step change at once when it saves.

```
size large
pens 25 0 15 2
step 16
```

The whole desktop is kept as a picture in memory (three whole 16K banks for the larger one), so scrolling, coming back from a console and a menu that closes copy it, they do not draw it again.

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

Other controls: `ctl_field(win, x, y, w, text)`, a line to type in (32 characters; RETURN gives `EV_ENTER` with its text in `e.text`), and `ctl_list(win, x, y, w, rows)`, lines to choose from (24 at most, filled with `list_add` and emptied with `list_clear`; a click gives `EV_SELECT` with the line in `e.key`; arrows on its right scroll it when there are more lines than rows). A key typed in a window without a field comes as `EV_KEY` (`e.key`). `desk_reload()` has the desktop read `~/.deskrc` again. A window holds 10 controls.

Places and widths are in columns of 4 pixels across (a character of the desktop's 4×8 font) and in lines down; a window's controls are placed from under its title bar, and a window first appears where the screen is on the desktop. The program does not draw: it says what its window holds (`ctl_label`, `ctl_button`, `ctl_text` to change a text), and the desktop draws it, presses its buttons and draws it again whenever needed. What comes back is what happened: `EV_CLICK` (`e.ctl` of `e.win`), `EV_CLOSE` (the window's `x`), and `EV_QUIT` when the desktop ends. `sdk/desk/hello.cpp` is the example (`deskhello`); `about.cpp`, `settings.cpp` and `tasks.cpp` beside it are the desktop's own programs.

A program appears in the start menu through a file in `/usr/share/desk/apps`: its name on the first line, the program and its arguments on the second.

## How it works

- **The kernel's desktop module** (`src/desk/kmod.asm`, system call 61): mailboxes for messages of up to 62 bytes between the desktop and its programs, and whole banks for the desktop's picture. It is loaded like the language module, into pages of the pool, so a machine without it loses nothing.
- **Memory**: `desk` takes 80 of the 127 pages that all processes share (20K: its tables, the bands it draws in, its stack); each program on the desktop 8 to 10 more. So a handful of programs run on it at once.
- **`desk`**, the display server (`sdk/desk/desk.cpp`): holds the screen (`gfx`), reads the mouse (`GFX_MOUSE`, `gfx_mouse` in `gfx.h`) and the keys, draws everything into the picture in bands built in its memory, and copies what the screen shows to it with its own routines (`sdk/desk/pic.asm`), which run from its memory in HIGH because the picture, the screen and its own code are all seen through the same window.
- **`startx`** (`sdk/desk/startx.cpp`) checks the memory, runs `desk` and gives the picture's banks back after it, also if it crashed.

## Testing it

`make test-desk` (576K, where `desk -k -f` and `startx -f` skip the test of the memory): the module, `startx`, the start menu, a program's window and a click on its button, typing into its field, scrolling the larger desktop and back, Tasks and a line chosen in its list, Settings saving `~/.deskrc`, About closed by a key, Leave the desktop, and the memory free again. The headless emulator has no mouse: the test writes what the mouse would give into the kernel's variables.
