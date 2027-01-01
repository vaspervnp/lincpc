# LinCPC Bridge

A program for a PC beside the Amstrad, with **Windows, Linux or macOS** (plan item 253; its mail since items 81 and 103). The M4 Board of an Amstrad has no TLS, which web and mail servers want today, and an Amstrad has no room for the pages, pictures and maps of today. The bridge has both, and speaks plain http, IMAP and SMTP with LinCPC:

- **Web** ([docs/DESKTOP.md](../docs/DESKTOP.md#the-web-through-a-pc)): https pages made simple, pictures of any kind in the bytes of the CPC's screen, and, with a Chrome, Chromium or Edge on the PC, pages that JavaScript makes.
- **Maps** ([docs/MAPS.md](../docs/MAPS.md)): OpenStreetMap, drawn for the CPC.
- **News** ([docs/NEWS.md](../docs/NEWS.md)): a feed of your own, whatever its address.
- **mail** ([docs/MAIL.md](../docs/MAIL.md)): a mailbox at Gmail, Outlook or wherever, over IMAP and SMTP.
- **what is yours on this PC** ([docs/PC.md](../docs/PC.md)), each only when it is asked for and only for who knows a code: a folder, ssh with the PC's keys, questions to a model (Ollama, LM Studio, Claude), a calendar and contacts at a server (CalDAV, CardDAV), and the PC's screen with its mouse and keys.

The site of LinCPC did the first three until the end of 2026, for people with an account. Now each does it for himself: nobody else sees what you read, and nobody else answers for it.

## On Windows

`lincpc-bridge-setup.exe` (made by `make bridge-setup`, into `dist`) asks what the bridge is to do, for the mail service, whether the CPC is an emulator on this PC or a real one on the home network, and for the ports, and makes the service *LinCPC Bridge*, which starts with Windows. At the end it opens the bridge's own page, which says what to type in LinCPC. Run again it shows the answers of before. It takes the place of MailBridge and keeps what was told to that.

The service runs under an account of its own, `NT SERVICE\LinCPCBridge`, which can do hardly anything on the PC. Its settings are in `lincpc-bridge.conf` in its folder, what it says is in the Event Viewer (Windows Logs, Application, source LinCPCBridge).

That account sees neither your folders nor your ssh keys nor your screen. For those start the bridge yourself, when you are logged in, in place of the service: in a terminal, or by a shortcut to `lincpc-bridge.exe --lan --files C:\Amstrad --screen` in the folder that `shell:startup` opens (Windows key and R). `--assistant` and `--calendar` can also be written into the service's `lincpc-bridge.conf`.

Without the installer: `lincpc-bridge-2.1-win-x64.zip`, unpacked anywhere, and `lincpc-bridge --lan` in a terminal. Windows asks whether its firewall is to let it in.

## On Linux

```bash
tar xf lincpc-bridge-2.1-linux-x64.tar.gz -C ~/.local/share
```

```bash
~/.local/share/lincpc-bridge-2.1-linux-x64/lincpc-bridge install --lan
```

`install` makes a service of yours (systemd, `~/.config/systemd/user/lincpc-bridge.service`) that runs with these options whenever you are logged in; `loginctl enable-linger` keeps it running without that. No root is needed. `lincpc-bridge uninstall` takes it away. `journalctl --user -u lincpc-bridge` has what it says. With options alone, without `install`, it runs in the terminal until CTRL+C.

It needs the library `libicu`, which every desktop has. A firewall on the PC has to let port 6128 in, and 1143 and 1025 for mail.

## On macOS

`lincpc-bridge-2.1-osx-arm64.tar.gz` for a Mac with Apple's processor (M1 and later), `osx-x64` for one with Intel's.

```bash
mkdir -p ~/Applications && tar xf lincpc-bridge-2.1-osx-arm64.tar.gz -C ~/Applications
```

```bash
~/Applications/lincpc-bridge-2.1-osx-arm64/lincpc-bridge install --lan
```

The program is not signed by a developer whom Apple knows. If macOS refuses to start it because it came from the internet, take that mark away from it first, if you trust where you have it from:

```bash
xattr -dr com.apple.quarantine ~/Applications/lincpc-bridge-2.1-osx-arm64
```

`install` makes a LaunchAgent (`~/Library/LaunchAgents/com.lincpc.bridge.plist`), its log is `~/Library/Logs/lincpc-bridge.log`. macOS asks whether the program may take connections. **On a Mac it has not been tried yet**: it is built, and its signature holds, but none was at hand.

## In LinCPC

Once, as root, with the PC's address (`127.0.0.1` for an emulator on the same PC):

```
root@lincpc:/root# cpk install bridge
root@lincpc:/root# bridge 192.168.1.10
LinCPC Bridge 2.1 at http://192.168.1.10:6128
  Web       pages and pictures, https too; feeds of one's own for News
  Web       pages that JavaScript makes (j)
  Maps
  mail      IMAP and SMTP at its ports 1143 1025: a in mail sets the account
Web, Maps, News and mail use it from now on.
```

`deskweb` and `deskmaps` bring the package `bridge` along. The address is kept in `/etc/bridge`; `bridge` alone shows it and asks the PC, `bridge off` goes back to FrogFind. Give the PC a fixed address in your router, or use its name if the router knows that.

`http://127.0.0.1:6128/` on the PC shows the same, and what to type.

## Its words

```
lincpc-bridge [MAIL] [options]
```

| | |
|---|---|
| `MAIL` | `gmail`, `outlook`, `yahoo`, `icloud`, or the servers: `imap.example.com smtp.example.com:587`. Without it: no mail |
| `--lan` | for the Amstrads of the home network. Without it only for this PC |
| `--port N` | for pages and maps (6128); `--imap-port` (1143), `--smtp-port` (1025) for mail |
| `--browser P` | the browser for pages that JavaScript makes: its program, or `none`. Else Chrome, Chromium or Edge, the first that is there |
| `--search osm` | finding places in Maps, see below |
| `--contact M` | a mail address that OpenStreetMap may write to |
| `--files DIR`, `--read-only` | a folder of this PC that LinCPC sees; nothing in it changes |
| `--ssh HOSTS`, `--ssh-config FILE` | the machines that LinCPC reaches by this PC's ssh, or `any` |
| `--assistant W`, `--key-file FILE` | `ollama`, `lmstudio`, `claude`, or the address of a server like the first two; `W=MODEL` that model alone. Several times |
| `--calendar A`, `--contacts A` | `icloud` or a server's address; `--calendar-name N`, `--dav-user U`, `--dav-password-file FILE` |
| `--screen`, `--look` | the PC's screen with its mouse and keys; only to look at |
| `--code C` | the code for these, instead of the one that the bridge makes up |
| `--languages L` | what pages are asked for in (`el,en;q=0.8`) |
| `--no-pages`, `--no-maps` | not those |
| `--name N` | another name by which this PC is known in its network |
| `--listen A`, `--data DIR` | one address of several; where the maps are kept |
| `--imap-mode`, `--smtp-mode` | `tls` or `starttls`, for mail servers with ports of their own; `--cafile FILE`, `--insecure` for their certificates |
| `--conf FILE` | the words from a file. With none at all from `lincpc-bridge.conf` beside the program |
| `--quiet` | does not say who connects |

## Who may use it

There are no accounts. The bridge takes connections from this PC and, with `--lan`, from private addresses (10.x, 172.16 to 172.31, 192.168.x), whatever a router lets through. A page that stands open in a browser of that network cannot use it, by another site's name or by its own. What goes between the Amstrad and the PC is plain, so keep it to a network whose people you trust, the password of your mail above all.

**What is yours** (`--files`, `--ssh`, `--assistant`, `--calendar`, `--contacts`, `--screen`) wants a code besides, in the header of every request: eight letters that the bridge makes up and keeps, shows at its start and on its page at this PC alone. In LinCPC: `bridge 192.168.1.10 CODE`. An address with ten wrong ones in a minute waits for the next. None of them is on until you say so, and `--screen` gives whoever has the code all that you can do at that PC.

## Web pages

- The bridge fetches from ports 80 and 443 and **only from addresses of the public internet**: not from the PC itself, its network, or the special ones, by whatever name, number or redirect one gets there. So nobody reads your router's pages through it.
- At most 6 MB of a page and 12 MB of a picture, 18 seconds, six redirects. No cookies, no scripts, no POST, no passwords. 200 pages and pictures in a minute for one Amstrad.
- The pages' servers see the PC's address, as if you had read them there, and a User-Agent that says `LinCPC-bridge`.
- It writes no list of what was read. Pages and pictures are kept in memory for some minutes.

**Pages that JavaScript makes** are opened in the browser of the PC, without a window, in a profile of its own that has nothing of yours: no cookies, no passwords, no history. It goes when the browser does.

- All that such a page asks for goes out through the bridge (`Live/LiveGate.cs`), which looks at the address of every connection: the public internet and nothing else, whatever a program in the page tries.
- Each Amstrad has a page of its own, for ten minutes after something was done in it last. Between two presses it is frozen. One that does not come to an end is closed after 26 seconds.
- Sound, video, fonts and downloads are not fetched, no permission is given (place, camera, notices), fields for passwords and card numbers are not filled in.
- The browser is spoken to through pipes and opens no port. It starts with the first page that needs it and ends five minutes after the last. It takes some 300 MB meanwhile.

Keep the browser up to date: it runs what strangers have written.

## Maps

The servers of OpenStreetMap live on donations. What they ask is kept by the program, but whoever runs it answers for it.

- **One queue: one request in a second, in the order in which they came**, tiles and searches of all Amstrads together (`Map/MapQueue.cs`). What is in the store is answered at once.
- **The map**, [Vector Tile Usage Policy](https://operations.osmfoundation.org/policies/vector/): the bridge says what it is in every request, keeps each tile for a week at least (500 MB at most) and fetches none that nobody looks at. Nobody may use it to download maps in bulk.
- **The search is off until you turn it on**, with `--search osm` or in the installer. The public [Nominatim](https://operations.osmfoundation.org/policies/nominatim/) wants whoever uses it to have decided so and to be responsible for it: **read its policy first**. In short: one request in a second at most, never one that a person has not just asked for, no lists of places fetched one after the other, answers kept, a User-Agent that says what asks. The bridge keeps to that; an answer is kept for a month. Another Nominatim is `--search https://its.example/search`.

The map is © OpenStreetMap contributors, under the [ODbL](https://www.openstreetmap.org/copyright), and Maps says so.

The maps are kept in `%LOCALAPPDATA%\LinCPC Bridge` (the service: `%ProgramData%\LinCPC Bridge`), `~/.cache/lincpc-bridge` or `~/Library/Caches/lincpc-bridge`. They can be thrown away at any time.

## Mail

`lincpc-bridge gmail` takes plain IMAP and SMTP from LinCPC and makes TLS of it to Gmail: [docs/MAIL.md](../docs/MAIL.md). `tools/mailbridge.py` does that alone, on any PC with Python 3 and nothing else.

## How it is made

```bash
make bridge
```

packs it for the four, with .NET 10 inside, into `dist`; `make bridge RIDS=linux-arm64` for a Raspberry Pi (the SDK fetches that runtime the first time). It needs the .NET 10 SDK. `make bridge-setup` makes the installer, on Windows or from WSL, with [Inno Setup](https://jrsoftware.org/isinfo.php). `dotnet run --project bridge/LinCPC.Bridge -- --lan` tries it out.

| `bridge/LinCPC.Bridge` | |
|---|---|
| `Program.cs`, `Settings.cs`, `Options.cs` | what is put together; the words; what each part is told |
| `Who.cs` | who may use it |
| `Setup.cs` | `install` and `uninstall` on Linux and macOS |
| `Reader/`, `Api/ReaderApi.cs` | pages: passes (`ReaderPass`), addresses (`PageAddress`), pages made simple (`PageText`), pictures for the CPC's screen (`CpcPicture`) |
| `Live/` | pages that JavaScript makes: which browser (`Browsers`), speaking with it (`Chromium`), who has a page open (`LiveTabs`), a page and what is done in it (`LiveTab`), the script that reads and presses it (`page.js`), its way out (`LiveGate`), the addresses (`LiveAddress`) |
| `Map/`, `Api/MapsApi.cs` | vector tiles read (`VectorTile`) and kept (`MapTiles`), asked for one in a second (`MapQueue`), drawn for the CPC (`MapSheet`), put together (`Maps`), places found (`MapFinder`); `MapFonts.cs` is made by `tools/mkmapfont.py` |
| `Key.cs`, `Api/` | the code; what LinCPC asks for, by the part of it that answers |
| `Files/` | a folder: paths that stay in it, short names, photographs for the CPC's screen |
| `Shell/`, `Assistant/` | ssh, whose screen is carried in the CPC's own words; models |
| `Dav/` | CalDAV and CardDAV: events and people read and written (`Event`, `Card`), the server (`DavClient`), both sides made the same (`Sync`) |
| `Desk/` | the screen of Windows, X11 and macOS, and what an Amstrad sees of it (`View`) |
| `Mail/MailRelay.cs`, `Api/NewsApi.cs`, `Api/Status.cs` | mail; feeds of one's own; what the command `bridge` and the page `/` say |
| `web/LinCPC.Fetch` | fetching (`PageFetch`), feeds (`Feeds`) and the letters that an Amstrad has (`Letters`): the site uses them too, for the news of everybody |

An environment variable such as `Map__Pause` or `Reader__Also__0` (`host:port` of your own network that may be read all the same) goes before the words.

`make test-reader`, `test-live` (`BROWSER=/path/to/chrome`), `test-maps`, `test-news`, `test-mail`, `test-pcfolder`, `test-ssh`, `test-assistant`, `test-dav`, `test-pcscreen` and `test-bridgesetup` try it on the PC with stand-ins for the web, OpenStreetMap and a mail service; `make test-deskweb`, `test-deskmaps`, `test-desknews`, `test-deskpc` and `test-bridgeprogs` from LinCPC, in 1984.
