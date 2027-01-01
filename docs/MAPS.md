# Maps: OpenStreetMap on the Amstrad

**Maps** (`deskmaps`, the package of the same name; in the start menu under Internet) shows the map of [OpenStreetMap](https://www.openstreetmap.org/), the one that its contributors make and that is free for all, in a window of LinCPC's desktop: from the whole world down to the houses of a street. It needs an M4 Board with its WiFi set up (or an emulator that has one), and [LinCPC Bridge](../bridge/README.md) on a PC of the network, with Windows, Linux or macOS.

```
root@lincpc:/root# cpk install deskmaps
root@lincpc:/root# bridge 192.168.1.10          the PC's address, once
```

![The harbour of Chania in Maps](img/desk-maps.png)

| | |
|---|---|
| drag the map | moves it. A short way shows at once, the rest comes when the button is let go |
| the cursor keys | a quarter of the window; with SHIFT half of it |
| `+`, `-`, the two buttons | nearer and further away: 19 steps, each twice the one before |
| a click | that place comes to the middle |
| the right button | to the middle, and nearer |
| **Find**, or `F` | a town, a street, a sight, by its name (Greek too); of several the window asks which one. A mark shows it |
| **?** | whose the map is, and the keys |

At the top stands where the middle is, at the bottom how wide the land in the window is. The window can have any size; closed, it opens again at the same place (`~/.maps`). It has the colours of its desktop's mode: four in Mode 1, two and twice as fine across in Mode 2, and in Mode 0 sixteen:

![The same town in Mode 0](img/desk-maps0.png)

The names are in the letters that LinCPC has, Latin and Greek; a place whose own name is in others has its English one. The Amstrad keeps no maps: without the network there are none.

## How the map gets here

The servers of OpenStreetMap answer over https alone, and the M4 Board has no TLS. So the Amstrad asks **the bridge**, the program on your PC (its address is in `/etc/bridge`), over plain http. The bridge fetches the map's data, keeps them, and draws them in the bytes of the CPC's own screen. OpenStreetMap learns which part of the map your PC looks at, and what is searched for, as if you looked at it in a browser there. [bridge/README.md](../bridge/README.md) says what OpenStreetMap asks in return. **Find** works when the bridge was started with `--search`: read there why.

**The queue.** What the bridge has not in its store it asks of OpenStreetMap, one thing in a second, in the order in which it was wanted, whoever wants it: a part of the map or a place that is searched for. Most views need one to four of them. So a place that nobody has looked at for a week takes a few seconds, more when others wait too, and the rest comes at once. Who would wait for more than some seconds gets status `503`, `Retry-After: 3` and a line like `In the queue: about 12 s`: ask again after three seconds, the place in the queue is kept (for 20 seconds; what nobody asks for again is left out). Maps does so by itself and shows the line; the map can be moved meanwhile.

**The map.** `GET /api/map/MODE/ZOOM/X/Y/WxH`: W bytes (1 to 80) by H lines (1 to 200) of the mode's screen, one line after the other, from column X and line Y of the world on. At zoom 0 the world is 64 columns by 256 lines, and at each zoom twice that; a column is a byte, four of the map's pixels (two in Mode 0, eight in Mode 2). It goes round from east to west. `?first=N` sends the lines from the N-th on, then those above: a program that shows only the middle has it sooner. Zooms go from 1 to 19.

```
$ curl -o part http://192.168.1.10:6128/api/map/1/14/594205/1653906/80x200
```

The pens are the desktop's: paper, black, orange, blue. In Mode 0 twelve more, whose colours the program sets: bright white, pastel blue, pastel green, sea green, white, bright red, bright yellow, bright blue, red.

**A place.** `GET /api/map/find?q=NAME`, with `&x=&y=&z=` (column and line at zoom 19, and the zoom one looks at) places near there first. Each line of the answer has column and line at zoom 19, the zoom that shows the place, what it is and its name, parted by tabs; the last line is `end`.

An error is a line of English of 32 letters at most, with a status of 4xx or 5xx; `503` is the queue.

## In the program

`sdk/desk/maps.cpp`. The picture is one that the desktop keeps and the program draws in (`<deskdraw.h>`), as large as the screen, while the window shows a part of it. So a short drag needs no network. When the map has moved further, what is still good is moved in the picture and only the strips at its sides are asked for; a new zoom is one request, what is seen first, and it is dropped when something else happens meanwhile. The two routines that write into the picture's bank and move it are in `sdk/desk/paint.asm`, since no C++ can run while that bank is there.

**The map is © OpenStreetMap contributors**, under the [Open Database License](https://www.openstreetmap.org/copyright). A mistake on it can be put right by anybody: [openstreetmap.org/fixthemap](https://www.openstreetmap.org/fixthemap).

## Tests

`make test-maps`: the bridge's half, on the PC, with a small world of its own in the place of OpenStreetMap; the queue with its order and its pace. `make test-deskmaps`: the program in 1984, its window beside what the bridge gives, pixel by pixel, in the three modes.
