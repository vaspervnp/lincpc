# SuperBASIC

SuperBASIC is a BASIC for games: labels instead of line numbers, procedures, bytes and fixed-point numbers, pictures, sprites, tiles, sound. The language is that of SuperBasic CPC, a project of its own, which compiles it to Z80 code on a bare CPC; its `docs/REFERENCE.md` and `docs/LANGUAGE.md` describe every statement. On LinCPC it is three programs:

| | |
|---|---|
| `sb FILE.SB` | runs a program, on the console or in a window |
| `desksb [FILE.SB]` | the editor on the desktop: help, words completed, Run and Check |
| `sbsprite [NAME]` | the sprite editor, on a screen of its own in Mode 0, 1 or 2 |

```
cpk install superbasic      (sb, sbsprite, the help and three examples in /usr/share/sb)
cpk install desksb          (the editor on the desktop; it needs desk)
```

They need a RAM expansion: `sb` is 53K of program and 24K of memory.

```
root@lincpc:~# cp /usr/share/sb/examples/ball.sb . ; sb ball.sb
```

## 1. sb, the interpreter

`sb FILE.SB` reads the program, makes tokens of it, ties its blocks together and runs it. A mistake is reported with its line (`Syntax error in line 12`, `Subscript out of range in line 40`) and the status is 1. CTRL+C stops a program.

