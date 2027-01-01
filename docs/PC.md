# The PC beside the Amstrad

What [LinCPC Bridge](../bridge/README.md), a program on a PC of the home network, does for its own user's Amstrad, besides web pages, maps and mail (plan items 254 to 258): a folder of the PC, its ssh, a model that answers questions, the calendar and the contacts of a server, and its screen.

| on the PC the bridge is started with | in LinCPC |
|---|---|
| `--files FOLDER` | `pc`, in the package `bridge`; **PC** on the desktop (`deskpc`) |
| `--ssh any`, or `--ssh nas,me@10.0.0.5` | `ssh` |
| `--assistant ollama`, `lmstudio`, `claude` or an address | `ask`; **Assistant** on the desktop (`deskask`) |
| `--calendar icloud`, `--contacts icloud`, or addresses | `davsync`; *Synchronize* in Calendar and Contacts |
| `--screen`, or `--look` | `pcscreen` |

## The code

These are not for everybody in the house, as web pages are. When one of them is on, the bridge makes up a **code** of eight letters, which it shows at its start and at `http://127.0.0.1:6128/` on the PC itself. In LinCPC it is given once, as root:

```
root@lincpc:/root# bridge 192.168.1.10 CODE
```

It is kept in `/etc/bridge`. `--code` chooses another. What goes between the Amstrad and the PC is plain: who can listen in your network can read it, the code too.

**On Windows** the installer's service has an account of its own, which sees neither your folders nor your keys nor your screen. For these start the bridge yourself, in a terminal or by a shortcut in the folder that `shell:startup` opens: `lincpc-bridge --lan --files C:\Amstrad`. An assistant and the calendar work from the service too, when their words are written into its `lincpc-bridge.conf`.

## A folder of the PC

```
root@lincpc:/root# pc ls
root@lincpc:/root# pc get Documents/notes.txt
root@lincpc:/root# pc get -s 0 "Photos/Summer 2026/sea.jpg"
root@lincpc:/root# pc put report.md Documents
```

Names here have 14 letters, so a longer one, or one with blanks or Greek letters, has a shorter name too (`Letter~k7.docx`): `pc ls` shows both, both are taken. `-s` makes a picture of a CPC's screen of a photograph, in Mode 0, 1 or 2, for Paint and for the desktop's background. What is replaced or deleted on the PC is kept there, in `.lincpc-old`. Nothing outside the folder is reached, by whatever path or link. `--read-only`: nothing in it changes.

**PC** shows the folder in a window: *Get* and *Put*, new folders, names, and *Open*, which fetches a file and starts the program for it.

## ssh

`ssh me@192.168.1.20`, or a name of the PC's `~/.ssh/config`. The cryptography is the PC's, and so are the keys: a connection is there at once, where a Z80 would reckon for a minute. The bridge runs its `ssh` only for the machines that it was told (`any`: all). `vi`, `nano`, `less` and `top` work in 80 columns; Greek shows. RETURN and then `~.` ends a connection that hangs.

## A model that answers

- **On the PC itself**: [Ollama](https://ollama.com) (`--assistant ollama`) or LM Studio (`--assistant lmstudio`, its server turned on), each on its usual port, or any server that speaks as they do (`--assistant http://10.0.0.5:8080/v1`). Nothing leaves the house. `--assistant ollama=NAME`: that model alone.
- **Claude** of Anthropic (`--assistant claude`): it costs money by use and wants an account there. Sign in once with `ant auth login`, or give a key in `ANTHROPIC_API_KEY` or by `--key-file`. What you ask goes to Anthropic.

Several may be given; `ask -l` lists the models, `ask -m 2` takes the second.

```
root@lincpc:/root# ask how do I find large files
root@lincpc:/root# dmesg | ask what went wrong here
root@lincpc:/root# ask -b draw a circle that grows
```

**Assistant** is the same in a window: the conversation, *Send file*, *Save text*, and *Save program*, which takes a SuperBASIC program out of an answer. The model is told what LinCPC is and which commands and words it has; models make mistakes all the same. Look at a command before you run it.

## Calendar and contacts

`davsync` makes the calendar and the contacts of this Amstrad and those of a CalDAV and CardDAV server the same: iCloud (with an app password), Nextcloud, Radicale and others. After the first time the desktop does it once an hour.

- What was written, changed or deleted on one side is so on the other afterwards. When both changed the same thing the server's stays, and it is said.
- When most of what there was is missing here, nothing is deleted there: `davsync -d` if it was meant.
- An Amstrad that was switched off without `sync`, and has an older file again, deletes nothing either: each time has a number, and the bridge knows the last eight.
- What repeats in a way for which Calendar has no word (every second Tuesday) comes as its next ten days, which are not to be changed here. Places, invitations, pictures and whatever else Calendar and Contacts do not have stay as they are at the server.
- The bridge keeps the password out of its words: `--dav-password-file FILE`, or `LINCPC_DAV_PASSWORD`.

## The PC's screen

`pcscreen`, or **PC screen** in the start menu, has the whole screen: in Mode 1, or with `-0` in sixteen colours, with `-2` in black and white with twice the detail. The mouse moves the PC's pointer, the keys type there; COPY and then a letter does what an Amstrad has no key for, and COPY twice shows the list. The bridge sends what has changed, drawn in the CPC's bytes, with the thin lines of letters kept: about seven pictures in a second, 6K a second, in an emulator with the M4. For reading and for clicking, not for films.

**Whoever knows the code can do on that PC what you can.** `--look` shows it only. It works on Windows, on macOS (which asks for two permissions: screen recording and accessibility) and on Linux with X11; Wayland lets no program do that.

## What has been tried

On this project's PC: all of it from LinCPC in the emulator 1984 with the bridge on Linux, against the tests' own servers (`make test-pcfolder`, `test-ssh`, `test-assistant`, `test-dav`, `test-pcscreen`, and in 1984 `test-deskpc`, `test-bridgeprogs`). The servers for models and calendars were stand-ins of the tests: a real Ollama, LM Studio, Claude, iCloud or Nextcloud has not been asked. On Windows the suites of the folder, the assistant, the calendar and the screen pass too, the last with a painted screen: the real screen of a Windows PC has not been shown yet, and nothing of this has run on a Mac. Nor was there a real CPC.
