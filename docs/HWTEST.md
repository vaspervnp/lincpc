# hwtest: does LinCPC work on your CPC?

LinCPC is built and tested in emulators. `hwtest` finds out whether it does the same on a real CPC 6128, with the boards that are in it: the memory, the M4 Board's card and network, the SYMBiFACE II's clock and mouse, the floppy drive, the screen, the sound, the keys. It writes a report, `HWTEST.TXT`, to the SD card, or to the disc in drive A when there is no M4 Board.

There are two ways to run it.

## The test disc

`dist/lincpc-test.dsk` (`make hwtest`) starts LinCPC and the test. It leaves the machine's own system alone: what it saves is called `LCTEST.SAV`, not `LINCPC.SAV`, and it starts no services and nothing from the card's `/usr`. The disc has to be writable.

- **From a floppy**: write the image to a disc, put it into drive A, `RUN"LINCPC"`.
- **From the SD card**: copy `lincpc-test.dsk` to it, and the folder `dist/hwtest` as `HWTEST` (LinCPC does not see into the image). Then `|CD,"LINCPC-TEST.DSK"` and `RUN"LINCPC"`.

With a RAM expansion the test starts by itself, on the second console. Without one there is no room for that: log in as `root`, password `lincpc`, and it starts.

At the end it asks whether to restart the CPC. After `RUN"LINCPC"` it then looks whether the saved system has come back whole, and adds that to the report. `LCTEST.SAV` and `LCTEST.LOG` on the card can be deleted afterwards.

## The package

On a machine that has LinCPC already:

```
root@lincpc:/root# cpk install hwtest
root@lincpc:/root# hwtest
root@lincpc:/root# hwtest -a                    only what needs nobody in front of the machine
root@lincpc:/root# hwtest card network          these two
```

It needs a RAM expansion, and root. The saved system is not tested here.

## The tests

| | What it does | What you do |
|---|---|---|
| `machine` | memory, boards, the type of the CRTC, the speed of the Z80; the kernel's log goes into the report | |
| `memory` | everything that is free: written, read back, and once more with every bit turned round. About two minutes for each megabyte; ESC leaves it | |
| `clock` | the battery, ten seconds against the CPC's interrupt, the time set with `date` to the end of a February and set back | |
| `card` | a file of 80K written and read, read from the middle, renamed, its mode changed; a folder; the speed | |
| `floppy` | a file of 12K on the disc in drive A, read back after the disc was let go, and deleted | a disc that can be written to |
| `network` | a name looked up, a file fetched from the site of LinCPC, a connection from outside | open the address it shows in a PC's browser |
| `screen` | sixteen colours, twice, in Mode 0; four in Mode 1; a picture that the CRTC moves | look, and answer Y or N |
| `sound` | the three voices, and the noise | listen, and answer |
| `keys` | every key, and the joystick | press each once |
| `mouse` | right, away from you, both buttons | move it |

A question that nobody answers does not stop it: the report says `nobody answered`. What the machine has not got is `not here`. A line with `FAULT` says what was wrong.

Before and after each test the report is written and closed. If the machine stops in the middle, the last line says in which test.

A plain 6128 without an expansion has 6K free for files, and the memory test sees no more than that and the 7K of a program; the rest is the running system. There the tests `clock`, `card`, `network` and `mouse` are left out.

**In an emulator** the report has faults that are the emulator's: the clock usually cannot be set, and 1984 on Windows cannot delete a folder of the card.

The programs are in `sdk/hwtest`, one for each test. `make test-hwtest` runs the disc in the headless emulator, with and without an expansion, `EMU1984=... make test-hwtest` also in 1984 with its M4 Board.
