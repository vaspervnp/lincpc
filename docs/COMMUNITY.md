# Community: the site of LinCPC, from the Amstrad

People leave what they have made at the site of LinCPC, from the Amstrad itself: programs, pictures, music, source code, and the scores of their games. Two programs do it: `community` on the console, and **Community** on the desktop. They need an M4 Board with its WiFi set up (or an emulator that has one). The site is in this repository too: [web/README.md](../web/README.md).

> **What you send is public.** Everybody can see it, download it and pass it on, and your name is beside it. Send only what you made yourself or may pass on, and nothing personal.

```
root@lincpc:/root# cpk install community               (deskcommunity: for the desktop)
```

## The login

The password of your account is never typed on the Amstrad. Make an account at the site, in a browser on another machine; its page gives you a **code**, which is good for ten minutes and for one login:

```
root@lincpc:/root# community login
The site gives you a code, in a browser on another machine:
  http://lincpc.revive8bit.com/mine
Code: K7QM-2XRD-9HTA
Logged in as maria.
```

The Amstrad stays logged in until `community logout`, or until it is logged out on that page. Each user of LinCPC has a login of their own (`~/.community`).

## On the console

| | |
|---|---|
| `community` | who is logged in, and this list |
| `community login [CODE]`, `community logout` | |
| `community send FILE [TITLE [DESCRIPTION]]` | sends a file. Without a title it asks for the two; before it sends, it says that it will be public and asks. The same file name again changes the work that is there |
| `community list [programs\|pictures\|music\|source\|rooms] [WORDS]` | the newest first, fifteen at a time; words of the title, the file, the description or the person |
| `community show N` | the description of work N |
| `community get N [FILE]` | fetches it. Nobody has looked at what a program does: be careful with it |
| `community remove N` | takes one of yours off the site |
| `community scores` | sends the best that the games have kept in your home directory |
| `community table [GAME]` | who is best: at all games, or the first twenty at one |

`-y` in front (`community -y send ...`) asks nothing. The end of a file's name says what it is: `.scr` a picture (as Paint saves it), `.mus` a song of Music's, `.box` rooms for Boxes (made with `boxedit`; [USAGE.md](USAGE.md), section 18: the site draws them, and takes only rooms that can be played), `.c .cpp .h .cs .sb .bas .asm .sql .md .txt .sh` source, all else a program. A work is one file of 1024K at most, with a name of 14 characters: a program in several files goes as a package or a zip.

The scores are those of `vrouves`, `snake`, `blocks`, `bricks`, `boxes` and Mines (three sizes, in seconds). The site believes what it is told.

## On the desktop

**Community** (`deskcommunity`), in the start menu under Internet:

![Community on the desktop](img/desk-community.png)

- **Show** goes through the kinds and the scores, **Find** asks for words, the arrows turn the pages. A click on a line shows what the work says of itself, the cursor keys go up and down.
- **Get** (or RETURN) asks where the file shall go and offers to open it: a picture in Paint, a song in Music, source in Notepad, rooms in Boxes, if they are installed.
- **Send** asks for the file, its title and a description, says that it will be public, and sends it.
- **Scores**: a click on a game shows its table; **Send mine** sends your own.
- **Log in** asks for the site's code.

## What travels, and what does not

The M4 Board has no TLS, so everything goes over plain http and can be read on its way. Nothing secret is sent, therefore: not the password, which is never typed here, and not the code. What it does not protect: whoever can change what is on its way can change a file while it is fetched or sent (the signature covers a CRC-32 of it, which finds mistakes, not forgeries).

**`/etc/community`**, if there is one, has another address for the site (`http://192.0.2.7:5080`).

### The login

The code is twelve letters and digits (no I, O, 0, 1), 60 bits by chance. `SHA` is SHA-256, `HMAC` HMAC-SHA-256, both in hexadecimal.

1. The Amstrad sends `POST /api/login` with `find name`: *find* is the first 16 digits of `SHA("LinCPC find " + code)`, *name* that of the machine.
2. The site looks the code up by it, uses it up, and answers `id nonce user proof`.
3. Both make the key: `SHA("LinCPC key " + code + " " + nonce)`, 32 bytes. *proof* is the first 32 digits of `HMAC(key, "id nonce user")`: only the site can know it.