| | |
|---|---|
| `sb FILE.SB` | run it |
| `sb -c FILE.SB` | only look for mistakes: `FILE.SB: in order, 32 lines, 735 bytes as tokens, 112 of data, 12453 free` |
| `sb -w FILE.SB` | run it and wait for a key at the end (the editor's Run: the window would close with the program; a picture that stayed until a key was pressed has had its key) |

`sb -c` finds what can be found without running: characters and words that are not the language's, a name where a statement should be (`prnt x`), labels that are missing or defined twice, blocks that are not closed, declarations, pictures' rows. What is wrong inside an expression is found when the line runs.

**Text** goes to the terminal: `print`, `locate`, `cls`, `pen` and `paper` (inverse video with pen 0 on another paper), `inkey$`.

**The screen of its own.** `mode 0`, `mode 1` or `mode 2` takes the whole screen in that mode, as a game does ([GAMES.md](GAMES.md)): 160×200 in 16 pens, 320×200 in 4, 640×200 in 2. From then on `print` draws on it in the system's font, 20, 40 or 80 columns, and it scrolls at the bottom. A program that draws without having said `mode` gets Mode 1, as on the CPC. When the program ends the picture stays until a key is pressed; then the console is back as it was. Where there is no screen to take (a Terminal window of the desktop, telnet, a program started with `&`), nothing is drawn, the text goes to the terminal, and the program runs on. On the desktop the editor's Run gives a program that draws the whole screen (below); a start menu entry can too, with `=` before its command (`=/usr/bin/sb -w /root/game.sb`: [DESKTOP.md](DESKTOP.md)). Text that is sent to a file (`sb p.sb > out`) goes there whatever the screen is.

**Windows on the desktop** (superbasic 1.3, plan item 186). With the desktop running (`startx`), a program opens windows on it, puts controls in them and waits for what the user does:

```
w = window("Greeting", 20, 40, 30, 46)
wlabel(w, 2, 4, "Your name:")
f = wfield(w, 13, 2, 15, "")
ok = wbutton(w, 2, 18, 8, "Greet")
msg = wlabel(w, 2, 34, "")
repeat
  e = event(-1)
  if e = EV_ENTER then n$ = evtext$
  if e = EV_CLICK and evctl = ok then wtext w, msg, "Hello, " + n$
until e = EV_CLOSE
```

![A window of a SuperBASIC program: a button, a field, a list, a grid, a label](img/sb-window.png)

| | |
|---|---|
| `w = window(title$, x, y, width, height)` | a window: its number. Shown, whole, when the program first asks for an event. 15 at most |
| `n = wlabel(w, x, y, text$)` | a line of text. Each control's value is its number; as a statement, `wlabel(w, 2, 4, "Name:")`, the number is not kept. A window holds 10 controls |
| `n = wbutton(w, x, y, width, text$)` | a button: a click is `EV_CLICK`, `evctl` the button |
| `n = wfield(w, x, y, width, text$)` | a line to type in (32 letters): RETURN in it is `EV_ENTER`, `evtext$` what was typed |
| `n = wlist(w, x, y, width, rows)`, `wadd w, n, text$`, `wclear w, n` | lines to choose from: a click is `EV_SELECT`, `evkey` the line from 0 |
| `n = wgrid(w, x, y, columns, rows)`, `wput w, n, row, column, text$` | cells of text, a letter each: a click is `EV_GRID`, `evkey` the row and `evcol` the column, from 0 |
| `wtext w, n, text$` | another text for a label or a button; `n` = 0: the window's title |
| `wmenu w, "File\|Open\|Save"` | a menu on the window's bar (four at most, before the window is shown): an item is `EV_MENU`, `evctl` the menu and `evkey` the item, from 0 |
| `wclose w` | closes a window (they all close when the program ends) |
| `e = event(t)` | what happened, waiting up to `t` fiftieths of a second (-1: for ever): 0 nothing, `EV_CLICK`, `EV_CLOSE` (the window's close box; with `evwin` 0 the desktop is ending), `EV_KEY`, `EV_ENTER`, `EV_SELECT`, `EV_MENU`, `EV_GRID` |
| `evwin`, `evctl`, `evkey`, `evcol`, `evtext$` | the last event's window, control, key or line, column, text |

Across, places and widths count letters of the desktop (four pixels, 80 to the screen); down, lines of the screen (a row of text is 8 high, a button 12, a list's row 9, a grid's 7). These are the functions of `desk.h` ([DESKTOP.md](DESKTOP.md)), under names that start with `w` because `label`, `list`, `grid` and `menu` are names programs give their own things; the events' names are numbers when the line is read and cost the program none of its 160 names.

The program runs where `sb` runs: from the editor's Run, or as `sb file.sb` in a Terminal window, and `print` still writes there. Without a desktop it stops with `No desktop here (startx)`. `/usr/share/sb/examples/guess.sb` is a whole one, and it is in the start menu under Games (**Guess the number**, with the package `desksb`): a program gets there with a file in `/usr/share/desk/apps` whose lines are its name, `/usr/bin/deskterm /usr/bin/sb /path/program.sb`, an icon's name and its category (`sdk/desk/sbguess.app`). The Terminal window that `sb` runs in is the program's console and closes with it. (`sb` needs 96 pages, and the desktop itself starts programs of up to 41: so the Terminal, which is small, starts it.) `make test-sbwin` checks all of it.

**A window drawn with the mouse** (desksb 1.12, plan item 249). In the editor, *Run > Window* opens the **Window designer**. What a window can hold stands on the left: click one, then the place where it goes. There it is dragged, or moved with the cursor keys; its blue corner sizes it, and so do SHIFT and the cursor keys; the window itself has a corner too. Under the picture are its **Text** (RETURN takes it; a menu's is like `File|Open|Quit`) and its **Name** in the program. TAB goes to the next thing, DEL takes one away, and with an item of *Put in* and RETURN a thing goes under the last one, with no mouse. **Done** closes it, and the lines are in the program, where the cursor was: the window, its menus and its things, and a loop that waits for its events with a line for each (*Design > Window only* leaves the loop out).

With the cursor on a line of a window that is in the program already, *Run > Window* opens that window, and its new lines take the place of the old ones. It reads lines whose places are numbers, as it writes them; what it does not understand (a remark, a sum in the place of a number) it leaves as it is, after the window's lines. From the start menu (Development) it works alone: **Copy** puts the lines in the clipboard, and *Design > From the clipboard* reads them there.

![The designer: a label, a field and a button of a window](img/sb-form.png)

### What is as in SuperBasic CPC

Everything of its reference that is not in the next list: labels (`:name`, `:.name` inside a procedure), whole numbers, bytes, fixed point (`x!`, sixteenths), strings and their capacity, arrays of one or two dimensions, `const`, procedures with parameters and `local`, `data` `read` `restore`, `if` on a line and as a block, `while` `repeat` `for` and `exit`, `on ... goto/gosub`, `every` and `after`, the string functions, `sin` `cos` `rnd`, `bytes` `words` `pixels` `pixelsm` `incbin` `include`, `load` and `save`, `plot` `line` `fill`, `blit` `blitx` `blitm`, `preshift`, `sprite` `spriteoff` `sprites` `collide`, `tileset` `tile` `drawmap` `mapget`, `scroll`, `key` `joy`, `ink` `border`, `sound` `env` `sfx` `music`. The tests of SuperBasic CPC's own text programs pass here (`make test-sb`).

### What is different

- **An address is a place in the program's own memory**, not in the CPC's: `@label` and `@array(0)` give it, and `peek`, `poke`, `dpeek`, `dpoke`, `load`, `save` and the pictures take it. There is no screen memory to poke, and no firmware: `call`, `inline` and `bank` say `Not in this version yet`.
- **`point(x, y)`** is new: the pen of a pixel, −1 off the screen.
- **`flip` does nothing**: there is one screen, and what is drawn shows at once.
- **`scroll across, down`** moves the picture itself, row by row (a few frames), and what comes in is the paper colour; the CPC's display chip is not asked, so nothing wraps round.
- **`ink` and `border` take one colour**: a second one (flashing) is read and left out.
- **Sound** is played by the system's sound queue ([GAMES.md](GAMES.md), section 5). Of a tune's or an effect's bytes the notes, rests, volume, noise, tempo and the slide's low byte are played; an envelope whose sustain is below 15 becomes a fade; arpeggio, vibrato and the chip's own envelope are read and left out. A `sound` without a length lasts 255 frames. The notes are queued a quarter of a second ahead, at each `frame` and every forty lines of the program.
- **`frame`** waits for the next fiftieth of a second of the system's clock; a turn of a game's loop takes several (see Speed).
- A set made by `preshift` starts with the byte 255: a plain picture cannot be 255 bytes wide, so `blitm` and `sprite` tell them apart. The room it needs is as in the reference.

### Limits

The tokens of the program and all its data (variables, arrays, `bytes`, pictures, what the sprites cover) share 12,840 bytes (13,300 before the desktop's words, whose room this is); `sb -c` says how many are free. 160 names, 100 labels, 48 calls deep, 8 timers, 16 sprites. An expression nests 10 deep.

### Speed

`sb` is an interpreter, and the CPC version is a compiler: a program runs several times slower here. The statements a loop is made of are run by a core in assembly: whole numbers, bytes, plain variables and arrays of one dimension, `+ - *`, the comparisons, `and`, `or`, brackets; `next`, `if`, `while`, `until`, `goto`, `gosub`, `return`. Everything else is C++: strings, fixed point, functions, `/` and `mod`, `print`, procedures, the screen. Measured in the emulator (a 4 MHz Z80):

| | |
|---|---|
| `next` of an empty loop | 0.26 ms |
| `a = i` | 0.25 ms |
| `a = a + i` | 0.48 ms |
| `if i > 5000 then ...` (false) | 0.53 ms |
| `gosub` and `return` | 0.39 ms |
| `f(5) = 1` (an array of bytes) | 0.52 ms |
| `a = abs(i)` (a function: C++) | 2.1 ms |
| a procedure called and back | 1.3 ms |
| the sieve of 8190 numbers (`tests/sb/sieve.sb`) | 50 s (165 s before the core in assembly, 473 s in the first version) |
| a turn of a game: two sprites moved, two keys asked, four sums, `sprites` | 2.1 frames |

A program is as fast as its loops keep to what the core knows: whole numbers and bytes, no functions in the innermost loop. On the screen it is the drawing that takes the time.

**Before it runs, a program is read**: its lines are made tokens of, the declarations and the pictures laid out, the blocks tied together. The system takes 2.7 s to load `sb` itself; the reading takes about 0.8 s for a thousand bytes of program (superbasic 1.5: three to four times faster than before, plan item 196). `sb -c` on a console, from the command to its answer:

| | before | superbasic 1.5 |
|---|---|---|
| 3 lines | 2.7 s | 2.7 s |
| `/usr/share/sb/examples/ball.sb` (32 lines) | 6.3 s | 3.8 s |
| a game of 110 lines (3.5 K) | 11.8 s | 5.3 s |
| a game of 209 lines (6.4 K) | 20.5 s | 7.9 s |

**The second start is faster** (superbasic 1.6 on base 0.9.7 with a RAM expansion, plan item 198). `sb` is built with `lcc --keep`: when it ends, the system keeps its code in memory, and the next start finds it there instead of loading 64K from the file. Of the 2.7 s of a start, 1.7 go: `sb -c` on five lines answers in 1.0 s, on the game of 209 lines in 6.3 s. The memory counts as free meanwhile and is given to whatever needs it ([SDK.md](SDK.md), `--keep`).

From the editor, Check takes a little longer than that. `sb`'s memory lies over the editor's and the desktop's, and whenever one of them ran the two changed places, a third to half a second each time in which `sb` stood still: the editor looked for the answer ten times a second, the desktop woke every five. Now neither wakes while `sb` works (desksb 1.9, desk 2.32, plan item 197: the editor sleeps until the check's script ends a `sleep` that the editor started; the desktop sleeps until its clock's minute): the game of 209 lines is checked in 8.7 s (34 s at first), `ball.sb` in 4.6 s (9.5 s), five lines in 3.5 s. Those are a first Check; from the second on, with `sb`'s code kept: 6.7 s, 2.7 s and 1.5 s.

## 2. desksb, the editor on the desktop

Start menu, Development, SuperBASIC; or `desksb file.sb` in a Terminal. It is Notepad's editor (a program of up to 6,000 bytes: the desktop starts programs of 41 pages at most), with the desktop's file dialog for `.sb` files under File, Open and Save as, and the file's name in the title. It adds:

| Key | Menu | |
|---|---|---|
| `TAB` | | Completes the word at the cursor: a word of the language, or a name the program already has. When several fit, as far as they agree, and they are listed under the text. With no word before the cursor: two spaces. |
| `CTRL+W` | Help, This word | How the word at the cursor is written, and what it does. |
| `CTRL+A` | Help, Help pages | The help's book, in a window of its own, open at the page of the word at the cursor (below). |
| `CTRL+K` | Run, Check | Saves, and has `sb -c` look for mistakes: the status says what and where, and the cursor goes to that line. |
| | Run, Compile | Saves, and has `sbc` make a program of it (section 4); a mistake is shown as Check shows one (desksb 1.11). |
| `CTRL+R` | Run, Run | Saves, and runs the program: in a Terminal window, which stays until a key is pressed; or, if the program draws, on the whole screen (below). |
| `CTRL+S` | File, Save | |
| `CTRL+C`, `CTRL+X`, `CTRL+V` | Edit: Copy, Cut, Paste | What is selected goes to the desktop's clipboard, or comes from it: also a program's lines copied in the help (below), and text of Notepad or Markdown. |
| SHIFT and a cursor key; the mouse held | Edit: Select all, Select word, Select line | Selects text (pale on blue); what is typed takes its place. The hint lines name the keys when something is selected, and Help, Keys shows them the second time it is asked. |

**A program that draws runs on the whole screen** (desksb 1.7, superbasic 1.4, desk 2.31). Run looks through the program: if it says `mode`, `plot`, `line`, `fill`, `blit`, `blitx`, `blitm`, `sprites`, `tile`, `drawmap`, `scroll` or `preshift` (outside a string and a remark), the desktop gives it its screen, as it does for a game from the start menu, and sleeps. The program has the keys, the joystick and the sound. At its end the picture stays until a key is pressed, and the desktop is back with its windows as they were. A mistake while it runs shows on the console with its line, and waits for a key; `CTRL+C` ends a program that does not end. Any other program runs in a Terminal window as before. A program whose drawing is all in a file it includes says `mode` itself to be given the screen.

The words and what is said of them are a text file, `/usr/share/sb/help.txt`: a word, how it is written, what it does, with a TAB between them.

### The help's book

`sbhelp` (Start menu, Development, SuperBASIC help; `CTRL+A` in the editor; `sbhelp word` in a Terminal) shows the help as a book of 132 pages. **A program's lines have a button, Copy**, at the right of the line above them (desksb 1.6, plan item 191): a click on it puts those lines in the desktop's clipboard and the button says Copied; `CTRL+V` in the editor pastes them into the program. `CTRL+C` in the help copies the first such lines in sight.

![The help's contents page](img/sbhelp-contents.png)

![The page of print](img/sbhelp-print.png)

![A program's lines and their Copy button](img/sbhelp-copy.png)

- **Subjects**, thirteen pages that explain: getting started, numbers and strings, operators, the screen, pictures and sprites, sound, the keyboard and joysticks, memory, time, speed, the messages of `sb`, what differs from SuperBasic CPC, the editor.
- **Categories**, the words by what they are for: the program's flow, variables, procedures, text, the screen, drawing, sprites, tiles and maps, sound, time, keys, memory, maths, strings, operators. Each lists its words with a line about each.
- **A page for every word**: how it is written, what it does, an example that is a whole program, the words that go with it, its category, the word before and after.
- **An index** of every word, in the order of the alphabet.

A blue, underlined word is a **link**: click it, or move to it with the cursor keys (or TAB) and press RETURN. **Back** (the button, the left cursor key, DEL) goes to the page before, twelve pages deep; **Contents** and **Index** are buttons. SPACE turns to the next windowful of a long page, the scroll bar and the cursor keys move through it.

**To look for something, type**: the names of words and pages that have those letters are listed as you type (letters typed faster than the list is drawn are taken together), each with what it is, and RETURN opens the first (or the one the cursor keys chose). The last line of the list, *Look in the text of every page*, searches the whole book, 57K of text, in under four seconds, and lists the pages that have the text. DEL takes a letter back, ESC empties the search, and with nothing to empty closes the window.

The book is one file, `/usr/share/sb/help.hlp` (its tables first, as the program holds them: six reads open it); it and `help.txt` are made of one source, `sdk/sb/help.src`, by `tools/mksbhelp.py`, which folds the text to the window's width, numbers the pages and checks that every link leads somewhere. `make test-sb` has `sb -c` look at each of its 69 examples.

A window is not a screen: a program that draws (`mode`, `plot`, sprites) shows only its text when it is run from the editor. Write it there, check it there, and run it from a console (`sb file.sb`; CTRL+F2 is the second console).

## 3. sbsprite, the sprite editor

`sbsprite` or `sbsprite NAME`. It takes the screen in the mode of the sheet, so the pixels and the colours are those a program will show.

A **sheet** is up to 64 pictures of one size in one mode: 1 to 8 screen bytes across (2 to 16 pixels in Mode 0, 4 to 32 in Mode 1, 8 to 64 in Mode 2) and 1 to 24 lines down, 4,096 bytes in all. The picture is drawn large on the left; on the right it is as large as in a program, with the pens under it. Three lines at the bottom: the picture and how many there are, the pen and its colour; where the cursor is and the sheet's name (`*`: not saved); what was done last.

| Key | |
|---|---|
| Cursor keys | Move over the picture. |
| `SPACE` | A dot of the pen. |
| `DEL`, `CLR` | A dot of pen 0: in a sprite, a hole. |
| `G` | Take the pen of the dot under the cursor. |
| `Z` `X` | The pen before, the next pen. `0` to `9`: that pen. |
| `I` `O` | The pen's colour: the next of the CPC's 27, the one before. |
| `N` `B` | The next picture (a new one after the last), the one before. |
| `F` | Fill from the cursor with the pen. |
| `M` `V` | Mirror left for right; turn upside down. |
| `A` `D` `W` `S` | The picture goes round by a pixel: left, right, up, down. |
| `C` `P` | Copy this picture; paste the copied one here. |
| `E` `U` | Empty the picture; undo (again: do it again). |
| `RETURN` | The pictures in turn where the small one is, six a second, until a key. |
| `H` | The keys, on a page. |
| `ESC` | The menu. |

The menu:

| | File | For | A picture is |
|---|---|---|---|
| `S` | `NAME.spr` | `sprite`, `blitm`, `preshift` | masked: 2 + 2 × *w* × *h* bytes |
| `P` | `NAME.pic` | `blit`, `blitx` | plain: 2 + *w* × *h* bytes |
| `T` | `NAME.til` | `tileset`, `tile`, `drawmap` | its rows alone: *w* × *h* bytes |
| `W` | `NAME.sb` | `include` | lines of SuperBASIC: a label, `bytes w, h` and `pixelsm` rows for each picture |
| `L` | | loads `NAME.spr`, `NAME.pic` or `NAME.til`, the first there is | |
| `N` | | a new sheet: the mode, the width in pixels (made whole screen bytes), the height | |
| `X` | | drops the last picture | |
| `Q` | | leaves (a second `Q` when the sheet is not saved) | |

*w* is the width in screen bytes, *h* the height in lines. In the three binary files the pictures lie one after the other, so picture `n` of a file loaded at `@room(0)` is at `@room(0) + n * size`; 25 bytes follow the last one, which the editor reads back (`SBS1`, the mode, *w*, *h*, how many, the colours of the 16 pens and the border).

```basic
dim byte hero(180)                  ' HERO.spr: one picture of 4 by 16, masked: 130, and the 25
mode 1
load "hero.spr", @hero(0)
sprite 0, @hero(0), 100, 80 : sprites
```

or, with `W`, the pictures in the program's own text:

```basic
mode 1
blitm @hero0, 100, 80
end
include "hero.sb"
```

### The map

`TAB` goes to the map and back. A map is cells, each the size of a picture, and in each cell the number of a picture: the sheet's pictures are its tiles. The screen shows as much of the map as fits above the three lines of text, and a larger map moves by half a screen when the cursor leaves what is shown. A new map is as large as one screen shows.

| Key | |
|---|---|
| Cursor keys | Move from cell to cell. |
| `SPACE` | Put the tile that is shown at the bottom right (in Mode 0 its number only: the text takes the line). |
| `DEL`, `CLR` | Tile 0. |
| `G` | Take the tile of the cell under the cursor. |
| `Z` `X` | The tile before, the next tile. |
| `TAB` | Back to the pictures. |
| `ESC` | The menu: `S` saves the map as `NAME.map`, `L` loads one, `N` is a new map (it asks for the columns and the rows), `Q` leaves. |

A map is 1 to 255 columns and rows, and 2,000 cells at most. Tile 0 is what a new map is full of, so picture 0 of a sheet of tiles is best the empty one. A map and a sheet are separate files with separate names. `NAME.map` is a byte a cell, row after row, and six bytes the editor reads back (`SBM1`, the columns, the rows):

```basic
dim byte tiles(700), land(230)      ' LAND.til: 5 tiles of 4 by 16 and the 25; LAND.map: 20 by 11 and the 6
mode 1
load "land.til", @tiles(0) : tileset @tiles(0), 4, 16
load "land.map", @land(0) : drawmap @land(0), 20, 11
```

## 4. sbc, the compiler

`sbc FILE.SB` makes a program of a SuperBASIC program: machine code, in a file that needs neither `sb` nor the source (superbasic 1.9, plan item 240). It is run by its name, as any other program:

```
sbc ball.sb
ball: 690 bytes of machine code, 32 lines, a file of 47K
./ball
```

| | |
|---|---|
| `sbc FILE.SB` | makes `FILE`, the name without `.sb`, beside it |
| `sbc FILE.SB NAME` | makes `NAME` |

In the editor it is Run, Compile: the status says what was made, or where a mistake is, and the cursor goes there.

**The language is the same.** Everything `sb` can do a compiled program can: text, the screen, sprites, tiles, sound, timers, files, windows on the desktop. What it writes and draws is the same, with the same messages (`Subscript out of range in line 40`). Only the speed differs, so a game needs a `frame` in its loop to run at a pace of its own. One thing is stricter: a mistake inside an expression is found when the program is compiled, not when its line runs. The files that the source names with `incbin` and `include` are in the program; those of `load` and `save` are not.

**What becomes machine code**: whole numbers, bytes and fixed point with all their operators, arrays of them with their bounds looked after, `abs`, `sgn`, `int`, `min`, `max`, `rnd`, `peek`, `poke` and the 16-bit ones, and every word that says where the program goes: `if`, `for`, `while`, `repeat`, `goto`, `gosub`, `on`, procedures. For the statements that draw and make sound only the numbers are worked out in machine code; the drawing is what it was. Strings, `print`, files and the desktop's words are done by the interpreter, a copy of which is in every compiled program: that is why the smallest is 46K, and why a program that mostly prints gains little.

**Speed** (seconds for the statement 20,000 times in a `for` loop; the loop itself is in it):

| | `sb` | compiled | |
|---|---|---|---|
| nothing | 5.4 | 0.58 | 9 times |
| `a = i` | 10.1 | 0.78 | 13 times |
| `a = a + i` | 14.5 | 1.02 | 14 times |
| `if i > 30000 then ...` (false) | 15.5 | 1.34 | 12 times |
| `gosub` and `return` | 14.1 | 1.22 | 12 times |
| `n(j) = i` | 17.1 | 1.80 | 10 times |
| `a = abs(i)` | 46.3 | 1.14 | 41 times |
| `a = i * j` | 16.3 | 2.92 | 6 times |
| `a = i / 7` | 44.1 | 7.02 | 6 times |
| a procedure with a number | 53.1 | 1.44 | 37 times |

The sieve of 8190 numbers takes 3 s (50 s with `sb`). A compiled program starts in some 3.5 s, all of it read from a RAM disc. A turn of a game with two sprites, two keys and four sums takes 1.6 frames instead of 2.2: there it is the drawing that takes the time.

**Limits**: 14,400 bytes of machine code (`ball.sb`, 32 lines, has 690), 14,464 for the tokens and the data together, 640 places that something jumps to, loops 16 deep, 220 calls deep. `sbc` wants 96 pages, as `sb` does, and so does the program it makes. It takes 14 s for a program of 66 lines (`tests/sb/loops.sb`), all files in `/tmp`.

## 5. How it is made

`sdk/sb/sb.cpp` (the interpreter) and `sdk/sb/sbgfx.h` (the screen, pictures, sprites, tiles, keys and sound, over `gfx.h` and `snd.h`), `sdk/sb/sbsprite.cpp`, `sdk/desk/sbedit.cpp` (over `sdk/desk/edit.h`), `sdk/desk/sbhelp.cpp` (the help's book), `sdk/sb/help.src` (the help's text: `tools/mksbhelp.py` makes `help.txt` and `HELP.HLP` of it). `sb.cpp` builds for the PC too (`g++ -DPC -funsigned-char`), with a screen in memory: `make test-sb` runs every program of `tests/sb` there and in the headless emulator, draws on the real screen, drives the sprite editor through its keys and gives its output to a program; `make test-sbdesk` drives the editor on the desktop.

The core in assembly is `sb_fast` and `sb_expr` in `sdk/lib/libx.asm`. It does the common cases and leaves anything else exactly as it found it, for the C++ to do: what a statement means, and every error, is decided in one place, and the PC build runs the C++ alone.

A line becomes tokens once, when the program is read: a keyword a byte, a name a byte and its number, a number three bytes; `if`, `else`, `while`, `for`, `next` and their kin carry the place they jump to, filled in before the program runs, and a one-line `if` learns where its line ends the first time it is false. `sb` is four parts of 15K, and a call from one part into another goes through the kernel (0.2 ms): everything that runs a program (`run`, the expressions, variables and arrays) is in one part, what reads and ties the program in another, the screen in a third. The data is in the program's private memory, 96 pages with the stack.

**The compiler** is `sdk/sb/sbc.cpp`, with `sbwrite.h`, which puts the program together. It has the interpreter's own reading of a program (`sb.cpp` with `SBC` defined): the tokens, the declarations, the blocks. Then it goes through the tokens once and writes Z80 code, with a note for each word that is an address. `sdk/sb/sbrun.cpp` is what a compiled program runs on: `sb.cpp` again, with `RUN` defined, without what reads a program. `tools/mksbrt.py` makes `/usr/share/sb/sbrt` of it, and `sbc` copies that, with the machine code behind its last part but one and the program's data behind the last, and adds to the two tables that say what to relocate. In front of the code stands `sdk/sb/nrt.asm`, in assembler because it is the machine code's own: multiplication, division, the way out to the C++ and back. The compiler builds for the PC too and makes the same bytes there: `make test-sbc` compiles the test programs, the help's examples and programs of random sums, runs them in LinCPC and compares what they write with what `sb` writes.
