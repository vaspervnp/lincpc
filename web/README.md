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

**Google** gives the two at console.cloud.google.com: a project, *OAuth consent screen* (external; the scopes `email` and `profile`), *Credentials*, *OAuth client ID*, *Web application*, with the redirect address `https://lincpc.revive8bit.com/signin-google`.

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
| `Pages/` | the pages; `Lang/el.json` has their Greek, by the English sentence |

After a change of the tables: `cd web/LinCPC.Web && dotnet tool restore && dotnet ef migrations add Name -o Data/Migrations`.

`make test-web` starts the site with a directory of its own and goes through all of it: accounts, mails, the login of an Amstrad (one in Python, `tests/webrig.py`), works, scores, administrators, leaving. `make test-community` and `make test-deskcomm` do it from LinCPC, in 1984.
