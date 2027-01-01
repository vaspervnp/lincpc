# The web site of LinCPC

An ASP.NET Core site for .NET 10 (`web/LinCPC.Web`, plan item 209): LinCPC to download, what people have made and sent from their Amstrads, the scores of the games, accounts. What an Amstrad says to it is in [docs/COMMUNITY.md](../docs/COMMUNITY.md).

```bash
make site
```

makes `dist/site`: the discs, the ROMs, the packages and `files.json`, which the page Download shows. What `make bridge` and `make bridge-setup` have put into `dist`, [LinCPC Bridge](../bridge/README.md) for people's PCs, goes along.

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
| `News__Feeds__0`, `__1` ... | the feeds that News shows to everybody: `Name https://address`. Six are set in `appsettings.json`; `""` takes one of them away |
| `News__Minutes` | how long what was fetched serves everybody (20) |
| `Weather__Forecast`, `Weather__Search` | the two addresses of Open-Meteo; empty: this site has no weather |
| `Weather__PerDay` | requests to it in a day (9000) |

**Google** gives the two at console.cloud.google.com: a project, *OAuth consent screen* (external; the scopes `email` and `profile`), *Credentials*, *OAuth client ID*, *Web application*, with the redirect address `https://lincpc.revive8bit.com/signin-google`.

**Web pages and maps are not the site's.** Until the end of 2026 it fetched them for Amstrads; now [LinCPC Bridge](../bridge/README.md), a program on one's own PC, does.

**News and weather** ([docs/NEWS.md](../docs/NEWS.md)). The feeds in the settings are for everybody; another one, by its address, comes by the bridge on one's own PC. Headlines and summaries are shown as the feeds give them, with their address; look at the terms of those that you add. The weather comes from [Open-Meteo](https://open-meteo.com/en/terms), whose free service is **for sites that are no business**, with less than 10,000 requests a day; its data are CC BY 4.0, and Weather names it. The site keeps an answer for half an hour for all within some ten kilometres, a place that was found for a month, and stops at `Weather__PerDay`. If your site earns money, get a key of theirs or empty the two addresses.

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
| `News/`, `Api/NewsApi.cs` | the weather, and the feeds, as lines of text |
| `../LinCPC.Fetch` | fetching, feeds and the letters that an Amstrad has: the bridge uses them too |
| `Pages/` | the pages; `Lang/el.json` has their Greek, by the English sentence |

After a change of the tables: `cd web/LinCPC.Web && dotnet tool restore && dotnet ef migrations add Name -o Data/Migrations`.

`make test-web` starts the site with a directory of its own and goes through all of it: accounts, mails, the login of an Amstrad (one in Python, `tests/webrig.py`), works, scores, administrators, leaving. `make test-news` tries the news and the weather. `make test-community` and `make test-deskcomm` do it from LinCPC, in 1984.
