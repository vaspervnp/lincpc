# The desktop — a graphical environment started with `startx` (design)

Status: designed 2026-12-15 (plan.md item 87); the first part built the same day (steps 1-3 of section 9: how to use it is in [docs/DESKTOP.md](docs/DESKTOP.md)). Asked 2026-12-15: a graphical environment that runs with `startx`, only with 1MB of RAM or more; the user then chose "a design like SymbOS's". SymbOS (by Prodatron) is the multitasking desktop that CPC users know: a taskbar with a start menu, windows with menus and controls, a file manager, all in Mode 1 or Mode 2. This design takes its ideas, its look and the way it splits the work between a desktop and its programs. It takes none of its code, graphics or names: everything here is LinCPC's own, written in C++ (plan rule of 2026-12-12), with kernel parts in assembly only where the kernel needs them.

What the first part built, and where it went another way than below:

- **Built:** the kernel's desktop module (`src/desk/kmod.asm`: mailboxes, the picture's banks), `desk -k` and the line in `/etc/rc`, `startx`, `desk` with the kept picture (larger desktop or the screen's size), windows from programs with labels and buttons, the taskbar (start button, a button a window, the map of the desktop, the clock), the start menu from `/usr/share/desk/apps` with Leave the desktop, the pointer from the mouse, the cursor keys or the joystick, moving windows by their title bar, scrolling at the edges, `desk.h`, and `tests/desk.py`.
- **The pointer is drawn by `desk`**, from its loop each frame, not from the interrupt (section 4, item 2): the mouse's counts reach it through a new `gfx` request, `GFX_MOUSE` (the kernel keeps them while a program holds the screen), so the module needs no code in the interrupt and nothing races with `desk`'s copying. It stops while `desk` draws a large part (a fifth of a second at most).
- **The module is loaded at boot by root**, not by `startx`: loading kernel code is for root, and `startx` runs as the user. `/etc/rc` runs `desk -k`, which loads it only with 1MB or more (`-f`: any, for the tests).
- **No per-window pictures yet** (section 10): the desktop's picture is kept, a window that comes in front is drawn again from its description. The pictures of windows come with step 4.
- **Wait channels**: a process waiting for a message sleeps on the last byte of its own process entry (in LOW), never on an address in the window, which other kernel code uses for its own channels. And what a waiting process will need when it wakes (its buffer) stays on its own stack: the module is called by other processes meanwhile.
- **Second round** (the same day): the keyboard for the window in front, text fields and lists, controls changed by messages drawn once per batch, `GFX_MOUSE` remembering a click shorter than the desktop's turn, `~/.deskrc` read at start and on `desk_reload`, and three programs: Settings (the size, the scroll step, the four colours, applied at once), Tasks (the processes, End), About. The 127 pages that all processes share are the limit that matters: `desk` takes 80 (with 72 its stack ran into its heap), each program 8 to 10.
- **Third round** (the same day): menus in windows, grids of text, and Terminal, Notepad, Files. What grids and menus hold lives in a fourth whole bank, the text bank (#4000: four menus of 64 bytes for each window; #4C00: six slots of 2048 bytes for grids), so `desk`'s 127-page share grew only from 80 to 84 pages. A grid's cells are 4x7: the font's top row, which only `$` uses, is left out, and the glyph moves a pixel to the right, so its first pixel is the space between cells and an 80-column terminal fits a window 80 columns wide and 179 lines high, on one screen. `pic.asm` draws a row of glyphs (`text`) and reads the text bank back (`get`): drawing a full 80x24 grid in C would take seconds. The Terminal runs the shell on a remote terminal (the kind telnetd serves), which now belongs to the user who opens it; it reads what programs write, keeps the 80x24 cells and the ANSI state the consoles have, and sends the desktop only the columns of each row that changed, and a scroll as one message. The tests run on a 1MB emulator (`build/cpcemu1m`).
- **Fourth round** (the same day): `LinCPC.Desktop`, the desktop for C# programs (`sdk/cs/lib/LinCPC.Desktop.cs` over `desk.h`, with `deskcs.h` for the event, which C# cannot take as a struct), and `deskhellocs`, its example.
- **Icons** (plan item 88, the same day): 20 icons of 8x7 pixels with masks (`tools/mkicons.py`), seven lines so that they fit a grid's row (two cells), a list's line and a title bar; scroll bars on lists and as a control; icons in the close box, the start menu, Files, and through `icon_char` in any grid or list.
- **Apps** (plan item 89, the same day): the app manager over cpk, `deskapps`; cpk runs on a pty as Terminal's shell does, so sudo's password is typed into the window.
- **Still to come**: menus in windows, the canvas, Terminal through a pts, Files, Notepad, per-window pictures, `LinCPC.Desktop` for C#, and the faster drawing of section 5 (a coverage mask instead of drawing windows over each other).

## 1. What the user sees

```
+------------------------------------------------------------------------------+
| [disc]                                                                       |
|  disc   +- Terminal ----------------[_][^][x]+                               |
|         | cpc@lincpc:~$ ls                    |                              |
| [SD]    | notes.txt  games  mail              |                              |
|  SD     | cpc@lincpc:~$ _   +- /home/cpc ------------------[_][^][x]+        |
|         |                   | File  Edit  View                       |        |
| [bin]   +-------------------| [games]  [mail]  [notes.txt]           |        |
|  trash                      |                                        |        |
|                             | 3 objects, 1.2K                     //|        |
|                             +----------------------------------------+        |
| [LinCPC] | Terminal | /home/cpc |                                     13:38  |
+------------------------------------------------------------------------------+
```

- **Mode 1, 320×200, four colours** by default, as SymbOS has it on the CPC: the windows light, their text black, the active title bar in the strong colour, the desktop in the fourth. Mode 2 (640×200, two colours) is a choice in Settings, for more room and sharper text.
- **Text in 80 columns in Mode 1** too, with a font 4 pixels wide: in Mode 1 a byte holds 4 pixels, so a character's line is one byte, and drawing text is 8 stores a character, the fastest thing the CPC can draw. Titles and menus use the same font (section 10).
- **A desktop larger than the screen**, if the user wants it (Settings, Screen: "Desktop size: the screen / 2× wide, 1.5× high"). Then it is 640×300 in Mode 1 (1280×300 in Mode 2), and the screen shows a part of it. Pushing the pointer against an edge scrolls it, smoothly, in small steps of 16 pixels across and 12 lines down (a quarter of the first design's steps, asked 2026-12-15: "Κανε τον σκρολάρισμα ποιο απαλό", "Το 1/4"), repeated while the pointer stays at the edge; COPY+SHIFT+arrows do the same from the keys, and COPY+SHIFT+HOME goes back to the top left corner. Windows live in the whole space: a window can stand half outside the screen and come in when the desktop scrolls. The taskbar stays where it is, at the bottom of the screen, and a small map of the whole desktop in it (a box 12×6 pixels) shows where the screen is; clicking the map jumps there. A maximised window fills the screen, not the whole desktop. Section 5 says how scrolling is drawn.
- **The taskbar** at the bottom: the start button (`LinCPC`), a button for each window (the active one pressed in), the clock on the right, and a small area for status icons (network, sound, the language).
- **The start menu**: the programs installed (from `/usr/share/desk/apps`, one small file per program, that a package installs), Settings, Run..., and Leave the desktop.
- **Windows**: a title bar with minimise, maximise and close; a menu line under it where the program has menus; scroll bars; a corner to resize. Dragging moves an outline, and the window is drawn once where it lands (moving the whole picture with the mouse is more than the CPC can draw 50 times a second).
- **Icons on the desktop**: the drives (disc, SD card), the trash, and whatever the user puts there (`~/Desktop`, as files or links).
- **The mouse** of the SYMBiFACE II (or the M4 / AMX mouse later); without one, the joystick or the cursor keys move the pointer, and COPY clicks. Keys for everything, as SymbOS has them: CTRL+ESC the start menu, COPY+TAB the next window, COPY+Q closes.
- **Leaving**: Leave the desktop asks the programs to end, waits a moment, ends what is left and gives the console back in Mode 2, where the shell that ran `startx` goes on. CTRL+f1 … f6 still switch consoles while the desktop runs; coming back redraws it.

## 2. `startx`

```
cpc@lincpc:~$ startx
startx: the desktop needs 1MB of RAM or more (this machine has 576K)
```

- It reads `SI_MEM`. Below 1024K it stops with that message. Why 1MB: the desktop and its programs are separate processes (the desktop alone about 40K of code, a file manager 16K, a terminal 12K, each with its private memory), and the window contents the desktop keeps for redrawing take pool pages too. With 576K they would fit at a pinch, leaving nothing for the user's work, and that is the experience the user ruled out.
- It must run on a console, in the foreground (the rule of `gfx`): from a window of the text desktops or a telnet login it answers that it needs a console.
- It loads the desktop's kernel module (section 4), starts `/usr/bin/desk` (the display server), which takes the screen with `GFX_OPEN 1`, and then runs `~/.deskrc` if there is one, or `/etc/desk/startup`: the programs to open at start (none by default, or a terminal).
- It waits for `desk` to end, then unloads the module. If `desk` crashes, the kernel gives the screen back as for any game (`do_exit`), its programs get `SIGHUP`, and the console is readable.

## 3. How the work is split: the desktop draws, the programs describe

This is SymbOS's best idea, and on a Z80 it is the right one. A program does not draw its window. It gives the desktop a **description**: a tree of controls (labels, buttons, text fields, check boxes, lists, menus, scroll areas, pictures), each with its place, its text and its state. The desktop draws them, and does by itself what needs no thought from the program:

- a button pressed in and out, a check box ticked, a text field being typed in (the cursor, DEL, the selection), a list scrolled, a menu opened and closed, a window moved, resized, minimised, put in front;
- and above all **redrawing**: when a window comes in front, or the console switch brings the desktop back, the desktop draws everything again from the descriptions it holds. No program is asked, so a program that is busy (a compile, a download) still has a window that looks right.

The program gets only events that mean something: *button 4 clicked*, *menu item Save*, *the text of field 2 is now ...*, *list 3, line 12 chosen*, *close asked*. It answers with changes: *label 1 says "3 objects"*, *list 3 has these lines*, *open this dialog*. Messages are a few bytes, not pictures.

**What a program draws itself** goes in a **canvas** control: a bitmap the desktop keeps in pool pages (a 160×100 canvas in Mode 1 is 4K), which the program changes through the module (a rectangle of bytes at a time) and the desktop shows, clipped and redrawn with the rest. An image viewer, a paint program, a chart, a small game in a window use it.

**Terminal windows** reuse what LinCPC already has: the text windows of USAGE.md section 5 are terminals (`/dev/ptsN`) whose cells the kernel keeps. The terminal program asks the module for a pts, starts a shell on it, and the desktop draws its cells in the window in the 4-pixel font (80×22 in a maximised window). Programs in it see an ordinary terminal: `mail`, `browse`, `edit`, `top` all run there unchanged.

## 4. In the kernel: the desktop module

The desktop needs three things the kernel does not have today. They go into a **kernel module** that `startx` loads into pool pages, as `lang` loads a language (system call 60, ARCHITECTURE.md "UTF-8 and other languages"). So they cost the plain 6128 nothing but the few bytes of a hook in LOW and a system call number: the module is never loaded below 1MB.

1. **Messages between processes** (system call 61, `desk`). LinCPC has pipes, which block and cannot be waited on together. SymbOS is built on messages, and so is this: every process that joins the desktop gets a mailbox in the module (a ring of 256 bytes in a pool page).
   - `DESK_SEND pid, buf, len` puts a message of up to 64 bytes in a mailbox and wakes its owner; a full mailbox answers `EAGAIN`.
   - `DESK_RECV buf, ticks` takes the next message, waiting up to `ticks` (0: not at all, -1: for ever).
   - The desktop is a process like the others, with the best known mailbox: the module knows its pid, and a message to pid 0 goes to it.
   - Keyboard and mouse events arrive in the desktop's mailbox the same way, from the module's bottom half.
2. **The mouse pointer, drawn from the interrupt.** The pointer must move smoothly even while the desktop is busy drawing. The text desktops already move one from `wm_mouse` (`k2/disp.asm`). The module does it in pixels: each jiffy that the mouse moved, it puts back the bytes under the old place, saves those under the new one and draws a 8×10 arrow with a mask (an hourglass while the desktop says it is busy). `desk`'s copying routines set a byte in the module while they write the screen where the pointer is, and the module then leaves the pointer alone until they are done.
3. **Shared pictures.** The canvas bitmaps and the window descriptions are pool pages that belong to the module, not to a process, so a program and the desktop can both reach them: `DESK_PUT canvas, x, y, w, h, buf` copies from a program's memory into a canvas. The desktop's own picture (section 5) is the same kind: whole banks that `DESK_PICTURE` gives `desk` at start (their bank bytes, for its copying routines) and takes back when it ends, also when it crashes.

The module is kernel code in a run of pool pages, as the language module is; the system call gate jumps to it through one vector in LOW, which answers `ENOSYS` while no module is loaded.

## 5. The display server, `desk`

A C++ program (`sdk/desk/`), in several parts like `vrouves2`, with `#pragma first` for the drawing paths (they are called most).

- **The desktop's picture is kept** (asked 2026-12-15: "Η επιφάνεια να κρατιέται, έχουμε μνήμη", keep the surface, there is memory). The whole desktop, not only what the screen shows, is a picture in pool pages: 160 bytes a line in both modes (640 pixels of Mode 1, 1280 of Mode 2), 100 lines in each of three whole banks (63 pages, 16,000 bytes a bank), so 48K for the larger desktop of 640×300, and one bank for a desktop the size of the screen. It is laid out line after line, not in the CPC's screen order, so a rectangle in it is simple arithmetic. `startx` asks the module for those banks (section 4); since item 84 the page allocator keeps banks whole, and on a machine of 1MB three free banks are there after login.
- **Two steps: draw into the picture, show it on the screen.** `desk` draws only into the kept picture: each piece (a character row of one window, up to 80 bytes × 8 lines) is built in a 640-byte buffer in its private memory and copied into the picture. Then the part of the dirty rectangles that the screen shows is copied from the picture to the screen. So the screen never shows half-drawn windows (it is double buffering for free), and anything the picture already holds costs a copy, not a drawing: coming back from another console, closing a menu, a dialog that goes away, the desktop scrolling.
- **The copying routines.** The picture is in its banks, the screen in base RAM page 1, `desk`'s code in a bank: all three are seen only through the window at #4000. So the copying is done by code that is not in the window: three small routines (picture ← buffer, picture → screen through a line buffer, screen ← buffer for the pointer and the taskbar) that `desk` keeps in its own private memory in HIGH, as code, and calls there. They switch the window from bank to bank with the same `OUT`s the kernel uses and put `desk`'s bank back; the context switch already saves the window's bank with the process, so preemption in the middle is safe (gamemodes.md section 3). Nothing goes into LOW for this, so the plain 6128 pays nothing. A line from the picture to the screen is two `LDIR`s of 80 bytes and four `OUT`s: a full screen about 0.2 s, a window of 160×100 about 0.05 s, a button a few milliseconds.
- **Clipping.** A list of dirty rectangles in character cells (4×8 pixels in Mode 1). `desk` draws into the picture, front to back, only what lies in them, and only the part of each window that nothing covers (each window keeps a coverage mask of its cells, rebuilt when windows move). Nothing is drawn twice.
- **Scrolling the larger desktop.** Coordinates of windows and icons are in the whole desktop; the screen is a viewport with an origin (x0, y0) on the picture. Since the picture is kept, scrolling draws nothing: a step copies what stays on the screen to its new place (screen to screen, `gfx_copy` in LOW) and the strip that came in from the picture. Across, a step of 64 pixels moves 64 bytes of each of the 189 lines above the taskbar (about 12K, ~0.07 s) and brings 16 bytes a line from the picture; down, a step of 48 lines moves 141 lines and brings 48. The default step is 16 pixels across (4 bytes a line) and 12 lines down, for a smooth movement: each step copies nearly the whole screen (~0.07 s) and brings a thin strip, so the desktop moves about 14 steps a second, some 220 pixels a second across. Larger steps (up to 64 and 48) are a setting, for those who prefer to get there faster. The taskbar is not copied, so it stays still. Windows outside the screen are kept up to date in the picture as any other, so scrolling to them shows them as they are now. Hardware scrolling (the CRTC's start address) would move the taskbar too, and is not needed.
- **The pointer** is drawn only on the screen, never into the picture. The module draws it from the interrupt with the routines that are already in LOW for games (`gfx_save` for the 30 bytes under it, `gfx_blitm` for the arrow and its mask; they reach the module's data in the window through their line buffer), so it adds nothing to LOW either. Where `desk` copies the picture over the pointer, the module saves and draws it again afterwards.
- **The event loop.** `DESK_RECV` with a timeout of one jiffy: messages from programs and input from the module. Dirty rectangles are drawn when no message waits, so a burst of changes becomes one drawing.
- **The descriptions** live in the module's pages, 2-4 pages a window. A control is 16 bytes plus its text; 30 controls and their text in one window fit in 2 pages.
- **Its own programs**: the taskbar and the start menu are part of `desk`. The rest are separate programs.

## 6. Programs: the toolkit

**C++**, `sdk/include/desk.h`:

```cpp
#include <desk.h>
int main() {
    Win w = win_new("Hello", 40, 30, 160, 64);     // title, x, y, w, h (pixels)
    int lab = ctl_label(w, 8, 8, "Hello, world");
    int ok  = ctl_button(w, 56, 36, 48, 14, "OK");
    win_show(w);
    for (DeskEvent e; desk_event(&e); )             // waits; false when the desktop ends
        if (e.kind == EV_CLICK && e.ctl == ok) break;
        else if (e.kind == EV_CLOSE) break;
    return 0;
}
```

**C#**, `LinCPC.Desktop` (`sdk/cs/lib`): `Window`, `Label`, `Button`, `TextBox`, `CheckBox`, `ListBox`, `Menu`, `ScrollArea`, `Canvas`, `MessageBox`, `FileDialog`, with events (`ok.Click += ...`) and `Desktop.Run(window)`. On the PC (plan item 49) the same library draws in the Avalonia window at twice the size, so a desktop program is written and tried on the PC first.

A program finds out whether the desktop runs (`desk_running()`, `Desktop.IsRunning`), so the same program can open a window there and work in the terminal elsewhere.

## 7. The first programs

| program | what it does |
|---|---|
| `desk` | the server, the taskbar, the start menu |
| Terminal | a shell in a window (section 3), several at once |
| Files | the file manager: two views side by side or one, icons or a list, copy/move/delete by dragging or menus, open with the program that a file's type names |
| Notepad | a text editor in a window, UTF-8, the same files as `edit` |
| Settings | the colours (the four pens from the 27, or the two of Mode 2), the mode, the desktop's size (the screen, or 2× wide and 1.5× high, scrolled), the desktop's pattern, the mouse's speed, the clock and the date, the programs at start |
| Tasks | what runs (`ps`), its memory, and End |
| About | the machine, as `neofetch` tells it |

Later, as packages: an image viewer (`mksprite`'s format and PNGs converted on the PC), a calculator, Paint, a mail and a browse with windows, small games in a canvas.

## 8. What it costs

- **The plain 6128 and 576K**: the hook in LOW (a jump, under 10 bytes), one system call number; the copying routines of the kept picture live in `desk`'s own memory, not in LOW. It must keep the 6128's free memory as it is now (the canary is `tests/gfx.py` on 128K); if the bytes in LOW cost a page, the vector moves to K2.
- **With 1MB**: the module (about 2K), the desktop's picture (three banks, 48K, for the larger desktop; one bank otherwise), `desk` (about 40K of code in banks, 20K private), each program its own. A desktop of 640×300 with a terminal, Files and Notepad open should leave about 550K free.

## 9. Order of work

1. The module loader made general (what `lang` does, for any module) and the vector in LOW; the 128K canary and every suite still pass.
2. The module: mailboxes and `DESK_SEND` / `DESK_RECV`, the pointer from the interrupt. Tested headless with 1MB (the harness defaults to 128K: `CPCEMU` memory set to 1024) and two small programs that send messages; the pointer by reading back `screen_ram()` after mouse moves, which the headless binding must learn to give (the SYMBiFACE II mouse at `#FD10`).
3. `desk` with windows, the taskbar and the start menu, and `desk.h` with labels and buttons; `startx`. Tested with the screen read back as text (the 4-pixel font decoded, as `tests/gfx.py` does for the 8×8 one).
4. The other controls; the canvas; Terminal through a pts.
5. Files, Notepad, Settings, Tasks, About; the larger desktop and its scrolling.
6. `LinCPC.Desktop` for C#, on the CPC and on the PC.
7. Packages: `desk` and its programs in the repository (`cpk install desk`), docs/DESKTOP.md, the zip for 1984 with 4MB starting it from the boot disc's menu; tried in Retro Virtual Machine with the SYMBiFACE II mouse.

## 10. Decisions

The user left these to the design (2026-12-15: "Διάλεξε εσύ για τα υπόλοιπα το καλύτερο που νομίζεις για απόδοση πρώτα και μετά εμφάνιση", choose the best, speed first and then looks):

- **The font: 4×8 everywhere, in Mode 1.** In Mode 1 a byte is 4 pixels, so a glyph line is exactly one byte: a character is 8 stores and no shifting, half the work of the 8×8 font (two bytes a line) and twice the columns (80 instead of 40), which a terminal and Files need. For looks, the glyphs are 3 pixels wide with a column of space, drawn by hand for legibility, not shrunk from the 8×8 font; titles and menus use the same font, on their coloured bars. In Mode 2 a glyph line is half a byte, so Mode 2 uses the 8×8 font (80 columns, one byte a line, as fast).
- **The colours: those of the mockup.** Pen 0 pale yellow (hardware colour 25) for the inside of windows, pen 1 black for text and lines, pen 2 orange (15) for the active title bar and the selection, pen 3 bright blue (2) for the desktop and the inactive title bars, in a pattern with black. Pen 0 is the colour that covers most of the screen on purpose: in Mode 1 the byte of four pen-0 pixels is #00, so clearing the inside of a window is a fill of zeros, and a glyph in pen 1 on pen 0 is its bit pattern as it is (one table, no translation). Settings can change all four.
- **Greek and the other languages: packs cut at 4×8 too.** `tools/mkfont.py` cuts each pack's glyphs a second time at 4×8, so text in any language costs the same as ASCII and keeps the columns. Using the 8×8 glyphs instead would be slower and would break the grid of a terminal.
- **Each window's picture kept too: yes, while there is room.** Every window has its own picture in pool pages (a window of 160×100 is 4K, a maximised one 16K), into which its controls are drawn; the desktop's picture is then made by copying the windows' pictures in their order, and a window coming in front, or moving, costs only copies. When free memory falls below 256K, the pictures of the windows longest in the back are dropped first, and those windows are drawn from their descriptions again when they come in front. With 1MB that keeps the pictures of the usual few windows; with 4MB, of all of them.
- **The mode: Mode 1 by default**, Mode 2 in Settings. **The scroll step**: 16 pixels across and 12 lines down by default (smooth, as the user asked), larger in Settings.