### A signed request

It is a POST with the line

```
Device: id count signature
```

*count* is larger than in any request before; *signature* is the first 32 digits of `HMAC(key, "POST /path count length crc")`, with the length of the body and its CRC-32 in 8 digits. A count that was used already is answered with status 409 and `count N`: an Amstrad that was switched off before its files were saved goes on from there. After 401 it is logged out.

### What can be asked

Lines of text in UTF-8, their fields parted by tabs. An error is a line of English with a status from 400 on.

| | Answer |
|---|---|
| `GET /api/works?kind=&q=&user=&page=` | up to 15 lines `id kind size user file title`, then `more` or `end` |
| `GET /api/works/N` | that line; `date fetched`; the description |
| `GET /api/works/N/file` | the bytes |
| `GET /api/scores` | `game name unit best user` for each game |
| `GET /api/scores/GAME` | twenty lines `points user date` |
| `POST /api/me` (signed) | `user machine works scores` |
| `POST /api/works` (signed) | the body: a line `kind file title description`, then the file. `new N`, or `changed N` |
| `POST /api/works/N/remove` (signed) | `removed` |
| `POST /api/scores` (signed) | the body: lines `game points`. For each `game place of-how-many best` |
| `POST /api/logout` (signed) | `logged out` |

### Chess

Two people play over the site, each at an Amstrad (`netchess`, plan item 231; [DESKTOP.md](DESKTOP.md)). The site keeps the game and knows the rules: it refuses a move that they do not allow and says when a game is over, so that neither has to trust the other's machine. The requests are signed, with a line of words as their body, all but the one that waits:

| | |
|---|---|
| `POST /api/chess/list` | a line `KIND ID COLOUR NAME PLIES STATE` for each game, then `end`: `game` (one of mine), `mine` (I offer it), `asked` (offered to me alone), `open` (offered to everybody). COLOUR is mine, or what would be mine. What waits for me comes first, what is over last |
| `POST /api/chess/new` | `w`, `b` or `-` (by chance), and a name if it is for that person alone. Three offers at a time, twenty games |
| `POST /api/chess/join` | `ID`: an offer taken |
| `POST /api/chess/open` | `ID`: one of my games |
| `POST /api/chess/move` | `ID PLY MOVE`: `17 0 e2e4`, `17 88 e7e8q`. PLY counts the moves before it, so the same request twice makes one move |
| `POST /api/chess/end` | `ID resign`, `ID draw` (offers one, or takes the other's), `ID cancel` (an offer of mine) |
| `GET /api/chess/watch/ID/KEY/VERSION` | the game, as soon as it is not VERSION any more; `nothing new` after 14 seconds |

All but `list` answer with the game:

```
ID COLOUR OPPONENT STATE DRAW VERSION KEY PLIES
e2e4 e7e5 f1c4 b8c6 d1h5 g8f6 h5f7
end
```

the first line parted by tabs, the moves twelve in a line. STATE is `offer`, `play`, or how it ended: `mate`, `stale`, `three` (a position for the third time), `fifty` (moves without a pawn or a capture), `bare` (nobody has enough men left), `given`, `agreed`, `late` (whose turn it was did not move for 30 days), `long` (218 plies, what the Amstrad has room for). DRAW is `m` when I have offered one, `y` when the other has; in a game given up it says who did. An offer that nobody takes goes after 7 days, a game that is over 60 days after its last move.

KEY is a number of the site's for this game and this player. The waiting is not signed, because each signature writes the count into a file on the Amstrad, and this would be one every few seconds; whoever overhears the key can watch that game, and do nothing else with it.

`sdk/community/net.h` is all of this in C++, for a program of your own; a game may well send its score itself with it.

**Tests**: `make test-web` (the site, with an Amstrad in Python), `make test-chessnet` (chess: the site plays 500 games of random moves by the rules of the CPC's engine, every position with the same moves and the same end; its requests, by three Amstrads in Python; the window; with `EMU1984=` LinCPC in 1984 against an Amstrad in Python), `make test-community` and `make test-deskcomm` (LinCPC in 1984 with its M4 Board, against the site on this PC).
