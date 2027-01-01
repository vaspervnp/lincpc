# LinCPC: usage and test walkthrough

Each section says what to type and what you should see. Sections 1–7, 11 and 12 need only a CPC 6128 (or any emulator) and `dist/lincpc.dsk`; sections 8–10 need an M4 Board and a SYMBiFACE II, real or emulated (`make rvm`).

## 1. Boot

```
RUN"LINCPC
```

The loader prints `Loading LinCPC`, then the kernel takes the screen:

```
LinCPC 0.9 (Z80) - preemptive multi-user kernel for the Amstrad CPC
console: Mode 2, 80x25, tty1-tty6, 4 desktops
memory: 128K RAM, 5 16K banks, 78 free pages
sf2: no SYMBiFACE II
m4: no M4 Board
vfs: root ramfs ready; devfs, procfs, binfs and tmpfs mounted
rtc: no clock - set the date and time
Enter the current date (dd/MM/yyyy):
```

With the two boards the same lines read `576K RAM, 33 16K banks`, `SYMBiFACE II found (RTC #FD14/#FD15, PS/2 mouse #FD10)`, `M4 Board ROM in slot 6, SD storage and TCP/IP sockets available`, `date and time from the SYMBiFACE II RTC: ...` — and there is no prompt.

## 2. The date prompt and its limit

![date prompt](img/boot-2-date-check.png)

| Type | Answer |
|---|---|
| `10/12/2026` | `Date rejected: the earliest is 11/12/2026.` and the prompt again |
| `31/02/2027`, `garbage` | `Invalid date: dd/MM/yyyy, as 11/12/2026.` and the prompt again |
| `11/12/2026` | accepted; `Enter the current time (HH:MM or HH:MM:SS):` |
| `25:00` | `Invalid time: HH:MM or HH:MM:SS (24 hours).` and the prompt again |
| `13:37:05` | `clock: set to 11/12/2026 13:37:05`, then the login prompt |

Later, as root, `date 10/12/2026 10:00` is refused the same way and `date 12/12/2026 08:30:15` sets the clock; plain `date` prints it with its source (`software clock` or `SYMBiFACE II RTC`).

## 3. Logging in

```
lincpc login: cpc
Password: *******
cpc@lincpc:/home/cpc$ id
uid=1000(cpc) gid=1000(cpc) groups=1000(cpc),10(wheel),100(users)
```

![login](img/boot-3-login.png)

A wrong password answers `Login incorrect` after two seconds. `who` lists sessions, `env` the shell's variables (`USER UID GID HOME SHELL PATH TTY DESKTOP`), `logout` or CTRL+D ends the session and a new login prompt appears.

A login shell first runs the commands in `/etc/profile` and then those in `.profile` in your home directory, if there is one: put `umask 077`, `export NAME=value` or a greeting there.

## 4. Several consoles, several users

- Press **CTRL+f2**: tty2 comes up with its own login prompt; log in as `guest` / `guest`.
- `who` now shows `cpc tty1` and `guest tty2`; `ps` shows each shell with its `TTY`.
- As guest, `ls /home/cpc` says `Permission denied`: home directories are private (mode 0700) unless their owner opens them with `chmod`. `kill` on cpc's shell says `Operation not permitted`.
- **CTRL+f1** goes back. `chvt 3` switches from the command line, `fgconsole` prints the number on screen.
- `openvt top` runs `top` on the first free console as you; `openvt -s` also switches to it. `q` leaves `top`, and the console returns to a login prompt.

## 5. Desktops and windows

- `xterm` opens a terminal window on the current desktop; `xterm top` runs a program in one.
- **CTRL+f7** shows desktop 1 (f8, f9, f0: desktops 2–4). The status bar marks the desktop: `[ws 1]`.
- **COPY+RETURN** opens another terminal for the same user. On a desktop with no window it opens one with a login prompt.
- **COPY+TAB** gives the next window the keyboard, **COPY+arrows** move it, **COPY+M** minimises, **COPY+R** restores, **COPY+Q** closes, **COPY+SHIFT+2** sends it to desktop 2.
- With a mouse: click a window to raise it, drag its title bar, click `[x]` to close it.
- From any shell: `wmctrl -l` lists windows, `wmctrl -t 0 2` sends window 0 to desktop 2, `wmctrl -e 1 30 12` moves window 1, `ws 3` shows desktop 3.
- In a window, `echo $TTY $DESKTOP` prints `/dev/pts0 1`; in `ps` the `WSID` column is the desktop.

## 6. Shell, pipes and jobs

```
cpc@lincpc:/home/cpc$ echo one > f; echo two >> f; cat f | grep -n two
2:two
cpc@lincpc:/home/cpc$ ls -l /etc | head -n 3
cpc@lincpc:/home/cpc$ sleep 60 &
[1] 7
cpc@lincpc:/home/cpc$ jobs
[1]  Running  sleep 60
cpc@lincpc:/home/cpc$ sleep 50
^Z
[2]  Stopped  sleep 50
cpc@lincpc:/home/cpc$ bg
cpc@lincpc:/home/cpc$ fg 1
sleep 60
^C
cpc@lincpc:/home/cpc$ echo $?
130
```

`kill %2` signals a job, `kill -STOP 7` / `kill -CONT 7` a process, `nice -n 10 cmd` lowers a priority (only root may raise one), `watch -n 2 free` repeats a command, `top` shows CPU use per process. Cursor keys, DEL and CLR edit the line; up and down recall the last four lines.

**TAB completes names**, as the shell of a Debian does (on a machine with a RAM expansion: on a plain 6128 its code is memory for programs, and TAB does nothing). Type the start of a file's name and press TAB: `cat /etc/pas` and TAB gives `cat /etc/passwd ` with a space behind it, `cd /us` and TAB gives `cd /usr/`, ready for the next part of the path. When several names start that way the line grows by what they all share; when there is nothing to add, a second TAB lists them and shows the line again:

```
root@lincpc:/etc# ls /tmp/dir1/al
alpha  alto
root@lincpc:/etc# ls /tmp/dir1/al
```

The line's first word is a command: its name is looked for in `/bin`, `/sbin` and `/usr/bin` (`una` and TAB: `uname `), unless it has a slash, which makes it a file like any other (`./pro`, `/usr/bin/he`). TAB works where the cursor is, in the middle of a line too, on every console, in the Terminal's windows and over telnet and SSH. Names that start with a dot are offered when the dot was typed. What it does not do: `~` and `$NAME` at the start of a path are not followed, a name with a space in it is put in as it is (unquoted), and the shell's own commands (`cd`, `export`) are not among the commands it completes.

`more` shows what a command writes a screen at a time: `ps | more`, `ls -l /bin | more`, or files, `more /etc/rc /etc/fstab`. When the screen is full it waits: SPACE a screen more, RETURN a line more, q or ESC no more. The keys come from the terminal, so the input can be a pipe; when the output is not a terminal (`... | more > file`) everything goes through. `more` is a program of its own (`sdk/examples/more.cpp`, 1.8K), on the boot disc like `fm`: as root, once, `cp /media/fd0/more /usr/bin; chmod 755 /usr/bin/more`, or `cpk install more`.

**`find`, `sort` and `diff`** are in the package `utils` (`cpk install utils`; it needs a RAM expansion), and work as those of Linux in what they have:

| | |
|---|---|
| `find [PATH]... [TEST]... [ACTION]` | the files in a directory and all below it. Tests: `-name PATTERN`, `-iname PATTERN`, `-type f` or `d`, `-size +N` or `-N` (in K), `-newer FILE`, `-maxdepth N`. Actions: `-print` (the usual one), `-delete`, `-exec 'COMMAND {}'` (one word in quotes, unlike on Linux; the shell runs it) |
| `sort [-r] [-n] [-u] [-f] [-t C] [-k N] [-o FILE] [FILE]...` | lines in order: backwards, by number, equal ones once, capitals as small letters, by the N-th field and what follows, fields parted by C. What does not fit in memory goes through `/tmp` (1500 lines, 23K: 26 seconds) |
| `diff [-u] [-q] [-i] [-b] OLD NEW` | what is different, as `patch` reads it; `-u` with three lines around each change. Two files with 2400 lines together, 600 lines each in some 12 seconds. `$?` is 0 when they are the same, 1 when not |

```
root@lincpc:/root# find /usr -name '*.c' -size +4 | sort
root@lincpc:/root# diff -u /etc/rc /etc/rc.old | more
```

**The manual.** `man ls` shows the page of a command, a screen at a time; `man` alone lists all 115 pages, `man -k disc` those with a word in their name or title. The package is `man` (`cpk install man`). A package can bring a page of its own in `/usr/share/man/NAME`; the form is described at the top of `tools/mkman.py`, the system's pages are in [sdk/man/pages.txt](../sdk/man/pages.txt).

```
cpc@lincpc:/home/cpc$ touch a1 a2 b1; echo a? : *1 : "a*" : x*
a1 a2 : a1 b1 : a* : x*
cpc@lincpc:/home/cpc$ ls /nofile && echo found || echo missing
/nofile: No such file or directory
missing
cpc@lincpc:/home/cpc$ echo 'echo hello $USER; N=5' > s
cpc@lincpc:/home/cpc$ sh s
hello cpc
cpc@lincpc:/home/cpc$ . s; echo $N
hello cpc
5
```

- `*` stands for any run of characters and `?` for one, in the last part of a path (`/etc/p*`, not `/e*/passwd`). The names that fit replace the word, in order (capitals before small letters, `a10` before `a2`); a word that fits nothing stays as typed. A command holds 125 characters once the names, variables and sums are in it: if they do not fit, the shell says `sh: no room for it` and does not run it, instead of running a part of it. Names that begin with a dot are only matched by a pattern that begins with one. Quotes switch it off.
- `a & b` runs `a` in the background and `b` at once, without waiting; an `&` at the end of the line leaves the prompt free. `;`, `|` and `&` in quotes or inside `$((...))` are characters like others: an address with an `&` in it wants quotes (`curl 'http://host/?a=1&b=2'`).
- `a && b` runs `b` only if `a` succeeded, `a || b` only if it failed. A program that reported an error leaves with a status other than 0; `true` and `false` do nothing but set it.
- `sh file` runs the lines of a file in a shell of its own, `. file` in the current one, so that variables it sets stay. A `#` that starts a word begins a comment.

**Scripts** have `if`, `while`, `until` and `for`, as in other shells:

```
# /home/cpc/tidy: what is in ~/tmp goes to ~/old, but not the notes
test -d old || mkdir old
for f in tmp/*; do
  if [ $f = tmp/notes ]; then
    continue
  elif test -d $f; then
    echo "$f is a directory: left there"
  else
    mv $f old
  fi
done
while test -f /tmp/busy; do sleep 5; done
```

- `if LIST; then ... elif LIST; then ... else ... fi`; `while LIST; do ... done` repeats while the commands succeed, `until` while they fail; `for NAME in WORDS; do ... done` gives NAME each word in turn, after `$`, `~` and `*` have done their work (once, at the start). `break` and `continue` act on the innermost loop. A condition is any commands; its status decides, as `$?` shows it.
- A keyword starts a line or follows a `;`, so `if test -f x; then echo yes; fi` works on one line too. Blocks nest eight deep.
- **At the prompt** too, and in `sh -c`, on a machine with a RAM expansion (base 0.9.8): `for f in *.c; do echo $f; done`. A line that leaves a block open is answered with `> `, and the block runs when its `fi` or `done` has come; Ctrl+C there gives it up. Ctrl+C also ends a loop that runs, a script's as well when the program it was running ends of it. The up arrow brings the line back. (The shell writes the block to a file in `/tmp` and runs that.)
- A loop goes back in its file, which a file on a floppy disc does not allow (`sh: no loops on floppy`): copy such a script to your home or `/tmp` first. A block that is wrong (a `fi` without `if`, more than eight deep, a `for` without `in`) ends the script with `sh: if or loop wrong`. The blocks borrow the memory of the line history: after `. file` with blocks, the up arrow finds nothing.
- `test` (or `[ ... ]`) checks one thing: `-e`, `-f`, `-d` FILE (there, a file, a directory), `-z` and `-n` TEXT (empty, not empty), `A = B` and `A != B` for text, `-eq -ne -lt -le -gt -ge` for whole numbers from -32768 to 32767; `!` in front turns it round. It sets `$?` to 0 if it holds, 1 if not, 2 if it makes no sense.

