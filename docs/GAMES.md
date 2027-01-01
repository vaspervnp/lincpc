# Games: the whole screen in Mode 0, 1 or 2, sound, the joystick

LinCPC draws everything in Mode 2, text in 80 columns. A program can take the whole screen for itself in any of the CPC's three modes, draw on it, read the keyboard and the joystick as a game wants them, play sound on the CPC's AY chip, and give the screen back. LinCPC is then in Mode 2 again with the console's text as it was. The screen also comes back when the program fails, when CTRL+C ends it, and while the user is on another console. The design and the reasons behind it are in [gamemodes.md](../gamemodes.md).

| mode | pixels | pens | a byte holds | text in the system's font |
|---|---|---|---|---|
| 0 | 160×200 | 16 | 2 pixels | 20 columns |
| 1 | 320×200 | 4 | 4 pixels | 40 columns |
| 2 | 640×200 | 2 | 8 pixels | 80 columns |

In C++ it is `#include <gfx.h>` ([sdk/include/gfx.h](../sdk/include/gfx.h)) and `#include <snd.h>` for the sound ([sdk/include/snd.h](../sdk/include/snd.h)); in C#, `using LinCPC.Graphics;` ([sdk/cs/lib/LinCPC.Graphics.cs](../sdk/cs/lib/LinCPC.Graphics.cs)) and `using LinCPC.Audio;` ([sdk/cs/lib/LinCPC.Audio.cs](../sdk/cs/lib/LinCPC.Audio.cs)). The example is a game of both kinds: `comet` (catch the stars that fall, dodge the rocks), [sdk/examples/comet.cpp](../sdk/examples/comet.cpp) and [comet.cs](../sdk/examples/comet.cs). It is the package `comet` (and `cometcs`), on the network and on the games disc ([USAGE.md](USAGE.md), section 18).

![comet](img/comet.png)

## 1. A game's loop

```cpp
#include <gfx.h>

char pens[17] = {GFX_BLACK, GFX_BRIGHT_YELLOW, GFX_BRIGHT_CYAN, GFX_BRIGHT_RED, 0, 0, 0, 0,
                 0, 0, 0, 0, 0, 0, 0, 0, GFX_BLACK};            /* pens 0-15, then the border */
char keys[10];

int main()
{
    if (gfx_open(0) < 0)                        /* Mode 0 */
        return 1;
    gfx_inks(pens);
    draw_everything();
    for (;;) {
        if (gfx_wait())                         /* the next frame; 1: the screen was lost */
            draw_everything();
        gfx_keys(keys);
        if (gfx_key(keys, KEY_ESC))
            break;
        move_things();                          /* draw what changed */
    }
    gfx_close();
    return 0;
}
```

```csharp
using LinCPC.Graphics;

Screen.Open(0);
Screen.SetInk(1, Colour.BrightYellow);
DrawEverything();
for (;;)
{
    if (Screen.Wait())
        DrawEverything();
    Keyboard.Read();
    if (Keyboard.IsDown(Key.Esc))
        break;
    MoveThings();
}
Screen.Close();
```

