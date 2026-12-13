# Game modes — full-screen programs in Mode 1 and Mode 0 (design)

Status: built 2026-12-13 (plan.md item 41). Asked 2026-12-13: run LinCPC programs full screen in Mode 1 and Mode 0, so that games can be made for it. How to use it is in [docs/GAMES.md](docs/GAMES.md); this is the design as it was made before. Where the building went another way:

- There is no `TF_GFX`. The console simply stops being `TF_VISIBLE`, which already made the terminal code keep output in the cells only. `softirq` leaves the status bar alone while `gfx_shown` is set.
- The drawing routines also reach a program's data in the window (a program of one part keeps it there), through a buffer on the program's stack, a line at a time.
- The shell gives a foreground job its terminal before the job runs (a new flag of `spawn`). Before, a game that took the screen at once could find itself not yet in the foreground.
- While a program holds the screen, its console does not echo the keys, and what was typed is dropped at the end.
- `LinCPC.Graphics`, like `gfx.h`, is for the compilers on the PC only: `cc`'s library has no room for it.

## 1. What it is for

LinCPC draws everything in Mode 2: 640×200 in two colours, text in 80 columns. That suits a shell and an editor, not a game. The CPC's other two modes are what its games use:

| mode | pixels | colours | bytes per line | text with the 8×8 font |
|---|---|---|---|---|
| 0 | 160×200 | 16 of 27 | 80 | 20 columns |
| 1 | 320×200 | 4 of 27 | 80 | 40 columns |
| 2 | 640×200 | 2 of 27 | 80 | 80 columns (the consoles) |

All three use the same 16K of screen memory, laid out the same way (8 groups of 2K, a character row of 80 bytes). Only the meaning of a byte changes: in Mode 1 a byte holds 4 pixels, in Mode 0 two, with their bits interleaved. Changing the mode is one write to the gate array.

A program asks the kernel for the screen. While it holds it, it draws pixels, chooses the colours and reads the keyboard as a game needs it. When it ends, or the user switches to another console, LinCPC is back in Mode 2 with the text as it was.

## 2. Taking and giving back the screen

A new system call, `gfx` (`NR_GFX`, 58), with a request in A, as `ptrace` has:

```
GFX_OPEN   mode (0 or 1, also 2), flags     the screen is this process's: blanked, in that mode
GFX_CLOSE                                   back to the console, in Mode 2
GFX_INKS   16 bytes                         the colours of the pens (hardware colours 0-26), and the border
GFX_WAIT                                    sleep until the next frame (50 Hz): 0, or 1 if the screen was lost and is back (redraw)
GFX_KEYS   10 bytes                         the keyboard matrix as it is now: which keys are down
GFX_SCROLL offset                           the CRTC start address: hardware scrolling
GFX_STATE                                   0 the screen is shown, 1 the user is on another console
```

- **Who may.** The process must be in the foreground process group of the console that the screen shows, as for reading the keyboard. A process in a window of a desktop, a background job, a service or a login over the network gets `ENOTTY`. One process holds the screen at a time (`EBUSY` for a second one).
- **What the kernel does at `GFX_OPEN`.** It marks the console as owned by that process (a new terminal flag, `TF_GFX`). From then on the terminal code draws nothing on the screen: what is written to the console still goes into its cells, as for a console in the background. The status bar is not drawn either. It sets the mode, blanks the 16K, sets the CRTC start to 0 and the pens to a default palette (Mode 0: the 16 colours of the firmware; Mode 1: black, yellow, cyan, red).
- **Leaving.** `GFX_CLOSE`, the end of the process (also by a signal or a crash: `do_exit` does it), and `exec` all give the screen back. The kernel sets Mode 2, the console's two colours and scroll offset, and repaints the console from its cells, as a console switch does. A game that crashes leaves no screen behind that the user cannot read.
- **Switching consoles while a game runs.** The console keys still work. LinCPC shows the other console in Mode 2, and the game's picture is gone. The game keeps running, unless it stops itself. It learns it from `GFX_WAIT`, which a game calls every frame: it answers 1 instead of 0 for the first frame after the screen came back (and `GFX_STATE` says so at any time). LinCPC's signals are fatal ones and job control (one pending signal per process), so this is not a signal. When the user comes back, the kernel puts the game's mode, pens and scroll offset back and blanks the screen; the game redraws, as a window does after an expose. Keeping the 16K while it is away would take 64 pages of the pool. That could be an option later, with a RAM expansion.
- **The mouse pointer** is off while a game holds the screen. `GFX_KEYS` gives the raw matrix, so the joystick (row 9) and the mouse's buttons come with it.

