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
- Visited servers see your server's address and a User-Agent that names your site. No cookies are kept, nothing is sent on but the address. Forms work only when they ask (GET); nobody can log in anywhere through the site.
- Which pages were read is not written down. A page and its pictures stay in memory for twenty minutes (96 MB for all of them).

`Reader__On=false` turns it off; Web then goes to FrogFind, as it does for people without an account.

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
| `Map/`, `Api/MapsApi.cs` | the map: vector tiles read (`VectorTile`) and kept (`MapTiles`), asked for one in a second (`MapQueue`), drawn for the CPC (`MapSheet`), put together (`Maps`), places found (`MapFinder`); `MapFonts.cs` is made by `tools/mkmapfont.py` |
| `Pages/` | the pages; `Lang/el.json` has their Greek, by the English sentence |

After a change of the tables: `cd web/LinCPC.Web && dotnet tool restore && dotnet ef migrations add Name -o Data/Migrations`.

`make test-web` starts the site with a directory of its own and goes through all of it: accounts, mails, the login of an Amstrad (one in Python, `tests/webrig.py`), works, scores, administrators, leaving. `make test-maps` tries the maps, with a stand-in for OpenStreetMap, `make test-reader` the web for Amstrads, with a stand-in for the web. `make test-community` and `make test-deskcomm` do it from LinCPC, in 1984.
