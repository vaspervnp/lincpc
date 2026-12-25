# mcpd: an AI client at the CPC's keyboard

`mcpd` is a server of the **Model Context Protocol** (MCP), the protocol by which AI clients such as Claude use tools. Through it a client sees LinCPC's screen, types on its keyboard and moves its mouse, over the network: it can log in, use the shell, open windows on the desktop, draw in Paint or play a game, as you would with your hands. It is a C++ program of the SDK (`sdk/mcp`), the package `mcp`.

It needs an M4 Board for the network, a RAM expansion, and base 0.9.9 or later (it uses calls of the kernel that are new there).

## 1. Starting it

```
root@lincpc:/root# cpk update
root@lincpc:/root# cpk upgrade                     (base 0.9.9, then a reboot)
root@lincpc:/root# cpk install mcp
root@lincpc:/root# mcpd -k                         (the secret that a client must send)
kq7mhw2nxf4r8tcb5dza
root@lincpc:/root# service mcp start
mcp: running, pid 9
```

The install puts `mcp` into `/etc/svctab` and makes a secret in `/etc/mcp.conf`, which only root can read. Nothing runs until `service mcp start`; for every boot put that line into `/etc/rc`. The server's address is `http://<the CPC's address>:8000/mcp` (`ifconfig` shows the address).

`/etc/mcp.conf` has two lines, which you may change: `token` and the secret (up to 73 characters without spaces), `port` and its number. `mcpd -p 8080` takes another port once.

| command | |
|---|---|
| `mcpd` | the server; `service mcp start` runs this |
| `mcpd -k` | writes the secret (and makes one if there is none) |
| `mcpd -s` | messages on the standard input, a line each, answers on the output: MCP's *stdio*, for scripts and for the tests |
| `mcpd --install` | what `cpk` runs |

## 2. Connecting a client

**Claude Code**, on a PC in the same network:

```bash
claude mcp add --transport http cpc http://192.168.1.50:8000/mcp --header "Authorization: Bearer kq7mhw2nxf4r8tcb5dza"
```

Then ask it for something: *"Take a screenshot of the CPC, start the desktop and write a haiku in Notepad."*

**Any other client** that speaks MCP over *streamable HTTP* needs the same two things, the address and the header `Authorization: Bearer SECRET`. A service on the internet (claude.ai in a browser) cannot reach a CPC in your home, and should not.

## 3. The tools

| tool | arguments | |
|---|---|---|
| `screenshot` | `wait_ms` | the screen as a PNG, 640 x 400 in every mode, and a sentence that says what it shows |
| `read_screen` | `console`, `wait_ms` | the text of a console (the one on the screen, or tty1 to tty6 by number) and where its cursor is; also in Greek and the other languages |
| `type_text` | `text` | a text as if typed; a newline is RETURN. Up to about 1500 bytes |
| `press_key` | `key`, `times`, `hold_ms` | one key, with `shift+`, `ctrl+`, `copy+` in front: `ctrl+c`, `copy+return`, `shift+a`, `f3`, `up`, `joy_fire` |
| `move_mouse` | `x`, `y` or `dx`, `dy` | the pointer to a place, or by a distance |
| `click` | `x`, `y`, `button`, `times` | to a place and a click there: left or right, once or up to five times |
| `drag` | `from_x`, `from_y`, `to_x`, `to_y`, `button` | pressed at one place, let go at another: windows by their title, a selection, a line in Paint |

**Places** are those of `screenshot`'s picture, whatever the mode: 0 to 639 across, 0 to 399 down. The CPC's pointer moves in steps of two of them.

**The keys** are the CPC's: `return esc tab del clr space up down left right copy enter caps`, `f0` to `f9` (the keypad), `joy_up joy_down joy_left joy_right joy_fire`, and every other key by its character. `ctrl+f1` to `ctrl+f6` show the consoles. A key goes the way of a real one: with a language on, `press_key` types what the layout has there, and CAPS LOCK counts. `type_text` puts in the characters themselves, so it types any text with any layout; a game that looks at the keyboard itself sees only `press_key`.

**When a tool answers.** The keys, `click` and `drag` wait until nothing on the machine runs any more, two seconds at most: a screenshot after them shows what they did. For a command or a program that takes longer there is `wait_ms`.

**How long it takes** (measured in the headless emulator, at the CPC's speed):

| | |
|---|---|
| a screenshot of the desktop | 2 to 3 s (1 to 3K) |
| a console full of text | 5 to 6 s (about 10K) |
| a picture with something in every dot | up to 18 s (33K) |
| `read_screen` | under a second |
| typing into a window | about 15 characters a second; on a console as fast as the program reads |
| over the network, in 1984 | a request and its answer 0.6 s, a console's screenshot 5 s |

The screen is read while the picture is made: something that moves meanwhile (a game) may show in two places.

## 4. Who can do what

Whoever sends the secret can do everything on the machine that can be done at its keyboard: with root logged in, everything. So:

- it runs only when it is started, and only root can start it;
- every request must have the secret; without it the answer is `401` and nothing is looked at. A request from a web page (one with an `Origin`) is refused whatever it has;
- **the network sees everything that passes**, the secret and what is typed, passwords too: there is no TLS on this machine. Use it in a network you trust, and stop it (`service mcp stop`) when you are done. Another secret: change `token` in `/etc/mcp.conf` and restart it;
- text on the CPC's screen reaches the client's model. A page in `browse` or a mail can contain text that is written to mislead it: as with any such tool, look at what it is about to do.

The secret is made from the clock and from the timing of the machine, which has no source of randomness: 100 bits as they are written, fewer in truth. Write a longer one of your own if that matters.

## 5. The protocol

MCP over streamable HTTP, one POST to `/mcp` for each message, with a connection of its own that ends with the answer. Both ages of the protocol are spoken: the revision **2026-07-28**, which has no sessions and says in every request what it is (`server/discover`, `_meta`, the headers `MCP-Protocol-Version`, `Mcp-Method` and `Mcp-Name`, which must agree with the message), and the older ones that begin with `initialize` (**2025-11-25**, 2025-06-18, 2025-03-26). There are no sessions in either, no stream that stays open (a GET is answered `405`), and no resources, prompts or notifications of the server's own.

A message may have 2048 bytes; a longer one is answered `413`. The answer comes in chunks (`Transfer-Encoding: chunked`), because its length is not known before it is made. One request is answered at a time; two more clients may come meanwhile and wait their turn. The board gives a listening socket's first client the socket itself, so a second one that comes in the very same moment (a fiftieth of a second) finds its connection cut and has to ask again: in 1984, and perhaps on a real board.

The list of tools is a file, `/usr/share/mcp/tools.json`, sent as it is: its descriptions can be changed there, the tools themselves are the program's.

## 6. How it works

**Keys and mouse** go into the kernel where the hardware's go: `GFX_PUSH` queues a key as the 50 Hz scan of the matrix does and shows it as held to `GFX_KEYS`, `GFX_TYPE` gives a character to the terminal that has the keyboard, `GFX_POINT` leaves counts as the SYMBiFACE II's mouse does ([API.md](API.md), section 10). No program can tell the difference, and there need be no mouse.

A program that draws on the whole screen has a pointer of its own, and only it knows where that is. So the pointer is sent into the corner at the top left first, where it stops, and from there to its place. That the program has taken the counts shows in the kernel's variables (`GFX_LOOK`), so nothing is waited for by guessing.

**The screenshot** (`sdk/mcp/shot.cpp`) is made a pixel line at a time, 80 bytes by `GFX_READ`, and sent as it is made: neither the screen nor the picture is ever whole in the program's 20 pages of memory. The compression looks for what a CPC's screen has: bytes that are those of the line above (every second line of the picture is that from end to end) and one byte many times over. What works on every byte is in assembler, in the SDK's library (`png_line` and its kin in `sdk/lib/libx.asm`): a console full of text took 20 s in C++.

**Memory.** 20 pages of private memory, small enough to lie beside the desktop and a program: with 48, the first version, typing into Notepad was half as fast, because each took turns with the other over the same pages.

## 7. Tests, and what is not tested

`make test-mcp`: the same source built for the PC, where a client written for the test goes through the protocol, its refusals and nonsense, and through 45 pictures of all modes, read back with Pillow dot by dot; the official C# client library, in both ages, where the PC has it; then LinCPC in the headless emulator (1MB): what is typed, pressed, clicked and dragged arrives in the shell, in Notepad and on the desktop, and the screenshot is the emulator's own picture. With `EMU1984=` also over the network, in 1984 with its M4 Board, where `cpk` installs the package from the card first.

Claude Code connects to it (its own check, `claude mcp list`, against the program built for the PC). Not tested: a real CPC, whose M4 Board may not listen again while a connection is open (then a second client is refused until the first has its answer); Claude at work on it, with the tools in its own hands.