- **Who may take the screen.** The program in the foreground of the console that is on the screen (tty1 to tty6). Not one started with `&` (`gfx_open` fails with `ENOTTY`; in C#, `Open` throws `InvalidOperationException`). Not one in a window or over telnet. Only one program at a time (`EBUSY`).
- **What the console does meanwhile.** It draws nothing: what the program, or anything else, writes to it goes into its text and is there when the screen comes back. The status bar waits too. Keys are not echoed, and what was typed during the game is dropped when it ends, so the shell does not get it.
- **Giving it back.** `gfx_close()` (`Screen.Close()`), or the program's end, whatever the cause. It is also given back at an `exec`.
- **Another console.** CTRL+F2 shows tty2 in Mode 2. The program goes on but draws nothing (the drawing routines return at once), and `gfx_wait` sleeps until the user comes back. Then the screen is blank, in the program's mode and pens, and `gfx_wait` answers 1: draw it all again. `gfx_state()` (`Screen.Shown`) tells which it is.
- **The frame.** `gfx_wait()` sleeps until the next 50th of a second, so a loop that calls it once runs at most 50 times a second. Draw what changed after it. There is one screen, no second one to draw on unseen: [gamemodes.md](../gamemodes.md), section 8.
- **A loop slower than a frame.** A game in C# with many sprites takes longer than a 50th of a second for a turn, and waiting for the next frame then only loses time. `Screen.Check()` is `Wait` without the frame: true when the screen was lost and is back, a sleep while the user is elsewhere, and otherwise nothing (every 16th call it is a `Wait`, so that a switch away and back between two calls is not missed). Count time with `Environment.TickCount` (an `int`): a `Stopwatch`'s `long` is worked out in 64 bits, slowly.

## 2. Drawing

The screen is 80 bytes wide and 200 lines high in every mode. A place on it is an offset: `gfx_at(x, y)` (`Screen.At`) with x in bytes (0-79) and y in lines (0-199). The CPC lays the lines out in an odd order (line y+1 is 2048 bytes after line y, within a row of 8), and the routines follow it. A line is at most 80 bytes wide.

| C++ | C# | |
|---|---|---|
| `gfx_blit(at, src, w, h)` | `Screen.Blit(at, data, from, w, h)` | w bytes by h lines from memory to the screen |
| `gfx_blitm(at, src, w, h)` | `Screen.BlitMasked(at, data, from, w, h)` | the same through a mask: `src` is pairs of bytes, the mask (1: keep the screen's bit) and the picture |
| `gfx_save(at, to, w, h)` | `Screen.Save(at, data, from, w, h)` | the screen to memory: what is under a sprite, to put back later |
| `gfx_fill(at, byte, w, h)` | `Screen.Fill(at, value, w, h)` | a rectangle of one byte; `gfx_pen(mode, pen)` (`Screen.Pen(pen)`) is the byte all of whose pixels are that pen |
| `gfx_copy(at, from, w, h)` | `Screen.Copy(at, from, w, h)` | screen to screen |
| `gfx_text(mode, at, s, pen, paper)` | `Screen.Text(at, text, pen, paper)` | text in the system's 8×8 font: a character is 4 bytes wide in Mode 0, 2 in Mode 1, 1 in Mode 2 |
| `gfx_plot(mode, x, y, pen)` | `Screen.Plot(x, y, pen)` | one pixel, x in pixels: slow, for what is not a sprite |
| `gfx_bit(mode, n, pen)` | | the bits of pixel n of a byte in a pen |

In C#, `from` is where in the array to start: a frame of a sheet of sprites is `Data, n * Size`.

The routines are in LOW, the part of memory every program sees, and are called directly (`jp` through a table at `#0068`), with no system call: a sprite of 4 bytes by 8 lines takes well under a millisecond. They draw only for the program that holds the screen, and only while it is shown.

**How the pens are in a byte.** In Mode 1, pixel n (0 first) has bit 0 of its pen in bit 7−n and bit 1 in bit 3−n. In Mode 0, pixel n has its pen's bits 0, 1, 2, 3 in bits 7−n, 3−n, 5−n, 1−n. `gfx_bit` and `gfx_pen` work it out, and `tools/mksprite.py` does it for pictures.

**Moving.** A sprite moves in steps of a byte: 2 pixels in Mode 0, 4 in Mode 1. For smoother movement, `mksprite.py --shifts` makes the sprite once for each pixel of a byte, each a byte wider. On a black background a sprite needs no mask. Draw it whole with `gfx_blit`, and blank what it left behind with `gfx_fill`; that is how `comet` does it, and nothing flickers. On a background, keep what was under the sprite (`gfx_save`), put it back, and draw the sprite through its mask (`gfx_blitm`).

## 3. Pens and colours

`gfx_inks(pens)` takes 17 colours: pens 0 to 15, then the border. The colours are the firmware's numbers 0-26, `GFX_BLACK` to `GFX_BRIGHT_WHITE` (in C#, `Colour.Black` to `Colour.BrightWhite`, one pen at a time with `Screen.SetInk(pen, colour)` and `Screen.SetBorder(colour)`). Mode 1 uses pens 0-3, Mode 2 pens 0 and 1. `gfx_open` starts with the firmware's colours on black: black, bright yellow, bright cyan, bright red, … A program may change them at any time, for instance to flash the border. The console's own colours come back with the screen.

## 4. The keyboard

`gfx_keys(keys)` (`Keyboard.Read()`) copies what the keyboard scan saw at its last look (50 times a second): ten bytes, a bit for each key that is down. `gfx_key(keys, KEY_...)` (`Keyboard.IsDown(Key....)`) asks about one key. Several keys can be down at once. The joystick is part of the matrix: `KEY_JOY_UP`, `KEY_JOY_DOWN`, `KEY_JOY_LEFT`, `KEY_JOY_RIGHT`, `KEY_FIRE1`, `KEY_FIRE2`. The key numbers are the CPC's (line × 8 + bit of the matrix); `gfx.h` has them all.

**Presses.** A key that is down for less than a turn of a slow game's loop is never seen down. `gfx_press(keys)` gives ten bytes in the same order, a bit for each key that went down since the last call, however short the press and whether it is still down or not; `gfx_open` forgets what the console's typing left. A game takes its "pressed now" from there instead of comparing two looks of `gfx_keys`, and so tells a second press from a key held down, even when both fall between two looks. In C#, `Keyboard.Read(keys)` with an array of 20 bytes gives both: what is down in the first ten, the presses in the second ten. It is also the way to ask about many keys a frame: a call into the library costs about a millisecond in C#, the test of a bit in a program's own array very little. It returns `true` when any of the bytes is set (a key down, or pressed since the last look), so a game can skip all its tests of keys on the turns when nobody touches one.

```
byte[] keys = new byte[20];
Keyboard.Read(keys);                                        // once a frame
bool held = (keys[(int)Key.Up >> 3] & (1 << ((int)Key.Up & 7))) != 0;
bool fire = (keys[10 + ((int)Key.Space >> 3)] & (1 << ((int)Key.Space & 7))) != 0;
```

**The mouse.** `gfx_mouse(m)` gives what the SYMBiFACE II's mouse did since the last call: `m[0]` the counts across (right +), `m[1]` up (+), `m[2]` its buttons (1 left, 2 right), and in its high byte every button that went down since the last call, so that a click between two looks is not lost. While a program holds the screen the kernel keeps the counts for it (`GFX_MOUSE`, `src/k1/proc.asm`) instead of moving the text desktops' pointer; the desktop ([DESKTOP.md](DESKTOP.md)) draws its own pointer from them.

The kernel keeps the presses in `kbd_hit` (`src/low/kbd.asm`, in the 50 Hz scan); `GFX_PRESS` reads and clears them (`src/k1/proc.asm`: bank 2, where the other requests are, had no room left).

CTRL+F1 to F6 still switch consoles (section 1), and CTRL+C still ends the program, as on any console.

Outside a game the joystick is the cursor keys: up, down, left and right give what the cursor keys give, and either fire button gives RETURN, with the keys' auto repeat. So `fm`, `edit`, `snake` and the menus of programs that read the cursor keys can be played or used with it. Like the cursor keys, it reaches only programs that read the terminal raw (not the shell's line editing).

## 5. Sound

The CPC's AY-3-8912 has three channels, A, B and C (0, 1, 2), each a tone, a noise or both, at a volume of 0 to 15. A program queues notes on a channel and goes on at once: the system plays them in the background, a step every 50th of a second.

```cpp
#include <snd.h>

char tune[3 * 6];
snd_note(tune, snd_pitch(4, 0), 0, 12, 0, 10, 0);          /* C4: volume 12, 10 frames */
snd_note(tune + 6, snd_pitch(4, 4), 0, 12, 0, 10, 0);      /* E4 */
snd_note(tune + 12, snd_pitch(4, 7), 0, 12, 2, 25, 0);     /* G4, fading */
snd_play(0, tune, 3);                                      /* on channel A */
snd_noise(2, 24, 30, 15);                                  /* a crash on channel C */
```

```csharp
using LinCPC.Audio;

var tune = new byte[3 * Sound.NoteSize];
Sound.SetNote(tune, 0, Sound.Pitch(4, 0), 0, 12, 0, 10, 0);
Sound.SetNote(tune, 1, Sound.Pitch(4, 4), 0, 12, 0, 10, 0);
Sound.SetNote(tune, 2, Sound.Pitch(4, 7), 0, 12, 2, 25, 0);
Sound.Play(0, tune);
Sound.Noise(2, 24, 30, 15);
```

**A note** is 6 bytes, which `snd_note` (`Sound.SetNote`) fills in:

| | |
|---|---|
| period | the tone: 62500 / Hz (`snd_pitch(octave, semitone)` and `Sound.Pitch` give the notes of the scale, octave 4 being middle C; `snd_period(hz)`, `Sound.Period`); 0: no tone |
| noise | the noise's period, 1 (a hiss) to 31 (a rumble); 0: no noise |
| volume | 0 to 15 |
| fade | 0: the volume stays; n: a step quieter every n frames |
| frames | how long, in 50ths of a second (1-255) |
| slide | added to the period every frame, -128 to 127: a tone that falls (positive) or rises (negative) |

| C++ | C# | |
|---|---|---|
| `snd_play(channel, notes, count)` | `Sound.Play(channel, notes)`, `Sound.Play(channel, notes, from, count)` | queues the notes: a queue holds 8, and what does not fit is not queued; the answer says how many were |
| `snd_tone(channel, period, frames, volume)` | `Sound.Tone(...)` | one tone |
| `snd_noise(channel, noise, frames, volume)` | `Sound.Noise(...)` | a noise that fades |
| `snd_busy(channel)` | `Sound.Busy(channel)` | the notes the channel still has, the one it plays counted: a long tune is fed as this goes down |
| `snd_stop(channels)` | `Sound.Stop()`, `Sound.Stop(channels)` | the channels of the bits (1 A, 2 B, 4 C; 7 all) drop their notes and are silent: an effect that cuts off the one before |
| `snd_close()` | `Sound.Close()` | silence; the sound is free for another program |

**Whose it is.** The sound is one program's at a time, from its first `snd_play` until `snd_close` or its end (also by CTRL+C or a fault: the system silences the chip). Another program gets `EBUSY` meanwhile (in C#, `InvalidOperationException`). While no program has it, the terminal's bell sounds: the character 7 (BEL, `\a`, `Console.Beep()`) makes a short beep, on any console or window. `snake` beeps that way, and so does its C# twin under .NET on a PC.

**Songs.** The desktop's Music ([DESKTOP.md](DESKTOP.md)) writes songs of three voices with instruments, drums, arpeggios and vibrato, and gives them to a C++ program as a header (File, For C++). `music.h` plays them, a second of notes ahead, so a game only calls it at every picture:

```cpp
#include <music.h>
#include "tune.h"                       // const char tune[] = {...}

mus_open(tune);
mus_start(0, 0);
for (;;) {
    gfx_wait();
    mus_poll();
    // ... the game ...
    if (hit)
        mus_effect(2, bang, 1);         // a note of snd.h on channel C: the song goes on under it
}
mus_stop();
```

The song itself is some hundred bytes a pattern (192 each, 272 for its instruments), `music.h` some 5K of code. For SuperBASIC, File, For SuperBASIC writes a program with the tune's bytes, which `music @tune` plays.

`comet` chirps when a star is caught (a tone that rises: slide −12), crashes when a rock hits (a noise on C and a falling tone on B), and plays a few notes when a game begins and ends.

## 6. Scrolling

`gfx_scroll(offset)` (`Screen.Scroll`) tells the CRTC where the picture starts: 0 to 2047, even. 80 moves it up by a row of 8 lines. The hardware does this without copying a byte. The offsets of `gfx_at` do not follow it: after `gfx_scroll(off)`, the byte shown at x, y is at `((y & 7) << 11) + ((off + (y >> 3) * 80 + x) & 0x7FF)`, because each of the 8 blocks of 2048 bytes wraps around on its own. A line that crosses the end of its block has to be drawn in two pieces.

## 7. Sprites from pictures: mksprite.py

`tools/mksprite.py` (on the PC; it needs Pillow) turns a PNG into sprite bytes:

```
tools/mksprite.py ship.png --mode 0 --pens 0,24,20,6,26 -o ship.h          # C++
tools/mksprite.py ship.png --mode 0 --pens 0,24,20,6,26 --cs -o Ship.cs    # C#
tools/mksprite.py sheet.png --mode 1 --frame 16x16 -o hero.h               # a sheet of frames
tools/mksprite.py title.png --mode 0 --no-mask --raw --screen -o TITLE.SCR # a whole screen, to read at run time
```

Every pixel takes the nearest of the pens (`--pens`: their colours, the firmware's numbers, pen 0 first; without it, the colours `gfx_open` sets). A transparent pixel (alpha under 128, or the colour `--key` names) leaves the screen as it is: the result is pairs of mask and picture bytes for `gfx_blitm`. With `--no-mask` it is the picture alone, for `gfx_blit`, and transparent pixels are pen 0. The C++ header has the array and `NAME_W` (bytes), `NAME_H` (lines), `NAME_FRAMES` and `NAME_SIZE` (bytes of a frame); the C# class has `Data`, `W`, `H`, `Frames` and `Size`. `comet`'s pictures are [sdk/examples/comet/items.png](../sdk/examples/comet/items.png) and [ship.png](../sdk/examples/comet/ship.png); `make sprites` makes them into `items.h`, `ship.h`, `Items.cs` and `Ship.cs`.

## 7a. Many sprites over a background: Scene and Font (C#)

A tower defence or a shooter in C# has dozens of things moving over a map of tiles, and drawing each with `Blit`, `Save` and `BlitMasked` would take a C# statement per byte. `LinCPC.Graphics.Scene` does it in the C library (`gfx_scene` in `sdk/lib/libc.asm`):

```
var scene = new Scene(0, 16, 20, 14, 4, 12, tiles, map, images, 78);  // at x 0, y 16: 20 x 14 tiles of 4 x 12
scene.Put(0, x, y, image);          // sprite 0 shows that image at x (bytes), y (lines) of the map
scene.Hide(1);                      // sprite 1 shows nothing
map[r * 20 + c] = 5; scene.Touch(c, r);   // a tile changed
scene.Flush();                      // what changed, on the screen
```

`tiles` holds the tiles one after the other (w × h bytes each); `map` a tile number for each cell. `images` starts with 4 bytes for each image: its place in `images` (2 bytes), its width in bytes and height in lines, then the pictures; pen 0 is transparent (`mksprite.py --no-mask`). `Flush` draws again every cell under a sprite that moved, changed its image or appeared or went, and every cell that was touched: a row of such cells is put together off the screen, the tiles and then the sprites over them in the order of their numbers (the last on top), and written in one go, so nothing is seen half drawn. `TouchAll()` after the screen was lost. `Cover(row, rows)` keeps `Flush` off rows the program draws itself for a while (a message over the map); `Cover(0, 0)` gives them back, and what was touched there is drawn again. `Sprites` is the table itself, 8 bytes a sprite (x, y, image, 255 for none, and five of the scene's): a game with many sprites sets them there, without a call each.

`LinCPC.Graphics.Font` writes text in a font of the program's own: glyphs of one byte a row (the leftmost pixel in bit 7), `height` rows each, `width` pixels wide on the screen. `SetPens(ink, paper)`, then `Write(x, y, text, from, count)` on the screen or `Render(array, offset, stride, text, from, count)` into memory (into tiles, say); text is glyph numbers. `sdk/vrouves` uses both: the village is a Scene of 78 sprites, the bars and the banner are written in the game's own font.

`LinCPC.Graphics.Rle` unpacks pictures kept in run-length coded lines, a line at a time: in the data a byte 1-127 is that many bytes as they are, 129-255 the next byte (n - 128) times, 128 the end of a line and 0 the end of the picture. `Rle.UnpackLine(data, at, line, to)` writes the line into `line` from `to` and gives where the next one starts, or -1 at the end of the picture; the unpacking is the C library's (`gfx_unrle`). The title of `sdk/vrouves` reads its village 512 bytes at a time this way, unpacks eight lines and draws them with one `Blit`. In Mode 0, `Font` makes a table of the two screen bytes for each four pixels of a row once a call, and a glyph's row is then two lookups.

## 8. Building

```
tools/lcc.py comet.cpp -o COMET --pages 8
tools/lcs.py comet.cs comet/Items.cs comet/Ship.cs -o COMETCS
```

`gfx.h`, `snd.h`, `LinCPC.Graphics` and `LinCPC.Audio` are for the compilers on the PC. `cc`, the compiler on the CPC, does not have them: its C library has no room left. A C# game needs a RAM expansion, as C# programs generally do.

A C# game also runs on the PC, under .NET 10, in a window at twice the CPC's size, drawing the same bytes as on the CPC: `tools/pccs.py`, `make pc-vrouves`, `make pc-comet` ([CSHARP.md](CSHARP.md), section 9a).

## 8a. From the desktop's start menu

A game takes the whole screen, which the desktop holds while it runs. An entry of the start menu whose command starts with `=` has the desktop step aside (desk 2.31, [DESKTOP.md](DESKTOP.md)): it gives the screen and the console back, a shell runs the game there, and the desktop is drawn again when the game ends. The file is four lines in `/usr/share/desk/apps`, as any entry's: the name, the command, an icon, the category.

```
Comet
=/usr/bin/comet
play
Games
```

The packages `blocks`, `bricks`, `boxes`, `comet`, `cometcs`, `vrouves` and `vrouves2` bring theirs. A game needs nothing for it: it is started as from a console.

## 8b. Three games to read

`sdk/games` has three more in C++ (plan item 224), a file each, on the disc `dist/lincpc-games2.dsk` with their packages. `play.h` is what they share: the best scores in a file of the player's home, the keys of a frame (`down`, `hit`, and `again` for a key that repeats), numbers, and letters drawn in a tenth of `gfx_text`'s time.

| | what it shows |
|---|---|
| `blocks.cpp` | a field of squares: what should be on the screen is kept beside what is there, and only the squares that differ are drawn |
| `bricks.cpp` | things that move over a picture: `gfx_save` keeps what is under each, `gfx_blitm` draws it through its mask, `gfx_blit` puts back what was there; places and speeds in sixteenths of a pixel; two pictures of the ball for an even and an odd pixel; the mouse |
| `boxes.cpp` | tiles from a PNG, steps that can be taken back, rooms as text. `boxes/make.py` made the rooms: it pulls the boxes away from their goals in every possible way and keeps the state that is most pushes away |
| `boxedit.cpp` | the editor of its rooms (plan item 239): `boxes/board.h` is what the two share, the squares and the steps, and a file of rooms read a line at a time, so that it may be longer than the memory; what is changed is written past the old one into a second file |

**The time of a frame.** `bricks` ran at 25 pictures a second at first and runs at 50 now. Nothing in it was slow; everything together took 22 milliseconds, and a frame has 20. What went: a dozen calls a frame that asked for keys while no key was down (`p_isdown`, `p_isnew`), the first line written whole for every brick (now the letters that differ), signed shifts and divisions where nothing can be negative.

`make test-games` plays them: a program reads the picture, pen by pen, and presses keys. It fills eleven rows in `blocks`, clears a wall in `bricks` with a bat that computes where the ball will come down, solves all 24 rooms of `boxes` on the PC and walks through the first three on the CPC. `make test-boxedit` draws a room key by key, hears what it lacks, does it, saves it and plays it; and plays and changes a file as somebody else would have written it.

## 9. How it works

The kernel keeps the gate array's mode in a variable, `ga_mode`, where it used to write Mode 2 as a constant (the M4 driver, the console switch). `gfx_open` is system call 58 (`gfx`, `src/k2/gfx.asm`). It checks that the caller is in the foreground of the console on the screen, takes the console off the screen (it stops being `TF_VISIBLE`, so output goes into its cells only), and sets the mode, the pens and a blank screen. A console switch (`disp_switch`) puts Mode 2 and the consoles' colours back first, and coming back to the program's console shows its picture again, blank, with `gfx_lost` set for `gfx_wait`. `do_exit` and `exec` give the screen back. The drawing routines are in `src/low/ulib.asm`. With a RAM expansion the screen is base RAM page 1, which they map into the window around each line. A program of one part keeps its data in the window too, so for such a program the lines go through a buffer on its stack, which is in HIGH. More is in [ARCHITECTURE.md](ARCHITECTURE.md), section 3.

The sound is system call 59 (`snd`, `src/k2/snd.asm`), and it only puts notes into queues in LOW. The AY sits behind the PPI, which the 50 Hz keyboard scan drives, so the chip is touched in one place only: `snd_tick` (`src/low/snd.asm`), in the interrupt right after the scan. It takes the next note of a channel that has finished, writes the periods, the volumes and the mixer (leaving the AY's port A an input, for the keyboard), and moves every note a frame on. When nothing plays any more it writes the silence once and rests.

`make test-gfx` (`tests/gfx.py`) tests all of it in the emulator, with a RAM expansion and without one: a program in C++ and one in C# draw, lose the screen and get it back, end in each way, are refused in the background, a third (C#) puts a Scene and a Font on the screen, moves a sprite, covers a row, notices a short press and the screen's return through `Check`, and the two `comet`s are played. `make test-vrouves` plays Let's Go for Vrouves (USAGE.md). `make test-snd` (`tests/snd.py`) reads the AY's registers frame by frame while a C++ program and a C# one play (the periods, the volumes as they fade, the slide, the noise, the mixer), checks a full queue, stop, `EBUSY`, the end without `snd_close` and the bell, and moves the joystick at a raw reader.