**Arithmetic**, with a RAM expansion: `$((EXPR))` is the value of a sum in whole numbers of 32 bits (-2147483648 to 2147483647), anywhere in a line, at the prompt and in scripts:

```
root@lincpc:/# i=0; while [ $i -lt 3 ]; do i=$((i+1)); echo $i $((i*i)); done
1 1
2 4
3 9
root@lincpc:/# echo $(( (100 - 32) * 5 / 9 )) $((0xC000 + 80)) $((17 % 5))
37 49232 2
```

- `* / %`, `+ -`, `<< >>`, `< <= > >=`, `== !=`, `&`, `^`, `|`, `&&`, `||`, which bind in this order as in C, brackets, and `- + ! ~` in front. A comparison is 1 or 0. Numbers are decimal, or hexadecimal with `0x`; a name is the variable's value (with or without a `$`), 0 if it is not a number.
- Write a sum that has `|`, `||` or `&&` between double quotes, `"$((a || b))"`: the shell cuts its line at those before it looks further.
- What is wrong is said (`sh: division by 0`, `sh: $((...)) is wrong`), and the command does not run. `test` compares numbers of 16 bits: for larger ones, `[ $((a > b)) = 1 ]`. There is no `=`, `++` or `+=` inside: `i=$((i+1))`.
- On a plain 6128 there is no memory for this code: `$((1+2))` stays as it is, and `for` at the prompt is a command that is not found.

**The editor.** `edit file` shows the file a screen at a time with a bar on the current line; a file that does not exist starts empty and is created by the first line you add.

| key | |
|---|---|
| cursor up, down | move the bar |
| SPACE, `B` | next page, previous page |
| RETURN or `E` | change the line: it appears below, ready to edit like a shell line |
| `I` | a new line above the bar |
| `A` or `O` | a new line below it |
| `D` | delete the line |
| `Q` or CTRL+C | leave |

Every change is written to the file at once, so there is nothing to save. The file keeps its owner and mode. Lines longer than 98 characters are shown but cannot be changed.

## 7. Permissions, su and sudo

```
cpc@lincpc:/home/cpc$ cat /etc/shadow
/etc/shadow: Permission denied
cpc@lincpc:/home/cpc$ echo x > /etc/x
/etc/x: Permission denied
cpc@lincpc:/home/cpc$ touch p; chmod 4750 p; ls -l p
-rwsr-x---   1 cpc      cpc            0 11/12/2026 13:40 p
cpc@lincpc:/home/cpc$ chown root p
p: Operation not permitted
cpc@lincpc:/home/cpc$ sudo chown root:wheel p
[sudo] password for cpc: *******
cpc@lincpc:/home/cpc$ su
Password: ******
root@lincpc:/home/cpc# useradd alice; passwd alice
root@lincpc:/home/cpc# usermod -aG wheel alice; grep alice /etc/group
root@lincpc:/home/cpc# tail -n 5 /var/log/auth.log
```

`guest` is not in `/etc/sudoers`, so `sudo` answers `guest is not in the sudoers file. This incident will be reported.` and logs it. `chmod` takes octal modes or one symbolic clause (`u+x`, `go-w`, `a=r`, `u+s`, `+t`). `umask 077` makes new files private. `userdel -r`, `usermod -L|-U|-s|-d`, `groupadd`, `groupdel` complete the set.

- **Home directories.** `useradd` gives the new user a home that nobody else can enter (mode 0700) with a copy of every file in `/etc/skel`, owned by the user. To have new homes open, `chmod 755 /etc/skel`: a new home takes the mode of that directory.
- **Whole trees.** `chmod -R`, `chown -R` and `chgrp -R` go through a directory and everything below it. `ls -d` lists a directory itself, not what is in it.
- **Password policy.** `/etc/login.defs` holds three numbers:

  | | |
  |---|---|
  | `PASS_MIN_LEN 6` | `passwd` refuses a shorter password: `passwd: use at least 6 characters` |
  | `PASS_MAX_DAYS 0` | days a password lasts; 0 means for ever. When it is older, `login` says `Your password has expired. Choose a new one.` and asks for it before the session starts |
  | `LOGIN_RETRIES 5` | failed logins in a row that lock the account; 0 means never. root is never locked this way |

  A locked account refuses the right password too, `/var/log/auth.log` has the line `login: too many failed logins, LOCKED name`, and `usermod -U name` (root) opens it again. A good login clears the count. `passwd -e name` (root) makes the user choose a new password at the next login. The third field of a line in `/etc/shadow` holds the count and the day the password was set.

## 8. Mounting

`mount` and `df` list the file systems. `/etc/fstab` describes five more:

```
none      /tmp        tmpfs  rw
/dev/m4   /mnt        m4fs   rw,user,noauto
/dev/m4/usr /usr      m4fs   rw,noauto
/dev/m4/home /home    m4fs   rw,noauto
/dev/fd0  /media/fd0  cpmfs  rw,user,noauto
```

```
cpc@lincpc:/home/cpc$ mount /mnt                    allowed: the entry says "user"
cpc@lincpc:/home/cpc$ ls -l /mnt
cpc@lincpc:/home/cpc$ echo saved by lincpc > /mnt/NOTE.TXT
cpc@lincpc:/home/cpc$ mount -t tmpfs none /mnt
mount: only root can do that (no 'user' entry in /etc/fstab)
cpc@lincpc:/home/cpc$ umount /mnt
```

On the SD card files are read, written, renamed (`mv`) and removed, and directories made (`mkdir`) and removed when they are empty (`rmdir`). Without an M4 Board `mount /mnt` answers `mount: No such device`. Root can mount a second RAM file system anywhere: `sudo mount -t tmpfs none /mnt`.

**Owners and modes on the SD card.** FAT keeps no owners or modes, so LinCPC keeps them in a `PERM.SAV` in each directory of the card that needs one, for that directory's entries: `chmod` and `chown` work there and are obeyed, `mv` carries them along (a directory's own `PERM.SAV` moves with it), `rm` drops them, and `rmdir` takes a directory's `PERM.SAV` with it. `ls` does not show these files, and only root can open them. A file without a record of its own has those of the nearest directory above it that has one, so `chmod 700 /mnt/private` closes everything inside; with none at all a file is `root:users rw-rw-r--` and a directory `rwxrwxr-x`, as before. `chmod` there is for the owner or root, `chown` for root. The files are read at every lookup, one for each directory up to the nearest record: that costs a few board commands, and nothing of them stays in memory. A file someone makes on the card is root's until it is `chown`ed.

**`/usr` and `/home` on the SD card.** `/etc/rc` mounts both at boot: with a source longer than `/dev/m4`, a mount of the card takes the card's folder that has the mount point's own path, so `/usr` is the card's `/usr` and `/home` the card's `/home` (made, and given to root `rwxr-xr-x`, the first time; `/usr/bin` with it, so `cp prog /usr/bin` on a new card goes into the folder). A user's home that is not there yet is made at the user's first login (`login`, `su -`): the user's, `rwx------`. What a user writes there is on the card at once, and stays the user's: files without a record of their own take their owner from the home's. Programs start from there as from the RAM file system (with the same rule: a user starts only a program of root's or their own that group and others cannot write), and what `cpk install` puts in `/usr` is on the card: it takes no memory while it is not running and is not part of `LINCPC.SAV`, so saving and booting stay fast. `mv` between `/mnt` and `/usr` works too, since both are the card; to or from the RAM file system it answers `Invalid cross-device link`. Without an M4 Board the mount fails and `/usr` stays on the RAM file system. A system saved before this (an older `LINCPC.SAV`) keeps its own `/etc/rc` and `/etc/fstab`: add the lines by hand, or delete `LINCPC.SAV` on the PC. What was in the RAM `/usr` and `/home` is hidden under the mounts: install packages again, and to bring old files over, as root, `umount /home`, `mount /mnt`, copy them to `/mnt/home/<user>`, and `mount /home` again.

In the 1984 emulator `rmdir` on the card answers `Input/output error`: 1984 removes with C's `remove()`, which takes no directories on Windows.

## 9. Network (M4 Board)

This transcript is from Retro Virtual Machine with the M4 add-on; the web server (port 8080) and an echo server (port 9000) ran on the PC, whose address the emulated board shares.

```
cpc@lincpc:/home/cpc$ ifconfig
net0: flags=<UP,RUNNING,DHCP>  M4 Board WiFi
      inet 172.19.25.156  netmask 255.255.255.0  gateway 172.19.25.1
      dns 8.8.8.8  ether 02:4D:34:52:56:4D  host LINCPC
      RX packets 0 bytes 0   TX packets 0 bytes 0
cpc@lincpc:/home/cpc$ ping -c 2 -p 8080 172.19.25.156
PING 172.19.25.156 (172.19.25.156): TCP connect to port 8080 (the M4 has no ICMP)
reply from 172.19.25.156: seq=1 port open time=20 ms
reply from 172.19.25.156: seq=2 port open time=0 ms
--- 172.19.25.156: 2 probes, 2 replies ---
cpc@lincpc:/home/cpc$ wget http://172.19.25.156:8080/hello.txt
wget: saved 75 bytes to hello.txt
cpc@lincpc:/home/cpc$ wget -O - http://172.19.25.156:8080/nothere
wget: server answered: HTTP/1.0 404 File not found
cpc@lincpc:/home/cpc$ nc 172.19.25.156 9000
nc: connected
hello from the host echo server
ping lincpc
echo: ping lincpc
^C
```

Host names work wherever an address does (the board resolves them). Any of these can run in the background — `wget http://host/file &`, then `jobs` — while you keep using the shell or another console. `ping` without `-p` probes port 80; a refused connection also counts as a reply, because it proves the host is there. `wget -O name URL` chooses the file, `-O -` prints the body. `nc` relays the terminal — or, in a pipeline, its standard input — to the connection until CTRL+C or the peer closes; `nc -l PORT` waits for one incoming connection. `sudo ifconfig net0 down`, `up`, or an address with optional netmask and gateway change the interface; without root they answer `Operation not permitted`, as does `nc -l` on a port below 1024. `cat /proc/net/tcp` shows the sockets.

**curl.** `curl` is Linux's curl over plain HTTP: the package `curl`, on the network and on the apps disc (`cpk install curl`; it needs a RAM expansion). It takes curl's options and gives curl's exit codes, so a command or a script written for Linux runs as it is, as long as its address is `http://` (the M4 Board has no TLS: `https://` gets curl's own `curl: (1) Protocol "https" not supported`):

```
cpc@lincpc:/home/cpc$ curl -sSL -w '%{http_code}\n' http://172.19.25.156:8080/hello.txt
hello from the PC
200
cpc@lincpc:/home/cpc$ curl -d 'name=cpc&x=1' http://172.19.25.156:8080/form
cpc@lincpc:/home/cpc$ curl -o page.html -H 'Accept: text/html' -u user:pw http://host/page
cpc@lincpc:/home/cpc$ curl -s -f http://172.19.25.156:8080/nothere; echo $?
22
```