## 3. Drawing: fast, without the kernel in between

A game draws thousands of bytes a frame, and a system call costs too much for each sprite. So the drawing routines are in the shared library in LOW (`low/ulib.asm`), which user programs call directly, as they call `print_inline` today:

```
gfx_blit(dst, src, width, height)          copy from the program's memory to the screen: dst = screen offset
gfx_blitm(dst, src, mask, width, height)   the same with a mask: transparent pixels stay (sprites)
gfx_save(dst, src, width, height)          the other way: what is under a sprite, to put it back
gfx_fill(dst, byte, width, height)         a rectangle in one byte (one colour, or a pattern)
gfx_copy(dst, src, width, height)          screen to screen (scrolling a part of it)
```

Widths are in bytes, heights in pixel lines. The routines step through the CPC's line layout (+#800 a line, +80−#3800 at the end of a character row), so a program does not have to.

- **Where the screen is.** With a RAM expansion it is base RAM page 1, seen only through the window (plan item 40). The routines are in LOW: they put page 1 in the window, copy, and put the program's bank back. A program in user mode can be preempted halfway. That is safe because the context switch saves the window's bank with the process and puts it back, so the routine goes on with page 1 in place. On a plain 6128 the screen is at #C000, beside HIGH, and the routines write to it directly. A program never needs to know which.
- **Why not let a program write to the screen itself?** Its code runs in the window, where page 1 would have to be. The source of a copy is in its private memory in HIGH (sprites, a level map) and the destination behind the window: only code in LOW can see both at once.
- **The kernel's own drawing** is off for that console (`TF_GFX`), so nothing else writes there: `scr_map` and these routines never meet.
- **Speed.** An `LDIR` of 80 bytes a line is about 1700 T-states, so a full 16K screen takes about 0.1 s and a 16×16 Mode 1 sprite (4 bytes × 16 lines) well under a millisecond. That is enough for a game drawing its changes each frame. A redraw of the whole screen every frame is not possible, as on any CPC.

## 4. The SDK: C++ and C#

**`sdk/include/gfx.h`** (C++, for `lcc` and `cc`):

```cpp
gfx_open(1);                            // Mode 1, the screen is ours
gfx_inks(pens);                         // 4 pens and the border
gfx_blitm(gfx_at(x, y), ship, shipmask, 4, 16);
gfx_text(0, 0, "SCORE 120", 3);         // the system's 8x8 font, in pen 3 (40 columns in Mode 1, 20 in Mode 0)
gfx_wait();                             // the next frame
if (gfx_key(KEY_FIRE1) || gfx_key(KEY_SPACE)) ...
gfx_close();
```

- `gfx_at(x, y)` gives the screen offset of a byte, from x in bytes and y in lines. `gfx_plot(x, y, pen)` and `gfx_line` draw single pixels, for what is not a sprite. They are slow, but simple.
- `gfx_text` builds characters from the font at #3C00 (in LOW, readable by every program), in the mode's pixel format.
- Key numbers for `gfx_key` are named after the keys (`KEY_A`, `KEY_UP`, `KEY_FIRE1` …), from the CPC's matrix.

**C#**: a library `LinCPC.Graphics` (`sdk/cs/lib`), the same calls as a class, with `[DllImport("libc")]` underneath as `LinCPC.cs` does, and a `Sprite` class that holds its bytes and mask.

**On the PC**: `tools/mksprite.py` turns a PNG into sprite bytes for Mode 0 or Mode 1. It maps each pixel to the nearest pen of the palette it is given and writes a C++ array, or a C# one, and the mask beside it. A level or a title picture comes the same way, as a file to read at run time.

## 5. What changes in the kernel

