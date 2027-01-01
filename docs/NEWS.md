# News and Weather

Two programs of the desktop, in the package `desknews` (`cpk install desknews`; the M4 Board and a RAM expansion). Both get what they show from [the site of LinCPC](../web/README.md), or the address in `/etc/community`, over plain http: the feeds and the weather service answer over https alone, which the M4 Board does not speak.

![News: what a feed has](img/desk-news.png)

**News** (`desknews`, under Internet) shows the feeds of the site, then what a feed has, the newest first with how long ago it was, then one of its things: the title, the text that the feed gives, the address.

| Key | |
|---|---|
| UP, DOWN, a click | choose; in a text a line up or down |
| RETURN, RIGHT, a second click | read |
| ESC, LEFT, DEL | back |
| SPACE, `-` | a window on, a window back |
| `n`, `p` | the next one, the one before |
| `w` | its page in Web (`deskweb`) |
| `r` | load again (the site itself looks every twenty minutes) |
| `a` | a feed of your own |
| `q` | quit |

**A feed of your own** is an address like `example.org/feed.xml`, RSS or Atom; a page that names its feed does too (`example.org`). It is kept in `~/.news`, an address in each line; **News**, Take it away removes the chosen one. For these the site wants to know who asks: an account and a login in [Community](COMMUNITY.md), and the package `deskweb`, whose `webpass` gets the pass. Without the `https://` an address may have some 50 characters.

![Weather: now, the next hours, a week](img/desk-weather.png)

**Weather** (`deskwthr`, under Internet): type a place's name and RETURN, choose among those that are found. It shows the weather now, the next 24 hours in steps of three, and seven days with their coldest and warmest as bars and the likelihood of rain. **C / F** changes the degrees. The place is kept in `~/.weather`.

The weather is that of [Open-Meteo.com](https://open-meteo.com/), under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

## What the site gives

Lines of text in UTF-8, in the letters that the desktop has, parts of a line with a TAB between them, the last line `end`. An error is a line of English with a status of 4xx or 5xx.

| `GET` | |
|---|---|
| `/api/news` | the feeds: number, name |
| `/api/news/N` | the feed's name, then for each thing: its key, how many minutes ago (-1: not known), its title |
| `/api/news/N/KEY` | the title; the minutes and the address; then its text, a paragraph in each line (no `end`) |
| `/api/news/at?p=PASS&u=ADDRESS` | the same for any feed, with a pass (`POST /api/web/pass`, signed: [COMMUNITY.md](COMMUNITY.md)); `401` with `pass` when it is none |
| `/api/news/at/KEY?p=PASS` | one of its things |
| `/api/weather/find?q=NAME` | places: latitude, longitude, name with region and country |
| `/api/weather/LAT/LON` | see below |

```
$ curl http://lincpc.revive8bit.com/api/weather/37.98/23.73
now	3	1	Mostly clear	93	3	NE          degrees C, WMO code, words, humidity %, wind km/h, from
sun	07:40	17:15
hour	07	3	1	0                       the hour, degrees, code, rain % (eight of them)
day	Thu 31/12	45	Fog	3	15	0	7       code, words, coldest, warmest, rain %, wind (seven)
end
```

What the site learns is which feed and which place are looked at. The weather service learns the place, to a tenth of a degree, and that the site asks; what it said is given to everybody near there for half an hour.

## Tests

`make test-news`: the site's half on the PC, with feeds of its own (RSS 2.0, 1.0, 0.91, Atom, the usual mistakes) and a weather service of its own. `make test-desknews`: the two windows in the emulator with files in the place of the network; with `EMU1984=` also in 1984, over its M4 Board.
