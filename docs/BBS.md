# A BBS, and calling others

Plan item 259: the packages `bbs` and `telnet`. Both want a RAM expansion and the M4 Board.

## Calling

`telnet bbs.example.org`, `telnet 192.168.1.30 6400`, or `telnet` alone, which shows the last nine calls with a number each. On the desktop it is **Telnet** in the start menu. Letters and frames of old PCs (CP437) are shown with what the CPC's font has, colours as light and dark; whether they are that or UTF-8 is seen from what comes (`-c`, `-u` say it).

CTRL+] and then a key: Q ends the call, R receives a file by XMODEM (tell the other side to send first), S sends one, E shows what you type or does not.

## Having one

```
root@lincpc:/root# cpk install bbs
root@lincpc:/root# bbs
root@lincpc:/root# service bbs start
```

The first user that is made, at the Amstrad itself, is the keeper. Then others call with `telnet`, on port 6400: two at once, while you work on. They find boards with messages (a `>` before what is quoted, as it was), private mail, files with a line about each, games, news, who is here, and a place to talk. Their terminal is asked what it can: with colours and a cleared screen, or as plain lines; UTF-8, or Greek in Latin letters.

**`/etc/bbs.conf`**

| | |
|---|---|
| `name`, `port`, `lines`, `minutes` | what it is called; 6400; how many at once, 1 to 3; the length of a call |
| `dir`, `user` | where its files are (`/var/bbs`; on the SD card they outlive a reset: `/mnt/BBS`); as whom it runs (`bbs`) |
| `new no`, `uploads no` | nobody new gets in; nobody sends files |
| `board NAME` | a board, eight at most |
| `door NAME\|PROGRAM ITS WORDS` | a game, or whatever wants no more than a terminal: the Z-machine's adventures, SuperBASIC programs that only print |

`welcome.txt` in its directory is shown to everybody who calls, `news.txt` after the name, `files/` has the files. The keeper's menu (X) lists the users, bars one or lets one in again, gives a new password and writes the news.

**Who may do what.** All of it runs as the user `bbs`, which owns nothing but that directory. The BBS's users are its own, not the system's: their passwords are kept as a hash with a salt, a wrong one costs two seconds, and four end the call. Over telnet they travel as they are, so nobody should use one that serves elsewhere. For callers from outside your router has to pass the port on; think first about what a door lets them do.

## How it is made

`bbsd` waits for calls and starts `bbs -l N` for each, whose input and output are the connection. A game may want 96 pages of memory, more than lie beside anything: so `bbs` makes room for `bbsdoor` (exec), which starts the game on a terminal of its own, carries its letters, and becomes `bbs` again at the end.

XMODEM (`sdk/bbs/xmodem.h`): with CRC or the older sum, 128 or 1,024 bytes a block. In 1984 with the M4 a file goes at 380 to 690 bytes a second.

`make test-bbs` builds the same sources on the PC, with the sanitizers, and calls them; `make test-bbs1984` calls LinCPC in 1984, two at once, with files, a game and talk, and calls a BBS on the PC from there. **Not tried**: the BBSs of the world, a real CPC.