- **The gate array's mode.** The kernel writes the mode-and-ROM register in several places, always with Mode 2 built in: `hw_init`, the font grab at boot, the M4 driver (each call into the M4's ROM, `k2/m4.asm`) and `/proc` (`k2/procfs.asm`). Each of these would set the screen back to Mode 2 in the middle of a game. They take the mode from a new variable, `ga_mode` (`#8C` + mode, the ROM bits added where a ROM is needed), which `GFX_OPEN` and the console switch set.
- **`TF_GFX`** in the terminal code: `term_out`, the cursor, the status bar, `term_repaint` and the window manager skip the screen for a console that has it. The cells still take the text. `disp_cur` (what the screen shows) learns that a console in a game shows nothing of its own.
- **The console switch** (`k2/disp.asm`): leaving a console with `TF_GFX` sets Mode 2 and repaints; coming back sets the game's mode, pens and offset, blanks the screen and marks it for `GFX_WAIT`.
- **`do_exit` and `exec`** give the screen back.
- **The palette**: `GFX_INKS` writes the gate array's pens. Mode 2 uses pens 0 and 1, which are put back on leaving.
- **The keyboard**: `kbd_scan` already reads the whole matrix 50 times a second. It keeps the last state in LOW for `GFX_KEYS`, and while a game holds the console it still turns keys into characters, so a game may also `read()` them.
- **Sizes**: the system call in K1 (it fits: K1 has 235 bytes left, so part of it may go to K2), the blit routines in LOW (about 400 bytes; LOW has 1.7K left before its BSS). The SDK headers and the C# library cost only the programs that use them.

## 6. Sound and the joystick (next to it, not in it)

(Built 2026-12-13 as plan.md item 42: `snd.h`, `LinCPC.Audio`, and the joystick as the cursor keys; [docs/GAMES.md](docs/GAMES.md), sections 4 and 5. What follows is the note written before.)

Games want sound. The CPC's AY-3-8912 has no driver in LinCPC; that is the item in Proposed ("More games on the games disc, and sound"). It is separate work: a driver in the kernel that plays notes and effects from the 300 Hz interrupt, so that a program only says what to play. This design leaves room for it (`NR_SOUND`). The joystick needs nothing more than `GFX_KEYS`: it is row 9 of the keyboard matrix.

## 7. Order of work

1. `ga_mode` in place of the built-in Mode 2 everywhere; nothing changes yet for the user (all tests must still pass).
2. `NR_GFX`: `GFX_OPEN` / `GFX_CLOSE` / `GFX_INKS` / `GFX_STATE`, `TF_GFX`, giving the screen back at exit, the console switch. Tested in the headless emulator: a program opens Mode 1, fills the screen, ends; the console is back and readable; the same after a crash and after a console switch.
3. The blit routines in LOW, `GFX_WAIT`, `GFX_KEYS`, `GFX_SCROLL`; `gfx.h` with `gfx_at`, `gfx_text`, `gfx_plot`. Tested by reading back the screen memory (`tools/cpctest.py` gets `screen_ram()` already).
4. `tools/mksprite.py`, `LinCPC.Graphics` for C#.
5. An example game for the games disc and the repository (a package): something small that moves sprites in Mode 0, in C++, and the same in C#. It is tried in Retro Virtual Machine with a joystick and with the keyboard.
6. Docs: `docs/GAMES.md` (how to write a game for LinCPC), SDK.md and CSHARP.md sections, ARCHITECTURE.md (the gate array's mode, `TF_GFX`).

## 8. Open questions

- Should a game be able to keep a second screen for double buffering? There is room for one only in HIGH (#C000-#FEFF with a RAM expansion: the CRTC sees only base RAM), and only while no process uses those 64 pages. It is possible, but it competes with programs for memory. I suggest leaving it out of the first version: drawing only what changed, after `GFX_WAIT`, is how most CPC games work.
- Overscan (a larger picture than 320×200) and splitting the screen between modes with interrupts in the middle of a frame (a Mode 2 status line under a Mode 0 game) are things CPC demos do. Both need the 300 Hz interrupt to be exact to the line, which LinCPC's scheduler does not promise. Not planned.
