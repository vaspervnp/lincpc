# The web site of LinCPC

An ASP.NET Core site for .NET 10 (`web/LinCPC.Web`, plan item 209): LinCPC to download, what people have made and sent from their Amstrads, the scores of the games, accounts. What an Amstrad says to it is in [docs/COMMUNITY.md](../docs/COMMUNITY.md).

```bash
make site
```

makes `dist/site`: the discs, the ROMs, the packages and `files.json`, which the page Download shows.

```bash
cd web/LinCPC.Web && dotnet run
```

starts the site on `http://localhost:5080`, for trying it. Without a mail server the mails are written as files into `App_Data/mail`; the link that confirms an account is in there.

## On a server

```bash
dotnet publish web/LinCPC.Web -c Release -o out
```

The server needs the ASP.NET Core 10 runtime (or add `--self-contained -r linux-x64`, and it needs nothing). Copy `out` and `dist/site` there, and run it as a service with an account of its own:

```ini
# /etc/systemd/system/lincpc-web.service
[Unit]
Description=The web site of LinCPC
After=network.target

[Service]
User=lincpc
WorkingDirectory=/srv/lincpc/site
ExecStart=/usr/bin/dotnet /srv/lincpc/site/LinCPC.Web.dll --urls http://127.0.0.1:5080
Environment=ASPNETCORE_ENVIRONMENT=Production
EnvironmentFile=/etc/lincpc-web.conf
Restart=always

[Install]
WantedBy=multi-user.target
```

`/etc/lincpc-web.conf` has the settings, readable by root alone, since passwords are in it. A setting `Site:Address` is written `Site__Address`:

| Setting | |
|---|---|
| `Site__Address` | the site's own address, as the links in the mails have it: `https://lincpc.revive8bit.com` |
| `Site__Data` | the directory it writes: the database, the works, the keys of its cookies. **This is what to back up** |
| `Site__Files` | the copy of `dist/site` |
| `Site__Admins__0`, `__1` ... | the mail addresses of the administrators: they have an account like everybody, and the page Admin besides |
| `Site__Https` | `true`: browsers are sent from http to https |
| `Mail__Host`, `Mail__Port`, `Mail__Tls`, `Mail__User`, `Mail__Password`, `Mail__From` | the mail server. Without it nobody can confirm an account |
| `Google__ClientId`, `Google__ClientSecret` | for the button **With Google**; without them there is none |
| `Reader__On` | `false`: this site does not fetch web pages for Amstrads (see below) |
| `Reader__PerMinute` | pages and pictures in a minute, for one person (60) |
| `Reader__Languages` | the languages in which pages are asked for (`el,en;q=0.8`) |
| `Reader__Agent` | the User-Agent, instead of the one made of `Site__Address` |
| `Reader__Browser` | the program of a Chromium, for pages that JavaScript makes. Empty: there are none (see below) |
| `Reader__Tabs` | so many people have a page open in it at once (4) |
| `Reader__TabMinutes` | and so long after they did something in it last (10) |
| `Reader__Also__0` ... | `host:port` of your own network that may be read all the same |
| `News__Feeds__0`, `__1` ... | the feeds that News shows to everybody: `Name https://address`. Six are set in `appsettings.json`; `""` takes one of them away |
| `News__Minutes` | how long what was fetched serves everybody (20) |
| `Weather__Forecast`, `Weather__Search` | the two addresses of Open-Meteo; empty: this site has no weather |
| `Weather__PerDay` | requests to it in a day (9000) |
| `Map__Contact` | a mail address that OpenStreetMap can write to when something is wrong with what this site asks |
| `Map__Search` | the address of a Nominatim, for finding places. Empty: Maps finds none (see below) |
| `Map__Tiles` | the vector tiles, `https://vector.openstreetmap.org/shortbread_v1/{z}/{x}/{y}.mvt` unless set |
| `Map__Pause` | milliseconds from one request to OpenStreetMap to the next, of all there are (1000). Less only for servers of your own |
| `Map__Days`, `Map__CacheMb` | how long a tile is good without asking (7), how much of them is kept (500) |

**Google** gives the two at console.cloud.google.com: a project, *OAuth consent screen* (external; the scopes `email` and `profile`), *Credentials*, *OAuth client ID*, *Web application*, with the redirect address `https://lincpc.revive8bit.com/signin-google`.

**Maps.** The program Maps of LinCPC ([docs/MAPS.md](../docs/MAPS.md)) gets its map from this site, and the site from OpenStreetMap, whose servers live on donations. What they ask is kept by the program, but the one who runs the site answers for it. All that the site asks of them, tiles and searches of all its users, stands in **one queue: one request in a second, in the order in which they came** (`Map/MapQueue.cs`); what is in the store is answered at once.