- What it knows: `-o FILE`, `-O` (the remote file's name), several addresses with an `-o` or `-O` each, `-s` `-S` `-v`, `-i` (the head too), `-I` (HEAD), `-D FILE` (the head to a file), `-L` and `--max-redirs N`, `-X METHOD`, `-d` / `--data-raw` / `--data-binary` / `--data-urlencode` (`@file` reads a file, which is sent as it is read when it is the only data: any size), `-G` (the data in the address), `-H 'Name: value'` (`'Name:'` takes a header away, `'Name;'` sends it empty), `-A`, `-e`, `-u user:pass` (and `http://user:pass@host/`), `-T FILE` (PUT), `-f` and `--fail-with-body`, `-w` (`%{http_code}`, `%{size_download}`, `%{url_effective}`, `%{num_redirects}`, `%{time_total}`, `%{content_type}` ...), `-m` and `--connect-timeout`, `-0`, `-h`, `-V`; short options together (`-sSL`). An address without `http://` is taken as one, as curl does.
- HTTP/1.1, an answer's body by its length, in chunks, or until the server closes. The exit codes are curl's: 1 protocol, 2 the command line, 3 the address, 6 host, 7 connection (also: no M4 Board), 18 a body cut short, 22 `-f`, 23 writing, 26 reading, 28 time, 47 redirects, 52 an empty answer.
- What it does not have: a progress meter (it writes nothing of its own unless something goes wrong, as with `-s -S`), cookies, HTTPS, IPv6, `-F` (multipart forms), `-C`, `-x`.
- A line of LinCPC's shell holds 98 characters: for long addresses, put them in a variable (`U=http://172.19.25.156:8080; curl $U/hello.txt`).

**irc.** `irc` is an IRC client: the package `irc`, on the network (`cpk install irc`; it needs a RAM expansion). It talks to a server's plain port, 6667 unless `-p` names another (there is no TLS on the CPC: a network that offers only port 6697 is out of reach).

```
cpc@lincpc:/home/cpc$ irc -n amstrad irc.libera.chat #cpc
Connecting to irc.libera.chat ...
09:05 -- Connected to irc.libera.chat
09:05 -- You are in #cpc
09:05 -- Topic of #cpc: Amstrad CPC talk
09:05 -- In #cpc: amstrad @ann bob
09:05 <ann> hello there
[#cpc] hi all_
```

- `irc [-n nick] [-p port] [-v] [-w] [server [#channel]]`. Started with nothing it asks for the server, the nick and the channel, a line each (RETURN keeps what is in the brackets): that is how its entry in the desktop's start menu, **IRC** under Internet, starts it, in a Terminal window (with `-w`: at its end it waits for a key, so that what it said last can be read before the window closes).
- It is a line at a time, as the terminal is: what comes is written and the screen scrolls, with the time in front; the line being typed stays at the bottom, after the channel or the person it goes to in brackets, and is put back under each line that comes. So it is the same on a console, over telnet or ssh and in a Terminal window, and long lines fold by their words at the terminal's width (40 columns too).
- A line typed goes to the channel in the prompt. Commands start with `/`: `/join #channel [key]`, `/part [text]`, `/msg nick text`, `/query nick` (what is typed goes to that person from then on), `/me text`, `/nick name`, `/names`, `/topic [text]`, `/whois nick`, `/raw line` (a line of the protocol as it is), `/quit [text]`, `/help`. A line that has to start with a `/` is typed with two. DEL takes a character back, CTRL+U the whole line; a line holds 400 characters.
- What it shows: `<nick> text` in the channel typed to, `<nick:#other> text` from another one it is in, `*nick* text` said to it alone, `-nick- text` for a notice, `* nick text` for `/me`, and lines that start with `--` for the rest (who came and left, the topic, the server's refusals). The server's welcome and message of the day are passed over; `-v` shows them.
- The server's text is not trusted: colours, bold and every control character (ESC among them) are dropped before a line is shown. A nick that is taken gets a `_` more. It answers a server's PING by itself, and a `VERSION` question with its name.
- It ends with `/quit`, or when the server closes the connection (status 0); 1 when there is no network, no such host or no answer on the port.

**browse, a web browser.** `browse` reads the web through [FrogFind](http://frogfind.com/), which searches with DuckDuckGo and turns any page, `https://` ones too, into simple HTML over plain HTTP: the package `browse`, on the network and on the net disc (`cpk install browse`; it needs a RAM expansion).

```
cpc@lincpc:/home/cpc$ browse                     FrogFind's first page
cpc@lincpc:/home/cpc$ browse -s amstrad cpc      a search
cpc@lincpc:/home/cpc$ browse http://host/page    a page; browse notes.html: a file
cpc@lincpc:/home/cpc$ browse -dump -s cpc > f    the page as text, its links after it
```

- A link is shown with its number, `[12]Like this`; the chosen one is inverse and the status line shows where it goes. **UP** and **DOWN** go from link to link and scroll, **SPACE** and **-** a screen on and back, **RETURN** (or **RIGHT**) follows the link, **LEFT** (or **DEL**) goes back, **s** searches, **g** goes to an address, a digit asks for a link's number, **h** is FrogFind, **r** loads the page again, **=** shows its address, **q** quits.
- A form that sends with GET works: a text field shows as `[5]cpc_______`, and RETURN on it asks for the text and sends the form (FrogFind's search box is one); a button sends it as it is.
- `https://` addresses, typed or linked, are read through FrogFind's reader. It wants a key that FrogFind puts in its own links (`k=`), which browse keeps from the first FrogFind page it reads: before that, such an address is searched for instead.
- A page is read as it comes and only its text and links are kept, in `/tmp` (which is not saved): pages of hundreds of K are fine, up to 1,400 lines and 300 links. The first screen shows as soon as it is there, while the rest loads (`Loading: 45K` in the status line). The CPC takes about a millisecond a byte: a search page of FrogFind is about 10 seconds, a long Wikipedia article through the reader one to two minutes.
- While a page loads it can be used: once its first screen is there, UP, DOWN, SPACE and - move about what has come and the rest goes on loading; RETURN on a link (or any other key) stops the loading and does what it always does, ESC only stops it.
- With more than 500K of memory free (a large RAM expansion), the page you leave for another is kept (up to 200K), and Back to it is at once, without the network; once, for the last page left.
- No images (a linked one shows its `alt` text), no scripts, no cookies, no POST forms. Characters the CPC shows badly become ASCII (quotes, dashes, `...`); the rest stays UTF-8, which a language pack can show (section 21).

**startx, the desktop.** With 1MB of RAM or more, the package `desk` (`cpk install desk`) gives a graphical desktop: `startx` on a console, a taskbar with a start menu, windows, the mouse or the cursor keys; Leave the desktop in the start menu comes back to the shell. Everything else: [DESKTOP.md](DESKTOP.md).

**bridge, a PC that helps.** The M4 Board has no TLS, which web and mail servers want today. [LinCPC Bridge](../bridge/README.md), a program for a PC of the network (Windows, Linux or macOS), has: through it Web shows https pages, their pictures and pages that JavaScript makes, Maps its map, News a feed of your own, and `mail` a mailbox at Gmail or elsewhere. LinCPC is told once where it is, by root:

```
root@lincpc:/root# bridge 192.168.1.10
LinCPC Bridge 2.1 at http://192.168.1.10:6128
  Web       pages and pictures, https too; feeds of one's own for News
  Maps
Web, Maps, News and mail use it from now on.
```

`127.0.0.1` is the PC itself for an emulator that runs there. `bridge` alone shows which one is set and what it does, `bridge off` sets none, `bridge -f ADDRESS` one that does not answer just now. It is in the package `bridge`, which `deskweb` and `deskmaps` bring along; the address is kept in `/etc/bridge`.

**The PC beside it.** For who knows its code the same bridge has more: `pc`, a folder of the PC; `ssh`, with the PC's keys; `ask`, a question to a model on the PC (Ollama, LM Studio) or to Claude; `davsync`, the calendar and the contacts of a server; `pcscreen`, the PC's screen with its mouse and keys ([PC.md](PC.md)).

**telnet, and a BBS.** `telnet HOST [PORT]` (the package `telnet`) calls a BBS or another machine, with files by XMODEM; the package `bbs` lets others call this Amstrad, two at once ([BBS.md](BBS.md)).

**mail, email.** `mail` reads and writes mail between the users of the system (`/var/mail/NAME`) and, through LinCPC Bridge on a PC (the M4 has no TLS), a real mailbox over IMAP and SMTP: the package `mail`, on the network and on the net disc (`cpk install mail`; it needs a RAM expansion). `mail -s "Subject" cpc < file` sends from the command line, `mail` alone is the full screen (TAB: local / IMAP, RETURN reads, c writes, r replies, CTRL+X sends). Everything else: [MAIL.md](MAIL.md).

**Files from the PC and to it.** The package `webshare` (`cpk install webshare`; it needs a RAM expansion) makes the CPC a small web server for its files, used from any browser of the same network. Nothing has to be installed on the PC:

```
cpc@lincpc:/home/cpc$ webshare /mnt/games
In a browser on your PC:
  http://192.168.1.50:8080/
The code: k7qm2x
Its files: /mnt/games
CTRL+C ends it.
got /mnt/games/elite.dsk, 194816 bytes
```

The browser asks for the code once and shows the directory: a click fetches a file, **Send files here** or a drop on the page sends some, other buttons make a folder and delete. Names on the CPC have 14 characters, without blanks or accents; the page proposes one where that is needed, and asks before it replaces a file. A file goes beside the old one first and takes its place when it has come whole. Files over 64K fit on the SD card only. A program of LinCPC's can be run at once, without `chmod`.

| | |
|---|---|
| `webshare [DIR]` | DIR, or the current directory, and all that is in it, until CTRL+C, with your rights and a new code each time |
| `webshare -r [DIR]` | to be read only |
| `webshare -p 8000` | another port than 8080 |
| `service webshare start` | in the background, as root: what `/etc/webshare.conf` says (`code`, `port`, `dir`, `write no`), `/mnt` as it comes. `webshare -k` shows its code |

**Photographs** (webshare 1.2, plan item 244). When a picture is sent (JPEG, PNG, WebP, GIF: what the PC's browser can show), the page shows it first as the CPC will, and **Send it for the Amstrad** makes a `.scr` file of it that [Paint](DESKTOP.md) opens with a click in Files, and `scrview` shows on the whole screen from a console. **Colours**: 16 (Mode 0), 4 (Mode 1) or 2 (Mode 2); the page starts with the mode of the desktop that is on the screen, for Paint opens a picture on a desktop of the same mode. **of the picture** chooses the colours of the CPC's 27 that serve it best, **of the desktop** keeps the window's own. **Shades**: scattered dots, a pattern, or none (for drawings). **Size**: all of it, or as large as the screen, with a slider for the part that is kept. Three more sliders are for light, contrast and colour. **Send the file as it is** sends the file itself. The PC's browser does all this: nothing goes to another server.

`curl` on the PC works too: `curl -u :k7qm2x -T game.dsk http://192.168.1.50:8080/` sends, `curl -u :k7qm2x -O http://192.168.1.50:8080/game.dsk` fetches. On the desktop it is **Files for the PC**, under Internet.

It is plain http: whoever listens in your network can read the code and the files, as with telnet. Do not open its port to the internet.

**The Amstrad's screen in the PC's browser.** The package `webscreen` (`cpk install webscreen`; it needs a RAM expansion and base 0.9.9) shows the CPC's screen on a page of any browser in the same network, and takes the PC's keyboard and mouse. As root:

```
root@lincpc:/root# webscreen
In a browser on your PC:
  http://192.168.1.50:8081/
The code: m4t8xa
CTRL+C ends it.
```

`service webscreen start` runs it in the background with the code and the port of `/etc/webscreen.conf` (`webscreen -k` shows the code). On the desktop it is **Screen in a browser**, under Internet, for root.

- **What is shown** is the memory of the screen, with its mode, its colours and the scroll: the consoles, the desktop, Paint, games. Pictures that change the colours or the mode in the middle of the screen look as their last colours.
- **The keys** are the CPC's: F1 to F9 and the numeric keys are the keypad's, Backspace is DEL, Delete is CLR, Insert or the right Alt is COPY. Games see them held down too. Letters that the CPC has not (Greek, accents) come as text, and so does what is pasted. Under the screen there are buttons for what a browser keeps for itself: ESC, CTRL and COPY for the next key, the consoles 1 to 6, the desktop, a keyboard for phones.
- **The mouse** works where a program has a pointer: on the desktop, in Paint, in a text desktop.
- **How fast** (1984): the first screen 1.6 s, a key's letter comes back in 0.3 s, a full picture changes in one to two seconds. While somebody watches, the machine works slower: the screen is looked through several times a second, less often when nothing moves.
- One window at a time: another one takes the screen over.
- **Whoever has the code can do everything that can be done at the keyboard**, and it is plain http: code, keys and screen can be read by whoever listens in your network, passwords too. Use it at home, stop it when you are done, and do not open its port to the internet.

**Logging in over the network.** As root, `telnetd` waits for a telnet client on port 23 (`telnetd 2323` for another port) and stays when you log out; with `service` installed (section 15), `service telnetd start` does the same and `service telnetd stop` ends it. From a PC, `telnet <address of the CPC>` then gives a login prompt:

```
root@lincpc:/root# telnetd
telnetd: waiting for logins on port 23

pc$ telnet 192.168.1.50
LinCPC 0.9 - Amstrad CPC 6128 - Mode 2 (80x25)

lincpc login: cpc
Password: *******
cpc@lincpc:/home/cpc$ who
root      tty1
cpc       pts/0
```

The session is an ordinary one on its own terminal (`pts/N`, 80x24): the shell's line editing, cursor keys, CTRL+C, jobs and `edit` work as on a console. `logout` closes the connection; closing the client hangs up whatever the session left running. One remote session at a time, and nothing is encrypted: use it on a network you trust.

**Logging in with SSH, encrypted.** The package `sshd` (`cpk install sshd`; it needs a RAM expansion) is an SSH server that does its cryptography on the Z80 itself: curve25519-sha256 for the key exchange, an ssh-ed25519 host key, aes128-gcm@openssh.com for the session, and the user's password, checked against `/etc/shadow` as `login` does. The install adds it to `/etc/svctab`, so as root:

```
root@lincpc:/root# service sshd start
```

At its first start it makes its host key, `/etc/ssh/hostkey` (root's alone), and writes its fingerprint to its log (`/var/log/sshd.log` under `service`): compare it with what `ssh` shows the first time. Before each client it prepares what the key exchange can have ready. On a CPC these take minutes, which sshd spends while nobody waits: about 2 for the host key, once, and about 3.5 before each client. A login itself takes about a minute and a half (84 s measured; 2.5 minutes until sshd 1.3), nearly all of it one multiplication on the curve that cannot be done in advance. OpenSSH waits that long by itself; in Bitvise set the key exchange's time limit above 5 minutes. Then:

```
pc$ ssh root@192.168.1.50
root@192.168.1.50's password:
root@lincpc:/root#
```

The session is the same as telnet's: a login on its own terminal, 80x24. Once in, a key and its echo take a fraction of a second, and output comes at about a kilobyte a second. One session at a time; while one runs, nobody else can connect, and after it the next exchange is prepared first. sshd takes only a password (no keys of the user's), and no commands after the address (`ssh host ls`): a shell only.

**An AI client at the keyboard.** The package `mcp` (`cpk install mcp`; a RAM expansion, base 0.9.9) is a server of the Model Context Protocol: a client such as Claude on your PC takes screenshots of the CPC, types and moves the mouse. It is off until `service mcp start`, and every request needs the secret that `mcpd -k` shows. Whoever has it can do what you can do at the keyboard, and nothing is encrypted. [MCP.md](MCP.md) says how to connect a client, what its tools are and how long they take.

## 10. ROM boot (SYMBiFACE II)

Insert `dist/lincpc-rom.dsk` (or enter it on the M4's SD card) and type `RUN"ROMINST"`. It writes `LINCPC.ROM` and the four code ROMs into slots 1–5, and the three ROMs of `cpk` into slots 8, 9 and 10 (6 is the M4's, 7 AMSDOS'). After a reset the CPC announces ` LinCPC 0.9 ROM - type |LINCPC to boot`, and `|LINCPC` starts the system without touching a disc. On other ROM boards, load the eight files from `dist/rom/` into any free slots with the board's own tools; if a code ROM is missing, `|LINCPC` stops with a red border.

**cpk from the ROMs.** The package manager is 48K, too much beside the kernel in the boot ROM, so it has three ROMs of its own, `LCP1.ROM`, `LCP2.ROM` and `LCP3.ROM` (two until cpk 1.6), found by their signatures in any slot. At boot `/etc/rc` runs `/etc/cpkrom -b`: when `/usr/bin/cpk` is not there, it writes it from the ROMs (system call 62 reads a ROM, 128 bytes at a time), so `cpk update` works at the first login. With an M4 Board `/usr` is the SD card and this happens once; without one, `/usr/bin/cpk` is in RAM and is written at every boot. `/etc/cpkrom` by hand writes it again (after `cpk` was removed, say). A system without the three ROMs (a disc boot, or a ROM board with only the five) has no use for `cpkrom`: it deletes itself at the first boot and gives its memory back.

## 11. Discs

```
cpc@lincpc:/home/cpc$ mount /media/fd0
cpc@lincpc:/home/cpc$ ls -l /media/fd0
-rw-rw-r--   1 root     users        128 --/--/---- --:-- LINCPC.BAS
-rw-rw-r--   1 root     users      16256 --/--/---- --:-- LCK1.BIN
...
cpc@lincpc:/home/cpc$ cat /media/fd0/lincpc.bas
10 MODE 2:PRINT "LinCPC boot loader":MEMORY &7FFF
cpc@lincpc:/home/cpc$ cp readme.txt /media/fd0/readme.txt
cpc@lincpc:/home/cpc$ echo one more line >> /media/fd0/readme.txt
cpc@lincpc:/home/cpc$ rm /media/fd0/readme.txt
cpc@lincpc:/home/cpc$ umount /media/fd0
```

The disc in drive A is an AMSDOS or CP/M 2.2 disc in DATA or SYSTEM format. Names are in capitals on the disc and any case finds them; there are no directories and no dates. A file is what is on the disc, byte for byte, an AMSDOS header included if it has one; sizes are in whole 128-byte records, and the `#1A` padding of a text file's last record is left out when it is read. `umount` before you change the disc: the drive has no way to tell LinCPC. While the drive works, everything else waits.

**A whole floppy in a file, and back.** The package `dsk` (`cpk install dsk`; it needs a RAM expansion, and the SD card for the files, 191K each) copies floppies into the disc images that emulators use, and writes such images onto floppies:

```
cpc@lincpc:/home/cpc$ dsk read /mnt/games/elite.dsk       the disc in drive A into a file
40 tracks read
cpc@lincpc:/home/cpc$ dsk write /mnt/games/elite.dsk      and a file onto a disc
The disc in drive A: all that is on it goes. Go on (y/n)? y
40 tracks written and read back
cpc@lincpc:/home/cpc$ dsk list /mnt/games/elite.dsk       the files in an image
cpc@lincpc:/home/cpc$ dsk get /mnt/games/elite.dsk disc.bas
cpc@lincpc:/home/cpc$ dsk format                          an empty DATA disc (-s: SYSTEM)
```

| | |
|---|---|
| `-b` | drive B |
| `-2` | both sides (a 3.5" drive) |
| `-t N` | so many tracks; without it 40, and as many more as there are |
| `-y` | does not ask before it writes |
| `-n` | does not read back what it wrote |
| `-q` | says only how it ended |

- The image has what the disc has: other numbers and sizes of sectors, marks of deletion, sectors that cannot be read (tried five times, marked in the image, counted at the end), tracks without anything.
- What only a copier's hardware can write (tracks with sectors of several sizes, weak sectors) is read into an image but not written from one, and `dsk` says so.
- LinCPC must not have the disc mounted (`umount /media/fd0`). A disc takes some 40 seconds to read, and the time of the SD card.
- The clock stands still while the drive's bytes are read; when root runs `dsk` it is set right afterwards. Everything else waits meanwhile, as with every use of the drive.
- On the desktop it is **Discs**, under Accessories.

Tested in 1984, whose drive is an image too, and in the headless emulator at a drive's speed; not with a real drive yet.

## 12. Keeping the system across resets

```
root@lincpc:/root# useradd alice; passwd alice
root@lincpc:/root# sync
root@lincpc:/root# reboot

Restarting the CPC...
```

After the next boot `dmesg` has the line `vfs: root file system restored from LINCPC.SAV`, and `alice` can log in. Everything on the root file system is saved — `/etc`, `/home`, `/root`, `/var` — with owners, modes and times; `/tmp` is not.

- **With an M4 Board** the file is on the SD card, and `init` saves by itself once things have stopped changing for about ten seconds (during an install, say, it waits for the end), and at the latest a minute after the first change. It writes only what changed: the files and directories changed and the paths removed since the save before, as a batch added to `LINCPC.LOG` beside `LINCPC.SAV`. The machine stands still only while that is written (a fraction of a second for a few small files), not for the whole system. At boot `LINCPC.SAV` comes back and then the batches of `LINCPC.LOG`, in order; a batch that a power cut left half written is left out. `sync` writes the whole system into `LINCPC.SAV` again (the machine stands still for that, about 5 seconds for each 100K it holds: packages installed in `/usr` are part of it only when they are in RAM, below), and `LINCPC.LOG` goes; `shutdown` and `reboot` write a batch as `init` does (plan item 117: a large `/usr` in RAM is not written whole at every shutdown), or the whole system when a batch cannot say it; so does the first save after a boot that found batches, and one after 60 batches or after a directory was renamed (everything below it changes its path). A file `STOP.SAV` in the card's top folder (`touch /mnt/STOP.SAV`, or made on the PC) stops the saving by itself: then the system is saved only by `sync`, `shutdown` and `reboot`. Remove it to go back.
- **Without one** the file goes to the disc in drive A (the boot disc has room), whole, and only when you ask: `sync`, `shutdown` or `reboot`.
- **Programs in RAM**: the installed programs are on the card; `ram` puts them in the RAM file system's `/usr` instead, where they start at once but are part of what is saved and read back at every boot (minutes, with many packages); `noram` puts them back on the card, `ram -s` says where they are ([CPK.md](CPK.md)).
- `shutdown` (root) saves and stops; `shutdown -r` and `reboot` save and restart the CPC, which on an M4 with `AUTOEXEC.BAS` comes straight back into LinCPC.
- The whole file is written first as `LINCPC.NEW` (and `LINCPC.LOG` removed), then renamed; every file and batch carries a checksum: if a save is cut short the other copy is used, and a damaged file is ignored (`dmesg` says so) rather than half unpacked. Delete `LINCPC.SAV` and `LINCPC.LOG` on the PC to go back to the system as built.
- `tools/lcsav.py LINCPC.SAV [LINCPC.LOG]` lists what the files hold; `-x DIR` unpacks them, the batches after the image.

**Backups.** What is above keeps the system as it is now, mistakes too. The package `backup` (`cpk install backup`; the M4 Board and a RAM expansion) keeps it as it was: `/home`, `/etc` and `/root` in one zip with its date, from which a single file comes back. As root:

```
root@lincpc:/root# backup
/home ...
/etc ...
/root ...
Reading it back ...
/mnt/backup/270101a.zip: 143 files and directories, 212K
root@lincpc:/root# backup -l
270101a  2027-01-01 02:28   143 files    212K
root@lincpc:/root# backup -l 270101a letter        what is in it, with "letter" in its path
root@lincpc:/root# backup -r 270101a /home/cpc/letter.md
/home/cpc/letter.md is there. Write over it? (y, n, a: all) y
/home/cpc/letter.md
1 put back
```

| | |
|---|---|
| `backup` | makes one: year, month, day and a letter are its name. It is read back and every file compared with its sum before it gets that name |
| `backup -q`, `backup -a` | without a word; the same, unless there is one of today: a line for the end of `/etc/rc`, `backup -a &` |
| `backup -l [NAME [TEXT]]` | what there are; the files in one |
| `backup -r NAME [PATH]...` | puts back files and directories, or all. `-y` in front writes over what is there without asking, `-n` never does, `-d DIR` puts them under DIR instead |

`/etc/backup.conf` changes what it does: `what /home /etc /root`, `to /mnt/backup`, `keep 5` (older ones than the last five are removed; 0 keeps all). Owners and rights come back with the files, times do not: LinCPC has no call that sets them. The files are stored as they are, so a PC opens the zip with any program. In it is `/etc/shadow` too: on the Amstrad root alone may read it, on a PC whoever has the card. On the desktop it is [Backups](DESKTOP.md).

## 13. More files than memory: swap

On a CPC with an M4 Board, as root:

```
root@lincpc:/root# swapon
root@lincpc:/root# cp /mnt/BIG.BIN /tmp/big
root@lincpc:/root# free
             total    used    free
Pool (K)        22      22       0
Pool pages      91      91       0
Proc pages      64      16      48
Swap (K)       128      45      83
RAM: 128K in the machine, 5 switchable 16K banks
root@lincpc:/root# swapoff
```

`swapon` creates `LINCPC.SWP` on the SD card (128K; `swapon 512` for another size, 32K to 1024K). From then on a full memory does not mean `No space left on device`: the oldest pages of file data are written to that file, and read back when somebody needs them. A 60K file fits on a machine with 22K free. `free` shows how much of the swap file is in use. `swapoff` brings everything back and removes the file; it answers `Out of memory` if what is out no longer fits.

- To have it at every boot, take the `#` away from `swapon` in `/etc/rc`. That file is a shell script that `init` runs once, as root, before the first login. Its commands have `/dev/null` as their input and output: what they say goes where a `>` sends it, or nowhere; the services of section 15 start there too.
- `sync`, `shutdown` and `reboot` save swapped pages with the rest. If the saved system has grown larger than memory, the kernel starts the swap file by itself at the next boot (`dmesg`: `vfs: the saved system is larger than memory: swap file started`).
- Without an M4 Board `swapon` answers `No such device`.

## 14. Programs of your own

The boot disc carries `HELLO`, a C++ program built with the SDK. As root:

```
root@lincpc:/root# mount /media/fd0
root@lincpc:/root# cp /media/fd0/hello /usr/bin/hello; chmod 755 /usr/bin/hello
root@lincpc:/root# hello one two
Hello from C++ on LinCPC!
I am process 9 and got 2 arguments
  1: one
  2: two
```

`/usr/bin` is searched after `/bin` and `/sbin`, and every user can run what root installed there. A user can also run programs of his own:

```
cpc@lincpc:/home/cpc$ cp /media/fd0/hello hello; chmod 755 hello; ./hello
Hello from C++ on LinCPC!
```

The owner of the file decides: root's programs run for everybody, a user's for that user and for root, and a file that group or others can write (`chmod 777`) for nobody but root. `chown guest hello`, as root, makes it guest's program. A program in a file is not held back by anything on this CPU, so run what you trust. Writing such programs — in C++ or assembler, on the PC — is described in [SDK.md](SDK.md).

**The file manager.** `FM` on the boot disc is a file manager with two panels, in the manner of Midnight Commander. Like `cc` below it needs a RAM expansion.

```
root@lincpc:/root# cp /media/fd0/fm /usr/bin/fm; chmod 755 /usr/bin/fm
root@lincpc:/root# fm
```

![fm: two panels, /etc and a disc](img/fm-panels.png)

Each panel shows a directory, the one you start it in and `/`: directories first, then the files with their sizes. The line under the panels says more about the entry under the bar (permissions, owner, size, date), the one below it is for questions and messages, and the last one lists the commands. The f keys of the keypad type the same digits.

| key | |
|---|---|
| cursor up, down | move the bar |
| cursor left, right | a page up, a page down |
| TAB | the other panel |
| RETURN | into the directory (`..` leads out again); a program is run |
| `2` | read both directories again |
| `3` | view the file a page at a time: SPACE for the next page, `0` to come back |
| `4` | change it with `edit` |
| SPACE | mark the entry (`*` in front of it), or no longer; the bar goes on |
| `*` | turn all marks round: from none, everything is marked |
| `5` | copy to the directory of the other panel |
| `6` | move there |
| `7` | make a directory |
| `8` | delete |
| `0` or `Q` | leave |

`5`, `6` and `8` take what is marked, or else the entry under the bar; a directory goes with all that is in it. They ask first, and `y` does it; the question says so when a file of that name is already there and would be replaced, and a directory that is not empty is deleted only after a second question. When both panels show the same directory, `5` and `6` ask for another name. CTRL+C ends a program that was started with RETURN, not the manager. The manager may do what the user who started it may do; what the system refuses is shown with its path and the reason, and the work ends there. A directory of 80 files in four levels is copied in 19 s and deleted in 5 (in the RAM file system). A panel shows the first 96 entries of a directory. `fm -a` draws the frames with `+ - |`: use it in a telnet session, where the CPC's line characters do not exist.

`fm` is also the SDK's large example, C++ with classes: `sdk/examples/fm.cpp`, on the source disc as `FM.CPP`. `3` on it shows the program its own text, and `cc`, once installed, builds it on the CPC in just under two minutes, as a program in two parts: `cc fm.cpp -m 30 -o /usr/bin/fm`.

![fm showing its own source](img/fm-view.png)

**Compiling on the CPC.** `cc` is a compiler for C and for C++ with classes that runs inside LinCPC. It needs a RAM expansion (the installed files take 64K) and comes as a package: from the network, or from the code disc ([CPK.md](CPK.md), and section 20):

```
root@lincpc:/root# cpk install cc                    (or, with the code disc in: cpk -s /media/fd0 install cc)
cc 1.1 is installed
root@lincpc:/root# su cpc
cpc@lincpc:/root$ cd
cpc@lincpc:/home/cpc$ edit sq.c
cpc@lincpc:/home/cpc$ cc sq.c
sq: 1759 bytes of program, 0 of zeroed memory
cpc@lincpc:/home/cpc$ ./sq
```

The language is the C core with classes (constructors, destructors, a class that extends another, virtual functions), `cout`, `cin`, `new` and `bool`. A mistake comes back as `sq.c:4: not declared: y`. [SDK.md](SDK.md), section 8, has the details.

**Sources.** The sample programs that `cc` compiles (`class.c`, `inherit.c` and `objects.c` show classes, `fm.cpp` is the file manager) are the package `src`, which puts them in `/usr/src`:

```
root@lincpc:/root# cpk install src                   (or from the source disc: cpk -s /media/fd0 install src)
root@lincpc:/root# cc /usr/src/hello.cpp -o hello
hello: 1851 bytes of program, 0 of zeroed memory
```

The source disc, `dist/lincpc-src.dsk`, has the same files as they are, too: any user can take a single one with `cp /media/fd0/hello.cpp .`, and save his own work on the disc the same way round. `make src` builds it from `sdk/examples` and `tests/cc`.

## 15. Services

A service is a program that stays and answers: `telnetd`, the database of the next section, or one of your own. The command that looks after them, `service`, is on the boot disc, a C++ program like `fm`. As root, once (`/usr/bin` is kept across resets; it is also the package `service`, which `cpk install hellendb` brings):

```
root@lincpc:/root# mount /media/fd0
root@lincpc:/root# cp /media/fd0/service /usr/bin/service; chmod 755 /usr/bin/service
```

It is 5K as a file and as much again while it runs, so it needs a RAM expansion: a 6128 without one answers `Cannot allocate memory`. There, start `telnetd` by its own name, which stays by itself, and end it with `kill`.

`/etc/svctab` lists the services, a line each, `name:program and its arguments`:

```
root@lincpc:/root# cat /etc/svctab
telnetd:/sbin/telnetd
hellendb:/usr/bin/hellendb -s
root@lincpc:/root# service
telnetd: stopped
hellendb: stopped
root@lincpc:/root# service hellendb start
hellendb: running, pid 6
root@lincpc:/root# ps
 PID PPID UID      TTY   WSID STAT   TIME CMD
   1    0 root     ?     -    S      1:13 init
   4    1 root     tty1  -    S      0:02 sh
   6    1 root     ?     -    S      0:03 hellendb
root@lincpc:/root# service hellendb stop
hellendb: stopped
```

`service name start`, `stop`, `restart` are root's; `service` alone and `service name status` are for anyone (`status` of one that is down ends with exit status 3). To have a service at every boot, put its start line in `/etc/rc`, which already has these with a `#` in front (`telnetd` by its own name, so that it needs nothing installed; `service telnetd start` does as well):

```
#telnetd
#service hellendb start
```

The program of a service needs to know nothing about any of this. It is started without a terminal, with `/dev/null` as its input, and what it writes goes to `/var/log/<name>.log`. Nothing is written down about it: a service is up when a process without a terminal has the name of its program, and that is the process `stop` ends, with `SIGTERM` and, if it is still there three seconds later, `SIGKILL`. If the program ends within two seconds of its start, `service` says `did not start` and shows what it wrote:

```
root@lincpc:/root# service telnetd start
telnetd: did not start
telnetd: No such device
```

(that one is a machine without an M4 Board). A system restored from a `LINCPC.SAV` of before there was `service` has no `/etc/svctab`: root's first use of `service` writes the standard one. One saved while `service` was still part of the system has no `/usr/bin/service`: install it as above, or a `service` line in its `/etc/rc` finds no command at boot. To add a service of your own, add its line: the name before the colon is what you call it, the program must stay in the foreground and end when it is told to. The source of `service` itself, `service.cpp`, is on the source disc and compiles on the CPC: `cc service.cpp -m 6` ([SDK.md](SDK.md)).

## 16. HellenDB, a database

HellenDB answers a part of MariaDB's SQL, at the keyboard and over the network. It is the package `hellendb` (on the network, and on its own disc, `dist/lincpc-hdb.dsk`), with an example in `/usr/share/hellendb/shop.sql`, and needs a RAM expansion:

```
root@lincpc:/root# cpk install hellendb              (or from its disc: cpk -s /media/fd0 install hellendb)
2 to install: service 1.0 hellendb 1.6
root@lincpc:/root# hellendb
HellenDB 10.6.0-HellenDB-0.1. Statements end with ;  quit leaves.

HellenDB [(none)]> create database shop;
Query OK, 1 row affected

HellenDB [(none)]> use shop;
Query OK, 0 rows affected

HellenDB [shop]> create table items (id int primary key auto_increment,
    -> name varchar(12) not null, price int, city char(8));
Query OK, 0 rows affected

HellenDB [shop]> insert into items (name, price, city) values
    -> ('lamp', 1200, 'Athens'), ('desk', 8900, 'Patras');
Query OK, 2 rows affected

HellenDB [shop]> select * from items where price > 1000 order by price desc;
+----+------+-------+--------+
| id | name | price | city   |
+----+------+-------+--------+
|  2 | desk |  8900 | Patras |
|  1 | lamp |  1200 | Athens |
+----+------+-------+--------+
2 rows in set
```

With an M4 Board, `service hellendb start` makes it a server on port 3306, and the `mysql` command of a PC talks to it:

```
pc> mysql -h 192.168.1.50 -u root -t -e "select * from shop.items"
```

`hellendb -h host` is a client of such a server, as `mysql` is, from another CPC too ([HELLENDB.md](HELLENDB.md), "As a client"). Give `root` a password before that (`SET PASSWORD = PASSWORD('...');`): a fresh HellenDB asks for none. What it knows of SQL, its limits (tables of 64K, four clients at a time, no second `hellendb` while the service runs, the Workbench's included) and how it is built and tested are in [HELLENDB.md](HELLENDB.md).

## 17. neofetch

![neofetch](img/neofetch.png)

`neofetch` is on the boot disc, a C++ program like `fm`. As root, once (`/usr/bin` is kept across resets):

```
root@lincpc:/root# mount /media/fd0
root@lincpc:/root# cp /media/fd0/neofetch /usr/bin/neofetch; chmod 755 /usr/bin/neofetch
root@lincpc:/root# neofetch
```

It draws the machine and writes beside it what the system is: who and where (`user@host`), the system and kernel version, the RAM in the machine, the time since boot, how many programs `/bin`, `/sbin` and `/usr/bin` hold, the terminal (and the desktop, in a window), the processor, how much of the memory for files is in use, and with an M4 Board or a SYMBiFACE II the boards and the network address. The last line shows what Mode 2 has for colours: two.

The picture is made of the CPC's own line and block characters. Where they would not arrive the same picture comes in `+ - | #`: in a file or a pipe (`neofetch > file`), and over telnet. In a window, which is 38 columns wide, the facts come alone.

It is 7K and needs a RAM expansion: a 6128 without one answers `Cannot allocate memory`. The source, `neofetch.cpp`, is on the source disc and compiles on the CPC as well: `cc neofetch.cpp -m 6` ([SDK.md](SDK.md)).

## 18. Snake, a game

![snake](img/snake.png)

The games are the packages `snake` and `snakecs`, on the network and on their own disc, `dist/lincpc-games.dsk`. As root, once:

```
root@lincpc:/root# cpk install snake snakecs         (or from the games disc: cpk -s /media/fd0 install snake snakecs)
```

After that anyone plays:

```
cpc@lincpc:/home/cpc$ snake
cpc@lincpc:/home/cpc$ snake 4
```

The snake eats what lies in the field, `()`, and grows by two squares each time; it must not run into the wall or into itself. The cursor keys turn it, and so do W, A, S and D, and the joystick (outside a game that takes the screen, the joystick is the cursor keys, and its fire buttons RETURN, for every program that reads those keys). P or the space bar stops the game until a key is pressed, Q or ESC ends it. A piece of food is worth ten points times the speed, and every fourth one makes the snake faster, from speed 1 (five steps a second) to speed 6 (ten); `snake 4` starts at speed 4. The best score is kept for each user, in the file `.snake` of the home directory.

`snake` is the game written in C++ (8K), `snakecs` the same game in C# (30K, and a few seconds longer to start); they look and play alike and share the best score; they beep (the terminal's bell) when the snake eats and when it crashes. Both draw with blanks in inverse video, so they play in a window (the field is then as large as the window) and over telnet as well as on the console. They need a RAM expansion, as every program that is loaded from a file does on this system. The sources are on the same disc to read (`snake.cpp`, `snake.cs`); the C++ one compiles on the CPC too, `cc snake.cpp -m 8` ([SDK.md](SDK.md), [CSHARP.md](CSHARP.md)).

**Comet**, the packages `comet` and `cometcs` on the same disc, is a game in Mode 0 that takes the whole screen ([GAMES.md](GAMES.md)):

```
root@lincpc:/root# cpk install comet cometcs
cpc@lincpc:/home/cpc$ comet
```

![comet](img/comet.png)

Stars and rocks fall; the ship at the bottom catches the stars (10 points each) and must dodge the rocks, which cost one of its three lives. The cursor keys, Z and X, or the joystick move it; ESC ends the game, and SPACE starts another after the last life. The more points, the faster things fall and the more of them there are. A star chirps, a rock crashes, and a game begins and ends with a few notes. It runs on a console only, not in a window or with `&`. CTRL+F2 meanwhile shows another console in Mode 2 and CTRL+F1 comes back to the game. When it ends, the console is back as it was. `comet` is written in C++ (5K), `cometcs` in C# (25K). The sources are on the disc (`comet.cpp`, `comet.cs`, and the sprites made from PNGs by `tools/mksprite.py`).

**Blocks, Bricks and Boxes** are three games more in Mode 0, on the network and on their own disc, `dist/lincpc-games2.dsk`; they are in the desktop's start menu too, under Games:

```
root@lincpc:/root# cpk install blocks bricks boxes
cpc@lincpc:/home/cpc$ blocks
```

| | |
|---|---|
| ![blocks](img/blocks.png) | ![bricks](img/bricks.png) |
| `blocks` | `bricks` |

- **`blocks`**: pieces of four squares fall into a well; a full row goes. The cursor keys, Z and X or the joystick move a piece, cursor up or A turns it, cursor down hurries it, SPACE or fire drops it. One row is 40 points, two at once 100, three 300, four 1200, times the level, which goes up every ten rows. `blocks -l 5` starts at level 5.
- **`bricks`**: a ball, a bat and eight walls. The bat goes with the cursor keys, Z and X, the joystick or the mouse; SPACE, fire or a mouse button sends the ball off, and where it meets the bat says where it goes. Silver bricks want two hits. Some let a letter fall that is worth catching: W a wider bat, S a slower ball, B two balls more, L a life. `bricks -l 3` starts at the third wall.
- **`boxes`**: push every box to a marked place; it can be pushed, not pulled, and one at a time. The cursor keys, W A S D or the joystick walk, U takes a step back, R begins the room again, N and B go to the next room and to the one before, as far as you have come. 24 rooms; the number behind PUSH is the fewest pushes there can be. `boxes -l 12` begins with the twelfth. `boxes FILE.box` plays the rooms of a file instead, yours or somebody else's.

![boxes](img/boxes.png)

**Rooms of your own.** `boxedit [FILE.box]` (in the package `boxes`, plan item 239; **Box rooms** in the start menu) makes them, in the game's own screen; without a name the file is `rooms.box` in your home directory.

![boxedit: a room is drawn](img/boxedit.png)

- The cursor keys or the joystick move the frame, and a letter puts something there: **W** a wall, **G** a goal, **B** a box, **P** the player, **X** or DEL nothing. G and B again take theirs away, and a square may have both. SPACE or fire puts the last one again; with it held down the frame draws walls. The floor makes itself: it is what the player can come to.
- **T** tries the room, or says what it lacks: a player, as many boxes as goals, a wall that closes it. Do it, and the number of pushes that you needed is kept with the room as the one to be beaten.
- **N** and **V** go to the next room and the one before, **A** adds one, **K** takes one away, **M** types its name, **S** saves, **H** shows all this, ESC ends.

A room has at most 20 squares across and 11 down. The file is text, written as the players of Sokoban have done for decades, so their rooms can be played here too (those that are larger are passed over):

```
; The cellar
; pushes 5
#######
#@ $ .#
#  $ .#
#######
```

`#` is a wall, `$` a box, `.` a goal, `*` a box on one, `@` the player, `+` the player on a goal; an empty line stands between two rooms. `community send my.box` puts your rooms on LinCPC's site ([COMMUNITY.md](COMMUNITY.md)), where everybody sees them drawn; `community list rooms` shows what others have made.

P waits in the first two, and ESC ends each. The best scores, and the rooms reached, are kept in `~/.blocks`, `~/.bricks` and `~/.boxes`.

**The CPC's own games.** `cpcrun` leaves LinCPC and starts a CPC program under the CPC's own firmware, from a disc or from the SD card. A reset, or the power switch, brings LinCPC back:

```
root@lincpc:/root# cpk install cpcrun
cpc@lincpc:/home/cpc$ cpcrun -l /mnt/games/elite.dsk
DISC.BAS
ELITE.BIN
cpc@lincpc:/home/cpc$ cpcrun /mnt/games/elite.dsk
The files are saved and everything that runs here ends. A reset brings LinCPC back.
Leave LinCPC? [y/N] y
```

| | |
|---|---|
| `cpcrun FILE.dsk [PROGRAM]` | a disc image on the SD card. Without a PROGRAM it is the one called DISC, else one in BASIC, else one in machine code |
| `cpcrun -l FILE.dsk` | what is in the image |
| `cpcrun FILE.sna` | a snapshot on the SD card, with the board's own `\|SNA` |
| `cpcrun FILE.bas`, `cpcrun FILE.bin` | a program on the SD card |
| `cpcrun -d [PROGRAM]` | the disc in drive A (`RUN"DISC"` if no PROGRAM is said). The files are saved first; then it asks for the disc |
| `cpcrun -t 'LINE'` | any line of BASIC: `cpcrun -t '\|CPM'` |
| `cpcrun` | to BASIC |
| `-y`, `-n` | without asking; only show the line that BASIC would get |

- What happens: the files are saved as by `sync`, the machine goes back to its firmware as at power-on, with all the memory a CPC has, and BASIC gets the line you would type, `\|CD,"/games/elite.dsk":RUN"DISC.BAS"`. Whatever ran in LinCPC has ended: save your texts first.
- **Coming back** is an ordinary boot. An M4 Board remembers the directory it was in, and after a game from an image that is the image: an `AUTOEXEC.BAS` with `\|CD,"LINCPC.DSK"` would look for LinCPC in there. It has to say `\|CD,"/LINCPC.DSK"`; `cpcrun` tells you when it does not, and `cpcrun -a` puts the slash in.
- An image works as far as the board's ROM can stand in for a drive: games that load their files through the firmware do, those with a loader of their own that drives the disc controller, or with a protected disc, want the real disc (`-d`). An image with no files in its directory is refused with that reason.
- Without an M4 Board the files are saved to the disc in drive A, so LinCPC's own disc has to be in until `cpcrun` asks for the game's.
- It is for whoever sits at the machine, or root: not over telnet or ssh as another user. Without a RAM expansion it needs an M4 Board, to run from the card: a plain 6128 has no memory for the program and its file (`reboot`, and `RUN"DISC"` by hand).
- The snapshots have not been seen working: neither emulator used for the tests has that part of the board.

**Let's Go for Vrouves** (Πάμε για βρούβες), the package `vrouves` on its own disc, `dist/lincpc-vrouves.dsk` (and on the network), is VrouvesCPC, a tower defence for the CPC written in Z80 assembly, ported to C# ([sdk/vrouves](../sdk/vrouves)):

```
root@lincpc:/root# cpk -s /media/fd0 install vrouves       (the vrouves disc in the drive)
cpc@lincpc:/home/cpc$ vrouves
```

![vrouves](img/vrouves.png)

Frankenstein & Moreau Co. send drones, guards and tanks down the roads of Zoniana to destroy the wild greens of Crete, and the villagers defend the sacks at the kafenio: twenty stages, nine defenders (the Cretan with his hunting rifle, the yiayia, the bride, Psssst the defected drone, the cauldron, the baker, the lyra player, the shepherd, the priest), each with its own weapon, and a bonus for good neighbours. The title pages tell the story and show the cast and the high scores; D changes the difficulty (lives 3, 2, 0 or 4), L the language (English, Greek), M the music, SPACE or fire starts. In a stage the cursor keys, Q A O P or the joystick move the cursor, 1-9 choose a defender, SPACE / RETURN / COPY / fire build, S or DEL sell, N calls the next wave at once (its seconds are vrouves and points), H pauses, ESC asks and a second ESC goes back to the title, where ESC ends the game. The best scores are kept in `~/.vrouves`; after the last stage comes the wedding feast at the school. The rules, the numbers, the pictures, the texts, the sounds and the music are the CPC game's, made into data files by `tools/vrouves.py` from VrouvesCPC's own generator.

It takes the whole screen in Mode 0 and needs a RAM expansion; the program is 94K in two files and its data 87K in `/usr/share/vrouves`. Without invaders it keeps the CPC game's pace, 25 turns a second and a picture every other one; with many on the screen it is slower than the original, which is written in assembly: C# here costs about 0.15 ms a statement.

**vrouves2** is the same game written again in C++ ([sdk/vrouves2](../sdk/vrouves2)), rule for rule, from the same data: `cpk install vrouves2` (on the games disc and the network; it needs the package `vrouves` for the data). It is 33K in one file instead of 94K in two, and wants 80 pages of memory instead of 96 (a RAM expansion all the same). Measured in the emulator with 576K:

| | vrouves (C#) | vrouves2 (C++) |
|---|---|---|
| the program | 94,226 bytes, 7 parts | 33,017 bytes, 3 parts |
| memory while it runs | 96 pages | 80 pages |
| the title, from the command | 8.2 s | 3.4 s |
| the title drawn again (L) | 2.1 s | 1.15 s |
| a page of the title (RIGHT) | 0.5-0.8 s | 0.4-0.65 s |
| stage 1 on the screen (SPACE) | 1.94 s | 0.84 s |
| pictures in 10 s of the first wave | 174-204 | 282-289 |
| with 24 defenders: game turns a second (full speed 25), pictures in 36 s | 18.4, 172 | 22.6, 526 |

The drawing itself is the same assembly in both (the scene, the font, the pictures: the C library's); what C++ saves is the work around it: no checks of every array index, no collector, calls without a runtime between. The C# game counts in bytes and shorts, as the CPC game does, so that `lcs` works its numbers out in 16 bits too ([CSHARP.md](CSHARP.md), section 8): before that it drew 149-180 pictures in those 10 s. A stage spends most of its time in the scene's assembly and the kernel; the game's own C# is about a quarter of it. Both keep the high scores in the same `~/.vrouves`.

**Text adventures** (the package `story`, plan item 250). `story FILE` plays a story file of Infocom's Z-machine: those of its games, and those that people write today with Inform. In the start menu, under Games, is **The last disc**, a small adventure that comes with it, and Files opens a file that ends in `.z3`, `.z4`, `.z5` or `.z8` on the whole screen.

```
cpc@lincpc:/home/cpc$ story /usr/share/story/lastdisc.z3
```

![story](img/story.png)

- Say in a few words what to do: `look`, `n` or `go north`, `take key`, `open door`, `i` for what you have. `save` asks for a file's name and `restore` takes that game up again; `quit`, or CTRL+C at once. Cursor up brings the lines typed before, and a page that is longer than the screen waits for a key.
- Versions 3, 4, 5, 7 and 8 are played. 1, 2 (Infocom's first) and 6 (with pictures) are not, and there are no colours and no sounds but a beep.
- **The stories are yours to bring.** Infocom's games are somebody's property; many others are free, in the Interactive Fiction Archive on the web. A file of LinCPC's own file system has 64K at most, and most stories are longer: put them on the SD card (`/mnt`).
- A game that is kept is a Quetzal file, as other machines' interpreters write: it can go on there, and come from there.
- **How fast**: 2,500 of a story's instructions a second, by a core in assembly (`sdk/story/zcore.asm`); in the adventure above a turn takes under a second. A long story is read from its file in pieces as it needs them, and the first turns in a new place take longer.

**A story of your own.** On a PC, `tools/mkstory.py` makes a story file from a text in a small language with the form of Python ([sdk/story/lastdisc.story](../sdk/story/lastdisc.story) is the one above; what there is in the language stands at the top of the tool): `python3 tools/mkstory.py mine.story mine.z3`. Other interpreters play what it makes too.

## 19. code, an editor for projects

![code](img/rvm-code.png)

`code` edits C++ and C# projects, makes new ones, builds them and runs them. It is the package `code`, on the network and on the code disc, `dist/lincpc-code.dsk`. To install it, as root: `cpk install code` (from the disc: `cpk -s /media/fd0 install code`), which brings `cc` too. Then:

```
cpc@lincpc:/home/cpc$ code                  (the project of this directory, or an empty text)
cpc@lincpc:/home/cpc$ code stock            (the project in that directory)
cpc@lincpc:/home/cpc$ code notes.txt        (any file)
```

- ESC shows every command. CTRL+S saves, CTRL+B builds, CTRL+R runs and CTRL+Q quits. ESC N makes a new project: C++ compiled here by `cc`, C++ compiled on the PC, or C#.
- When a build finds a mistake, the cursor goes to its line with the compiler's message.
- When the program it runs fails (`Stack overflow.`, a C# exception that nobody catches), the cursor goes to the line where it stopped. `where` (installed with `code`) does the same in the shell: `where prog 0:0084 0:00b1` turns the "at" line a program wrote into files and lines, from the map the compiler wrote beside it ([SDK.md](SDK.md), section 9).
- ESC D runs the program under `cdb`, the debugger (installed with `code` too): `break main.cpp:12`, `run`, `next`, `step`, `print x`, `bt`, `quit` ([CODE.md](CODE.md), "Debugging: cdb"). `cdb prog` does the same in the shell.
- C# is compiled here by `csc` ([CSC.md](CSC.md), the package `csc`: `cpk install csc`), which knows a smaller C#, or on the PC, where `tools/rbuildd.py` runs; that needs an M4 Board.

[CODE.md](CODE.md) has the rest: every key, the project files, building on the PC, and how a file larger than memory is edited.

## 20. Packages: cpk

The software that is not part of the system image comes as packages: `cc`, `code`, `csc`, `hellendb`, `service`, `src`, `editmd`, the games. `cpk` installs them over the M4's network, like `apt-get`, or from the extra discs, which are repositories. Booted from the ROMs with `LCP1` to `LCP3`, it is in `/usr/bin` already (section 10). Otherwise copy it from the SD card once, as root (the boot disc has it too: `/media/fd0` for `/mnt`), then:

```
root@lincpc:/root# mount /mnt; cp /mnt/cpk /usr/bin/cpk; chmod 755 /usr/bin/cpk
root@lincpc:/root# cpk update                        (the list of packages, from lincpc.revive8bit.com)
root@lincpc:/root# cpk                               (a menu: groups of packages, to choose from)
root@lincpc:/root# cpk install code
root@lincpc:/root# cpk install @games                (all the games; cpk group lists the groups)
root@lincpc:/root# cpk -s /media/fd0 install csc     (from the disc in the drive instead)
root@lincpc:/root# cpk list --installed
root@lincpc:/root# cpk remove csc
```

In the menu SPACE chooses a package, or a whole group, `r` says that it is to go, RETURN opens a group, `g` does what was chosen, `q` leaves ([CPK.md](CPK.md) has the other keys).

`cpk list` says after each package's name and version what its programs are: `(terminal)`, `(desktop)` for those of the desktop ([DESKTOP.md](DESKTOP.md)), or `(desktop, terminal)`; nothing for a package without programs, such as a language pack. `cpk show NAME` has a `Programs:` line with each program and its kind:

```
root@lincpc:/root# cpk list desk
desk 1.5 (desktop, terminal) [installed]
  A graphical desktop for 1MB of RAM and more: startx, windows, a start menu, ...
root@lincpc:/root# cpk show workbench
...
Programs: workbench (desktop)
```

[CPK.md](CPK.md) has every command, the discs and what is on them, and how to serve the packages from your PC (`make repo`, `tools/cpkd.py`).

**The system itself.** With an M4 Board `cpk upgrade` brings new versions of LinCPC too (package `base`): the system's files go to the SD card, and at the next boot `kexec` starts them instead of the disc's or the ROMs' (`Loading LinCPC ......`). `kexec` says which system runs and which is on the card. [CPK.md](CPK.md) has the details.

## 21. Other languages

The console shows UTF-8: Greek, and the letters of the Western and Central European languages, come as packages, a pack of glyphs and a keyboard layout each. The system's own messages stay in English. The packs need a RAM expansion; the lang disc is `dist/lincpc-lang.dsk`. Install the ones you want, as root:

```
root@lincpc:/root# cpk -s /media/fd0 install lang-el lang-we   (the lang disc in the drive; lang-ce: Central European)
lang: greek latin1 (176 characters, 12 pages; CTRL+SPACE: the keyboard)
root@lincpc:/root# lang -l                  (the packs installed)
root@lincpc:/root# lang greek               (only these, in this order; lang alone: all of them)
root@lincpc:/root# lang off
```

Installing a pack loads it at once, and `/etc/rc` loads all that are installed at every boot. **CTRL+SPACE** changes the keyboard: English, then each pack's layout in turn, then English again. The status bar says which (`EL`, `WE`, `CE`) at column 59.

| | |
|---|---|
| `EL` Greek | the Greek keyboard: each letter where its Latin one is (`a` α, `b` β, `g` γ, `d` δ, `u` θ, `j` ξ, `c` ψ, `v` ω, `w` ς ...); `;` and a vowel: the tonos (ά έ ή ί ό ύ ώ, Ά ...), `:` and ι or υ: the dialytika (ϊ ϋ), `W` and ι or υ: both (ΐ ΰ); `q` and `Q` type `;` and `:` |
| `WE` Western European | dead keys, as on the US International layout: `'` acute (é), `` ` `` grave (è), `^` circumflex (ê), `"` diaeresis (ë), `~` tilde (ñ ã õ); `@` and a key for the rest: `@c` ç, `@s` ß, `@a` å, `@e` æ, `@o` ø, `@d` ð, `@t` þ, `@!` ¡, `@?` ¿, `@<` «, `@>` », `@$` €, `@0` °, `@-` –, `@=` — |
| `CE` Central European | `'` acute (á ć é ĺ ń ó ŕ ś ú ý ź), `"` diaeresis (ä ë ö ü), `^` circumflex (â î ô), `~` caron (č ď ě ľ ň ř š ť ž), `` ` `` breve and ring (ă ğ ů); `@a` ą, `@e` ę, `@l` ł, `@z` ż, `@o` ő, `@u` ű, `@s` ş, `@t` ț, `@d` đ, `@i` ı, `@I` İ, `@c` ç |

A dead key followed by a space, or typed twice, types itself; followed by a key it has nothing for, both.

- It works in the consoles and the windows, in the shell's line editor (DEL and the cursor keys go a character at a time, however many bytes it has), in `edit`, whose lines are edited by the same editor, in `code`, and in a line that a program reads in the kernel's line editor (`cat`, `read`): DEL there takes the whole character away.
- A character no pack has shows as `?`; so does all of UTF-8 when no pack is loaded. The bytes #80-#9F alone still draw the CPC's graphics, as `neofetch`'s picture does.
- What it costs: the glyphs and the code that draws them, 18 pages with all three packs; and every terminal keeps a second byte beside each character, so a console's buffer is 16 pages instead of 8 and a window's 4 instead of 2. A plain 6128 does not have 16 pages in one piece to spare, so the packs need a RAM expansion.
- The packs are made on the PC by `tools/mkfont.py` from a WOFF2 font (`fonts/press-start-2p`, Press Start 2P, SIL Open Font License): each glyph is cut to 8x8 pixels. `tools/mkfont.py greek -o greek.lp --font your.woff2` makes one from another font; a font drawn on a grid of eight gives exact glyphs, others what their outlines give at that size.

## 22. editmd, a Markdown editor

`editmd` edits Markdown files and shows the page they make, after MARKDOWN of V-OS. `editmdcs` is the same editor written in C#. They are the packages `editmd` and `editmdcs`, on the network and on the apps disc, `dist/lincpc-apps.dsk`, with `editmd.cpp` (`editmd.cs` is in the repository: the disc has no room for it). Both need a RAM expansion. To install them, as root: `cpk install editmd editmdcs`, or from the disc, `cpk -s /media/fd0 install editmd editmdcs`. Then:

```
cpc@lincpc:/home/cpc$ editmd notes.md           (a new file if it is not there yet)
cpc@lincpc:/home/cpc$ editmdcs                  (no name yet: CTRL+S asks for one)
```

- **The text.** You edit the text with the marks in it. The cursor keys move. DEL takes the character before the cursor, CLR the one under it. RETURN starts a new line that keeps the indentation of the line before, and TAB puts in blanks up to the next column of four. The top line shows the file, a `*` when it has changed, and the line and column. A text can hold 6144 characters. Lines longer than the screen scroll sideways. A TAB in a file shows as a blank (`editmdcs` makes it one when it reads the file).
- **Moving.** CTRL+A and CTRL+E go to the start and end of the line, CTRL+U and CTRL+D a screen up and down, and CTRL+T and CTRL+Z to the top and end of the text. CTRL+F finds a text, from the cursor on and then from the top.
- **Copy and paste.** CTRL+K marks where a selection starts; the cursor is its other end, and the selection is shown in inverse video. CTRL+C copies it, CTRL+X cuts it, CTRL+V pastes. A selection can be up to 512 characters.
- **Files.** CTRL+S saves, CTRL+W saves under another name, CTRL+O opens a file, and CTRL+N starts a new text. CTRL+Q quits. The editor asks first when the text has changed.
- **The menu.** ESC opens a menu with every command, plus "select all" and "about". Choose with a command's letter, or with the cursor keys and RETURN.
- **The page.** CTRL+P shows the page, starting from the cursor's line. The marks are gone and what they mean is drawn:
  - `#` headings are bold and twice as high, `##` bold and underlined, `###` bold.
  - `**bold**` and `__bold__` are bold; `*italic*` and `_italic_` are slanted.
  - `` `code` `` and ```` ``` ```` blocks are in inverse video.
  - `- * +` lists get a bullet and `1.` lists keep their number.
  - `>` quotes get a bar and slanted text.
  - The text of `[links](to)` is underlined.
  - `---` draws a line across the page.
  - `\` before a mark shows the mark itself.

  A line of the file is a line of the page, wrapped at a blank. On the console the page is in Mode 2, with the CPC's font drawn bold, slanted, underlined or twice as high. In a window or over telnet the terminal shows it, with inverse video for headings, bold and code. Up and down scroll a row, left/right and SPACE a page, and RETURN or ESC go back to the text. On the console, the page's bottom line says which rows of the page are shown (`editmd`) or which line of the file is at its top (`editmdcs`, which lays the page out as it scrolls, since C# is slower).

The two programs compared (a 33-line file on a 6128 with a RAM expansion, in the emulator):

| | editmd (C++) | editmdcs (C#) |
|---|---|---|
| Program | 20,105 bytes in 2 parts | 53,205 bytes in 4 parts |
| Private memory | 52 pages | 72 pages |
| A character typed, on the screen | 0.08 s | 0.14 s |
| The whole screen drawn again (CTRL+T) | 0.5 s | 1.2 s |
| The page shown (CTRL+P) | 1.9 s | 5.5 s |
| The page a row down | 0.18 s | 0.26 s |

The page is drawn a row at a time: a row is made in memory, 80 bytes by 8 lines, and goes to the screen whole. Blank cells cost nothing, and a glyph is made over in a style the first time a cell of that style needs it. Both programs work this way; the C# one lays out only the rows it shows.

`tests/editmd.py` (`make test-editmd`) installs both programs with `cpk` from the apps disc and tests them with the keys: typing, the selection, find, the menu, saving, the page in Mode 2 and in a window.

## 23. joe, Joe's Own Editor

`joe` is the editor of that name on Linux, made again for LinCPC: the package `joe` (`cpk install joe`; it needs a RAM expansion). Its keys are joe's, which are WordStar's: `^K` (CTRL+K) and a letter for files, blocks and searching, single CTRL keys to move and delete. **`^K H`** shows them at the top of the screen.

```
cpc@lincpc:/home/cpc$ joe notes.txt          a file (one that is not there yet: New file)
cpc@lincpc:/home/cpc$ joe +120 big.c         at line 120
cpc@lincpc:/home/cpc$ joe                    a text with no name yet: ^K D asks for one
```

The top line, in inverse, says `I` or `O` (insert or overtype), `W` (word wrap), `A` (autoindent), the file's name, `(Modified)`, the cursor's `Row` and `Col`, the time, and `Ctrl-K H for help`. Questions and messages are on the last line; `^C` gives a question up.

| | |
|---|---|
| Moving | the cursor keys, or `^B` `^F` `^P` `^N`; `^Z` `^X` a word left and right; `^A` `^E` the line's start and end; `^U` `^V` a screen up and down; `^K U` `^K V` the top and the end of the file; `^K L` a line by its number; `^G` the bracket that matches the one under the cursor |
| Deleting | DEL and `^D` (the key CLR too) a character; `^Y` the line; `^W` the word to the right, `^O` the word to the left; `^J` to the line's end |
| Undo | `^_` takes the last command back (characters typed one after the other are one command), `^^` makes it again; `^K -` and `^K =` do the same, for a keyboard where `^_` is three keys (on the CPC it is CTRL+SHIFT+0) |
| Blocks | `^K B` marks the start and `^K K` the end: the block shows in inverse. `^K C` copies it to the cursor, `^K M` moves it, `^K Y` deletes it, `^K W` writes it to a file, `^K .` and `^K ,` move its lines a column in and out |
| Find | `^K F` asks for the text, then for options: `i` ignores the letters' case, `b` goes backwards, `r` replaces (it asks for the new text, and at each place `y`, `n`, or `r` for all the rest), `k` stays inside the block. `^L` finds the next one |
| Files | `^K D` saves (it asks for the name: RETURN keeps it), `^K X` saves and ends, `^C` ends without saving (it asks first if the text was changed), `^K E` edits another file, `^K R` puts a file in at the cursor |
| The rest | `^T` the options: overtype, word wrap, autoindent, the right margin; `^K J` fills the paragraph the cursor is in up to the margin, `^K A` centers the line; `^K SPACE` says where the cursor is and how large the text is; `^R` draws the screen again |

- Word wrap is on for a text and off, with autoindent on, for a program's source (a name that ends in `.c`, `.cpp`, `.h`, `.cs`, `.sb`, `.asm`, `.sh` ...): a line typed past the right margin (76) goes on in the next one, cut at a blank.
- A TAB stays a TAB in the file, and shows as blanks up to the next column that 8 divides. Greek is typed and shown as on the console (UTF-8).
- A file may be larger than the program's memory: up to 64K, 255 characters in a line (longer lines are broken when it is read, and it says so). The text is `code`'s ([CODE.md](CODE.md)): blocks of it are in memory three at a time, the rest in `/tmp`.
- Undo keeps its changes in a file of `/tmp`, up to 60K of them; a new file starts with none.
- What it has not of Linux's joe: several files or windows at once, macros, the shell, regular expressions in a search, syntax colours.
- On the desktop it is **Joe** under Accessories, in a Terminal window; over telnet or ssh it is the same.
- LinCPC's terminal writes some 4000 characters a second and cannot insert a line: a typed character draws the rest of its line, a new line the screen from there down; going down past the last row moves the text up a line, going up past the first jumps half a screen.

## 24. Printing

The package `print` (`cpk install print`; it needs a RAM expansion) has `lpr`, and **Print** for the desktop ([DESKTOP.md](DESKTOP.md)). It prints on the CPC's printer port, on a printer of the network, or into a PDF.

```
cpc@lincpc:/home/cpc$ lpr notes.txt                 80 letters on a line, 62 lines on a page of A4
cpc@lincpc:/home/cpc$ lpr -p -n 2 letter.md         Markdown as it reads, two copies, the page's number under each
cpc@lincpc:/home/cpc$ ls -l /etc | lpr -c           what comes in, in small letters (132 on a line)
cpc@lincpc:/home/cpc$ lpr -o /mnt/letter.pdf letter.md     a PDF on the SD card
cpc@lincpc:/home/cpc$ lpr picture.scr               a screen of Paint's
cpc@lincpc:/home/cpc$ lpr -q                        what waits: its number, its state
cpc@lincpc:/home/cpc$ lpr -k 53                     not that one
```

**Which printer** is said in `/etc/lp.conf` (an example is `/usr/share/lp/lp.conf`), and by each user in `~/.lprc`, which goes over it; without either it is this:

```
printer port            # the printer port; or an address: 192.168.1.50, its name, 192.168.1.50:9100
type epson              # what it understands: epson, pcl, pdf, text
paper a4                # a4 or letter
```

| type | for |
|---|---|
| `epson` | dot matrix printers that know ESC/P: Epson's and those that follow them |
| `pcl` | laser printers (PCL 5) |
| `pdf` | printers that take a PDF, as many of today's do |
| `text` | letters alone, no styles, no Greek |

`-P WHERE` and `-t TYPE` say it for one time. On the network it is port 9100, where printers listen for what is sent to them as it is.

- **Letters the printer has not** (Greek, Polish and so on) are drawn from the console's 8x8 letters. The CPC's printer port has seven data lines, so an Epson gets them seven dots at a time, and `lpr` never sends it a byte over 127.
- **Markdown** (`-m`, or a name that ends in `.md`): headings, **bold**, *slanted*, lists, quotes, code. The line breaks between words.
- **The queue**: `lpr` is done when the text is laid out, and `lpjob` sends it in the background, one job after the other. A printer that is off (`not ready`) or does not answer (`no answer`) is waited for. Jobs are files of `/tmp`, so they do not outlive a restart. `lpr -w` prints at once, without the queue.
- `-r` sends a file as it is, for one that is in the printer's language already.
- A PDF has 100 pages at most.

## Running in Retro Virtual Machine

`tools/rvm.sh run` (or `make rvm`) writes an SD card folder with the disc image and an `AUTOEXEC.BAS`, a machine file with the M4 and SYMBiFACE II devices (mouse and 512K on), and starts RVM with a private configuration. Install the two add-ons into the rig first, as the script's header describes. In RVM press **Alt+M** to give the mouse to the CPC.
