# LinCPC: usage and test walkthrough

Each section says what to type and what you should see. Sections 1–7 need only a CPC 6128 (or any emulator) and `dist/lincpc.dsk`; sections 8–10 need an M4 Board and a SYMBiFACE II, real or emulated (`make rvm`).

## 1. Boot

```
RUN"LINCPC
```

The loader prints `Loading LinCPC`, then the kernel takes the screen:

```
LinCPC 0.9 (Z80) - preemptive multi-user kernel for the Amstrad CPC
console: Mode 2, 80x25, tty1-tty6, 4 desktops
memory: 128K RAM, 5 switchable 16K banks, 124 free 256-byte pages
sf2: SYMBiFACE II not found
m4: M4 Board not found (no SD storage, no network)
vfs: root ramfs ready; devfs, procfs, binfs and tmpfs mounted
rtc: no real-time clock - please set the date and time
Enter the current date (dd/MM/yyyy):
```

With the two boards the same lines read `576K RAM, 33 switchable 16K banks`, `SYMBiFACE II found (RTC at #FD14/#FD15, PS/2 mouse at #FD10)`, `M4 Board ROM in slot 6, SD storage and TCP/IP sockets available`, `date and time read from the SYMBiFACE II RTC: ...` — and there is no prompt.

## 2. The date prompt and its limit

![date prompt](img/boot-2-date-check.png)

| Type | Answer |
|---|---|
| `10/12/2026` | `Date rejected: the earliest date LinCPC accepts is 11/12/2026.` and the prompt again |
| `31/02/2027`, `garbage` | `Invalid date. Use dd/MM/yyyy ...` and the prompt again |
| `11/12/2026` | accepted; `Enter the current time (HH:MM or HH:MM:SS):` |
| `25:00` | `Invalid time ...` and the prompt again |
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

## 4. Several consoles, several users

- Press **CTRL+f2**: tty2 comes up with its own login prompt; log in as `guest` / `guest`.
- `who` now shows `cpc tty1` and `guest tty2`; `ps` shows each shell with its `TTY`.
- As guest, `cat /home/cpc/readme.txt` works (mode 0644) but a file cpc made private does not, and `kill` on cpc's shell says `Operation not permitted`.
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

## 8. Mounting

`mount` and `df` list the file systems. `/etc/fstab` describes two more:

```
none      /tmp        tmpfs  rw
/dev/m4   /mnt        m4fs   rw,user,noauto
```

```
cpc@lincpc:/home/cpc$ mount /mnt                    allowed: the entry says "user"
cpc@lincpc:/home/cpc$ ls -l /mnt
cpc@lincpc:/home/cpc$ echo saved by lincpc > /mnt/NOTE.TXT
cpc@lincpc:/home/cpc$ mount -t tmpfs none /mnt
mount: only root can do that (no 'user' entry in /etc/fstab)
cpc@lincpc:/home/cpc$ umount /mnt
```

Without an M4 Board `mount /mnt` answers `mount: No such device`. Root can mount a second RAM file system anywhere: `sudo mount -t tmpfs none /mnt`.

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

## 10. ROM boot (SYMBiFACE II)

Insert `dist/lincpc-rom.dsk` (or enter it on the M4's SD card) and type `RUN"ROMINST"`. It writes `LINCPC.ROM` and the four code ROMs into slots 1–5. After a reset the CPC announces ` LinCPC 0.9 ROM - type |LINCPC to boot`, and `|LINCPC` starts the system without touching a disc. On other ROM boards, load the five files from `dist/rom/` into any free slots with the board's own tools; if a code ROM is missing, `|LINCPC` stops with a red border.

## Running in Retro Virtual Machine

`tools/rvm.sh run` (or `make rvm`) writes an SD card folder with the disc image and an `AUTOEXEC.BAS`, a machine file with the M4 and SYMBiFACE II devices (mouse and 512K on), and starts RVM with a private configuration. Install the two add-ons into the rig first, as the script's header describes. In RVM press **Alt+M** to give the mouse to the CPC.