- **The map**, [Vector Tile Usage Policy](https://operations.osmfoundation.org/policies/vector/): the site says who it is in every request (`LinCPC-maps/1.0`, with `Site__Address` and `Map__Contact`, so set both), keeps each tile for a week at least and fetches none that nobody looks at. Nobody may use it to download maps in bulk. If they ask you to stop or to go elsewhere, `Map__Tiles` is the place.
- **The search is off until you turn it on.** The public Nominatim of OpenStreetMap wants whoever uses it to have decided so and to be responsible for it. **Read its [usage policy](https://operations.osmfoundation.org/policies/nominatim/) first.** In short: one request in a second at most for all your users together, never a request that a person has not just asked for, no lists of places fetched one after the other, answers kept, a User-Agent that names you, no service whose main purpose is the search. The site keeps to that (the queue, answers for a month). If you agree: `Map__Search=https://nominatim.openstreetmap.org/search`. A Nominatim of your own does as well.

What was fetched lies in `Site__Data/map` and need not be backed up.

**The web, for Amstrads.** The M4 Board speaks no TLS. The browser of LinCPC (Web, [docs/DESKTOP.md](../docs/DESKTOP.md)) therefore gets https pages, and PNG, JPEG and WebP pictures, through this site, if its user has an account here and is logged in with Community. Your server then visits pages that others name, so:

- Only people with an account can do it, `Reader__PerMinute` pages and pictures in a minute each, three at a time, 24 at a time for all together. A person who is blocked cannot.
- Nothing of your own network can be reached: only http and https at ports 80 and 443, only addresses of the public internet. That is looked at when the connection is made, so neither a name nor a redirect gets around it. Pages up to 6 MB, pictures up to 12 MB, 18 seconds.
- Visited servers see your server's address and a User-Agent that names your site. No cookies are kept, nothing is sent on but the address, and forms work only when they ask (GET), unless the site has a browser (below).
- Which pages were read is not written down. A page and its pictures stay in memory for twenty minutes (96 MB for all of them).

`Reader__On=false` turns it off; Web then goes to FrogFind, as it does for people without an account.

**Pages that JavaScript makes.** With a browser on the server the site can open those too, press what an Amstrad presses in them and send the result (`Live/`). It is **off until you set `Reader__Browser`**, because it is more than fetching: programs of strangers run on your server, and what your users press and type there, forms with POST too, comes from your server's address. Give accounts to people accordingly.

1. The browser: Google's [chrome-headless-shell](https://googlechromelabs.github.io/chrome-for-testing/) for `linux64`, unpacked into `/opt` and owned by root, or `chromium` or `google-chrome` from your system's packages (not a snap). `apt` lists what it needs in `deb.deps` beside it. **Keep it up to date**: a browser that runs strangers' programs wants each month's repairs.
2. Its sandbox has to work; the site never turns it off. Ubuntu since 23.10 denies it to a program without a profile. For one in `/opt`, `/etc/apparmor.d/lincpc-chromium`:

   ```
   abi <abi/4.0>,
   include <tunables/global>
   profile lincpc-chromium /opt/chrome-headless-shell-linux64/chrome-headless-shell flags=(unconfined) {
     userns,
   }
   ```

   then `apparmor_parser -r /etc/apparmor.d/lincpc-chromium`. A line `NoNewPrivileges` or `RestrictNamespaces` in the service would stop it as well.
3. In the service, limits for the site and its browser together: `MemoryMax=3G`, `TasksMax=800`, `CPUQuota=200%`. One page takes some 200 to 400 MB.
4. `Reader__Browser=/opt/chrome-headless-shell-linux64/chrome-headless-shell`, and start the site again. If the browser does not start, the log says so and the pages say it on the Amstrad.

What the site does about it:

- **Nothing of your network can be reached** by a page's programs. The browser looks up no names and connects to nobody; all it wants goes through a gate of the site (`Live/LiveGate.cs`), a proxy that this one page has, which looks at the address when it makes the connection, as for the pages above. WebRTC and QUIC, which would go around a proxy, are off. 40 MB for each thing that somebody does, then it is shut.
- Each person has a page of their own, in a profile of its own that is only in memory, gone with its cookies `Reader__TabMinutes` after they did something in it last. Between two presses the page is frozen: no program runs in it. One that does not come to an end is closed after 26 seconds.
- Sound, video, fonts and downloads are not fetched; no permission is given (place, camera, notices); fields for passwords and card numbers are not filled in.
- The browser is spoken to through pipes, opens no port, does not get the site's settings to see, starts with the first page that needs it and ends five minutes after the last.
- The pages' servers see Chromium's User-Agent with your site's name behind it. The browser does not hide what it is, and some sites will not serve it.

**News and weather** ([docs/NEWS.md](../docs/NEWS.md)). The feeds in the settings are for everybody; another one, by its address, is for people with an account, under the rules of the web above. Headlines and summaries are shown as the feeds give them, with their address; look at the terms of those that you add. The weather comes from [Open-Meteo](https://open-meteo.com/en/terms), whose free service is **for sites that are no business**, with less than 10,000 requests a day; its data are CC BY 4.0, and Weather names it. The site keeps an answer for half an hour for all within some ten kilometres, a place that was found for a month, and stops at `Weather__PerDay`. If your site earns money, get a key of theirs or empty the two addresses.

**In front of it** stands Apache (or another), which has the certificate. An Amstrad has no TLS, so **`/api` and `/repo` have to be reachable over plain http, without a redirect**:

```apache
<VirtualHost *:80>
    ServerName lincpc.revive8bit.com
    ProxyPreserveHost On
    RequestHeader set X-Forwarded-Proto http
    ProxyPass        / http://127.0.0.1:5080/
    ProxyPassReverse / http://127.0.0.1:5080/
</VirtualHost>
<VirtualHost *:443>
    ServerName lincpc.revive8bit.com
    SSLEngine on
    # SSLCertificateFile ... SSLCertificateKeyFile ...
    ProxyPreserveHost On
    RequestHeader set X-Forwarded-Proto https
    ProxyPass        / http://127.0.0.1:5080/
    ProxyPassReverse / http://127.0.0.1:5080/
</VirtualHost>
```

(modules `proxy`, `proxy_http`, `headers`, `ssl`). The site itself sends browsers on to https and leaves `/api` and `/repo` alone. It also serves the packages of `cpk` at `/repo/0.9.0/`, from `dist/site`; what Apache served there before is not needed any more.

**A new release**: `make site`, and copy `dist/site` over the old one. The site sees the new `files.json` by itself.

## How it is made

| | |
|---|---|
| `Program.cs` | what is put together, the order of a request, the limits for one address |
| `Data/` | the tables (SQLite, by Entity Framework; the migrations run at the start) |
| `Api/Amstrad.cs` | what the program Community asks |
| `Services/Devices.cs` | the login of an Amstrad with a code, and its signatures |
| `Services/WorkStore.cs`, `WorkRules.cs` | the works: what is taken, how much, where it lies |
| `Services/Screens.cs`, `wwwroot/js/song.js` | a CPC screen as PNG; a song of Music in the browser |
| `Chess/`, `Api/ChessApi.cs` | chess between two Amstrads: the rules (`ChessBoard`), the games and who waits for a move (`ChessTable`) |
| `Reader/`, `Api/ReaderApi.cs` | the web for Amstrads: passes (`ReaderPass`), addresses (`PageAddress`), fetching (`PageFetch`), pages made simple (`PageText`), pictures for the CPC's screen (`CpcPicture`) |
| `Live/` | pages that JavaScript makes: the browser (`Chromium`), who has a page open in it (`LiveTabs`), a page, and what is done in it (`LiveTab`), the script that reads and presses it (`page.js`), its way out (`LiveGate`), the addresses (`LiveAddress`) |
| `News/`, `Api/NewsApi.cs` | feeds (`Feeds`) and the weather (`Weather`) as lines of text |
| `Map/`, `Api/MapsApi.cs` | the map: vector tiles read (`VectorTile`) and kept (`MapTiles`), asked for one in a second (`MapQueue`), drawn for the CPC (`MapSheet`), put together (`Maps`), places found (`MapFinder`); `MapFonts.cs` is made by `tools/mkmapfont.py` |
| `Pages/` | the pages; `Lang/el.json` has their Greek, by the English sentence |

After a change of the tables: `cd web/LinCPC.Web && dotnet tool restore && dotnet ef migrations add Name -o Data/Migrations`.

`make test-web` starts the site with a directory of its own and goes through all of it: accounts, mails, the login of an Amstrad (one in Python, `tests/webrig.py`), works, scores, administrators, leaving. `make test-maps` tries the maps, with a stand-in for OpenStreetMap, `make test-reader` the web for Amstrads, with a stand-in for the web, `make test-live` the pages that JavaScript makes (`BROWSER=/opt/.../chrome-headless-shell`, or one that is installed). `make test-community` and `make test-deskcomm` do it from LinCPC, in 1984.
