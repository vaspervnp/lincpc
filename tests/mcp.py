#!/usr/bin/env python3
"""mcp.py - mcpd, the MCP server (plan item 218, sdk/mcp)

    python3 tests/mcp.py pc                 the same source built for this PC: the protocol in both of its ages, HTTP, the
                                            pictures against Pillow's reading of them, and the official C# client library if
                                            the PC has it (.NET 10 and the package ModelContextProtocol in its cache)
    python3 tests/mcp.py headless           on LinCPC in the headless emulator, by MCP's stdio: what is typed, pressed and
                                            clicked arrives, and the screenshot is the emulator's own picture, dot by dot
    python3 tests/mcp.py EMU                on LinCPC in 1984 with its M4 Board, over the network (EMU: the 1985 fork's
                                            Windows build)
"""
import base64, http.client, io, json, os, random, shutil, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
WORK = os.path.join(ROOT, "build", "mcp")
TOKEN = "testtesttest"
NOW, OLD = "2026-07-28", "2025-11-25"
META = {"io.modelcontextprotocol/protocolVersion": NOW, "io.modelcontextprotocol/clientCapabilities": {},
        "io.modelcontextprotocol/clientInfo": {"name": "tests/mcp.py", "version": "1"}}
bad = 0

# the firmware's colours by the gate array's numbers, as gx_colours (src/k2/gfx.asm) has them
COLOURS = [0x54, 0x44, 0x55, 0x5C, 0x58, 0x5D, 0x4C, 0x45, 0x4D, 0x56, 0x46, 0x57, 0x5E, 0x40,
           0x5F, 0x4E, 0x47, 0x4F, 0x52, 0x42, 0x53, 0x5A, 0x59, 0x5B, 0x4A, 0x43, 0x4B]


def check(what, ok, show=None):
    global bad
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("      " + str(show)[:1500])
    return ok


def rgb(hw):
    n = COLOURS.index(hw)
    return tuple(v * 255 // 2 for v in (n // 3 % 3, n // 9, n % 3))


def dots(lines, mode, inks):
    """what 200 lines of 80 bytes show: 640 x 400, a colour a dot"""
    pal = [rgb(i) for i in inks]
    out = []
    for l in lines:
        row = []
        for b in l:
            if mode == 2:
                row += [pal[b >> 7 - i & 1] for i in range(8)]
            elif mode == 1:
                for i in range(4):
                    row += [pal[(b >> 7 - i & 1) | (b >> 3 - i & 1) << 1]] * 2
            else:
                for i in range(2):
                    p = (b >> 7 - i & 1) | (b >> 3 - i & 1) << 1 | (b >> 5 - i & 1) << 2 | (b >> 1 - i & 1) << 3
                    row += [pal[p]] * 4
        out += [row, row]
    return out


def picture(data):
    """a PNG: its dots, and what is wrong with it as a file"""
    from PIL import Image
    im = Image.open(io.BytesIO(data))
    im.load()                           # (this checks the CRCs and Adler's sum)
    w, h = im.size
    p = im.convert("RGB").tobytes()
    p = [tuple(p[i:i + 3]) for i in range(0, len(p), 3)]
    return [p[i * w:i * w + w] for i in range(h)]


def message(method, params=None, id=1, meta=META):
    p = dict(params or {})
    if meta:
        p["_meta"] = meta
    m = {"jsonrpc": "2.0", "method": method, "params": p}
    if id is not None:
        m["id"] = id
    return m


class Client:
    """a client of the revision without sessions; every request has its own connection"""
    def __init__(self, port, host="127.0.0.1", token=TOKEN, timeout=120):
        self.port, self.host, self.token, self.timeout = port, host, token, timeout

    def raw(self, method="POST", path="/mcp", body=None, headers=None, chunked=False):
        c = http.client.HTTPConnection(self.host, self.port, timeout=self.timeout)
        h = {"Authorization": "Bearer " + self.token, "Accept": "application/json, text/event-stream",
             "Content-Type": "application/json"}
        h.update(headers or {})
        h = {k: v for k, v in h.items() if v is not None}
        if chunked:
            c.request(method, path, iter([body[i:i + 100] for i in range(0, len(body), 100)]), h, encode_chunked=True)
        else:
            c.request(method, path, body, h)
        r = c.getresponse()
        d = r.read()
        c.close()
        return r.status, dict((k.lower(), v) for k, v in r.getheaders()), d

    def ask(self, method, params=None, id=1, headers=None, meta=META, chunked=False):
        m = message(method, params, id, meta)
        h = {}
        if meta:
            h = {"MCP-Protocol-Version": NOW, "Mcp-Method": method}
            if method == "tools/call":
                h["Mcp-Name"] = params["name"]
        h.update(headers or {})
        s, _, d = self.raw(body=json.dumps(m, ensure_ascii=False).encode(), headers=h, chunked=chunked)
        return s, json.loads(d) if d else None

    def tool(self, name, **args):
        s, a = self.ask("tools/call", {"name": name, "arguments": args})
        if s != 200 or "result" not in a:
            raise RuntimeError("%s: %s %s" % (name, s, a))
        return a["result"]


def text(r):
    return r["content"][0]["text"]


# ---- on this PC -----------------------------------------------------------------------------------------
def screens():
    """screens of every mode: noise, stripes, letters, nothing"""
    rnd = random.Random(218)
    for mode in (0, 1, 2):
        inks = [rnd.choice(COLOURS) for _ in range(17)]
        yield mode, inks, [bytes(80)] * 200
        yield mode, inks, [bytes(rnd.randrange(256) for _ in range(80)) for _ in range(200)]
        yield mode, inks, [bytes([255 if y // 3 & 1 else y]) * 80 for y in range(200)]
        for _ in range(12):             # windows of one byte, letters, lines that differ in a byte or two
            s = [bytearray(80) for _ in range(200)]
            for _ in range(rnd.randrange(1, 30)):
                x, y = rnd.randrange(80), rnd.randrange(200)
                w, h, b = rnd.randrange(1, 81 - x), rnd.randrange(1, 201 - y), rnd.randrange(256)
                kind = rnd.randrange(3)
                for j in range(y, y + h):
                    for i in range(x, x + w):
                        s[j][i] = b if kind else rnd.randrange(256) if rnd.randrange(4) else b
            yield mode, inks, [bytes(l) for l in s]


def on_pc():
    from PIL import Image  # noqa: F401 (without Pillow there is no test of the pictures)
    port = 18218
    screen, log = os.path.join(WORK, "screen.bin"), os.path.join(WORK, "log.txt")
    words = ("$ ls".ljust(80) + "\xe1\xe2 \"quoted\" \\".ljust(80)).encode("latin1").ljust(1920)

    def put(shown, drawn, mode, inks, lines):
        open(screen, "wb").write(bytes([shown, drawn, mode]) + bytes(inks) + b"".join(lines) + words)

    def typed():
        l = open(log).read().split("\n")[:-1] if os.path.exists(log) else []
        open(log, "w").close()
        return [(a.split()[0],) + tuple(int(v) for v in a.split()[1:]) for a in l]
    put(0, 0, 2, [0x54, 0x4B] + [0x54] * 15, [bytes(80)] * 200)
    prog = os.path.join(WORK, "mcpd-pc")
    args = ["-K", TOKEN, "-S", screen, "-L", log, "-T", os.path.join(WORK, "tools.json")]
    srv = subprocess.Popen([prog, "-p", str(port)] + args)
    try:
        time.sleep(0.5)
        c = Client(port)
        # ---- HTTP
        check("without the secret: 401", c.raw(body=b"{}", headers={"Authorization": None})[0] == 401)
        s, h, _ = c.raw(body=b"{}", headers={"Authorization": "Bearer testtesttesx"})
        check("with a wrong one: 401, and what is wanted", s == 401 and h.get("www-authenticate") == "Bearer", h)
        check("a longer and a shorter one: 401", all(c.raw(body=b"{}", headers={"Authorization": "Bearer " + t})[0] == 401
                                                     for t in (TOKEN + "x", TOKEN[:-1], "")))
        check("from a page in a browser (Origin): 403", c.raw(body=b"{}", headers={"Origin": "http://evil.example"})[0] == 403)
        s, h, _ = c.raw("GET")
        check("GET: 405, there is no stream", s == 405 and h.get("allow") == "POST", (s, h))
        check("DELETE: 405, there are no sessions", c.raw("DELETE")[0] == 405)
        check("another path: 404", c.raw(path="/", body=b"{}")[0] == 404)
        check("too long a message: 413", c.raw(body=b" " * 3000)[0] == 413)
        # ---- the protocol of 2026-07-28
        s, a = c.ask("server/discover", id="discover-1")
        r = a.get("result", {})
        check("server/discover", s == 200 and a["id"] == "discover-1" and NOW in r["supportedVersions"] and r["resultType"] == "complete"
              and "tools" in r["capabilities"] and r["cacheScope"] == "public" and r["ttlMs"] > 0
              and r["_meta"]["io.modelcontextprotocol/serverInfo"]["name"] == "lincpc", a)
        s, a = c.ask("tools/list")
        names = [t["name"] for t in a["result"]["tools"]]
        check("tools/list: seven tools with their schemas", s == 200 and names == ["screenshot", "read_screen", "type_text", "press_key",
              "move_mouse", "click", "drag"] and all(t["inputSchema"]["type"] == "object" for t in a["result"]["tools"])
              and "ttlMs" in a["result"], a)
        check("the message in chunks", c.ask("tools/list", chunked=True)[1]["result"]["tools"][0]["name"] == "screenshot")

        def refused(what, status, code, *a, **k):
            s, r = c.ask(*a, **k)
            check(what, s == status and r["error"]["code"] == code, (s, r))
            return r
        r = refused("another version: 400, -32022, and those it knows", 400, -32022, "tools/list",
                    meta=dict(META, **{"io.modelcontextprotocol/protocolVersion": "1900-01-01"}),
                    headers={"MCP-Protocol-Version": "1900-01-01"})
        check("  which it lists", r["error"]["data"]["supported"][0] == NOW)
        refused("the header says another version than the message", 400, -32020, "tools/list", headers={"MCP-Protocol-Version": OLD})
        refused("the header says another method", 400, -32020, "tools/list", headers={"Mcp-Method": "tools/call"})
        refused("the header says another tool", 400, -32020, "tools/call", {"name": "screenshot"}, headers={"Mcp-Name": "click"})
        refused("no Mcp-Name", 400, -32020, "tools/call", {"name": "screenshot"}, headers={"Mcp-Name": ""})
        refused("no client capabilities", 400, -32602, "tools/list",
                meta={"io.modelcontextprotocol/protocolVersion": NOW})
        refused("no method of that name: 404", 404, -32601, "resources/list")
        refused("no tool of that name", 200, -32602, "tools/call", {"name": "format_disc"})
        s, _, d = c.raw(body=b'{"jsonrpc":"2.0","id":1,"method":')
        check("half a message: -32700", s == 400 and json.loads(d)["error"]["code"] == -32700, d)
        for b in (b'[]', b'{"jsonrpc":"2.0","id":{},"method":"ping"}', b'{"jsonrpc":"2.0","id":1}', b'{"a":[1,2,{"b":}]}', b'{"a" 1}',
                  b'[' * 60, b'{"id":1,"method":"\\u12"}', b'""', b'{} {}', b'{"a":1,}'):
            s, _, d = c.raw(body=b)
            check("nonsense refused: %s" % b[:32].decode(), s == 400 and json.loads(d)["error"]["code"] in (-32600, -32700), d)
        s, h, d = c.raw(body=json.dumps(message("notifications/cancelled", {"requestId": 3}, None, None)).encode())
        check("a notification: 202 and nothing more", s == 202 and d == b"", (s, d))
        # ---- the older ones
        s, a = c.ask("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "t", "version": "1"}}, meta=None)
        check("initialize, 2025-06-18", s == 200 and a["result"]["protocolVersion"] == "2025-06-18" and a["result"]["serverInfo"]["name"] == "lincpc"
              and "Amstrad" in a["result"]["instructions"], a)
        s, a = c.ask("initialize", {"protocolVersion": "2031-01-01", "capabilities": {}}, meta=None)
        check("initialize with one it does not know: the last with sessions", a["result"]["protocolVersion"] == OLD, a)
        s, a = c.ask("tools/list", meta=None, headers={"MCP-Protocol-Version": "2025-06-18"}, id=77)
        check("tools/list, the older way", s == 200 and a["id"] == 77 and len(a["result"]["tools"]) == 7)
        check("ping", c.ask("ping", meta=None)[1]["result"] is not None)
        s, a = c.ask("resources/list", meta=None)
        check("no method of that name, the older way: 200", s == 200 and a["error"]["code"] == -32601, (s, a))
        # ---- the tools
        r = c.tool("read_screen")
        check("read_screen: the text, a Greek one too, with quotes", text(r) == "$ ls\n\u03e1\u03e2 \"quoted\" \\\n", r)
        check("  and the cursor", "column 4 of row 5" in r["content"][1]["text"], r)
        check("read_screen of a console that is not in use", c.tool("read_screen", console=6)["isError"])
        typed()
        r = c.tool("type_text", text="ls -l \"\u03b1\"\n\t\\")
        check("type_text", bytes(t[1] for t in typed()) == "ls -l \"\u03b1\"\r\t\\".encode() and not r["isError"], r)
        long = "".join(random.Random(5).choice("abc \u03c9\n\"\\/") for _ in range(800))
        c.tool("type_text", text=long)
        check("a long text", bytes(t[1] for t in typed()) == long.replace("\n", "\r").encode())
        for key, want in (("a", (69, 0, 1)), ("A", (69, 1, 2)), ("ctrl+c", (62, 2, 2)), ("return", (18, 0, 1)), ("copy+shift+f3", (5, 5, 3)),
                          ("+", (28, 1, 2)), ("ctrl++", (28, 3, 3)), ("~", (24, 1, 2)), ("joy_fire", (77, 0, 1)), ("space", (47, 0, 1)), (" ", (47, 0, 1)),
                          ("f0", (15, 0, 1)), ("\"", (65, 1, 2)), ("del", (79, 0, 1))):
            r = c.tool("press_key", key=key)
            t = typed()
            check("press_key %s" % key, t == [("key",) + want, ("key", 255, 0, 0)], (t, r))
        check("press_key three times", (c.tool("press_key", key="x", times=3), len(typed()))[1] == 6)
        for key in ("nokey", "alt+x", ""):
            check("press_key %r: refused" % key, c.tool("press_key", key=key)["isError"] and not typed())
        check("click where there is no pointer: refused", c.tool("click", x=1, y=1)["isError"] and not typed())
        put(0, 1, 1, COLOURS[:17], [bytes(80)] * 200)
        c.tool("move_mouse", x=100, y=50)
        check("move_mouse", typed() == [("mouse", -340, -220, 0), ("mouse", 50, 25, 0)])
        c.tool("move_mouse", dx=-20, dy=6)
        check("move_mouse by a distance", typed() == [("mouse", -10, 3, 0)])
        c.tool("click", x=100, y=50, button="right", times=2)
        check("click, right, twice", typed() == [("mouse", -340, -220, 0), ("mouse", 49, 25, 0), ("mouse", 1, 0, 2), ("mouse", 0, 0, 0),
                                                 ("mouse", 0, 0, 2), ("mouse", 0, 0, 0)])
        c.tool("drag", from_x=0, from_y=0, to_x=200, to_y=100)
        t = typed()
        check("drag", t[:3] == [("mouse", -340, -220, 0), ("mouse", 1, 0, 0), ("mouse", -1, 0, 1)] and t[-1] == ("mouse", 0, 0, 0)
              and sum(m[1] for m in t[3:-1]) == 100 and sum(m[2] for m in t[3:-1]) == 50 and all(m[3] == 1 for m in t[3:-1]), t)
        check("read_screen while a program draws: refused", c.tool("read_screen")["isError"])
        # ---- the pictures
        sizes, n, wrong = [], 0, 0
        for mode, inks, lines in screens():
            put(0, 1, mode, inks, lines)
            r = c.tool("screenshot")
            png = base64.b64decode(r["content"][1]["data"], validate=True)
            try:
                same = picture(png) == dots(lines, mode, inks)
            except Exception as e:
                same = False
                print("      ", e)
            n += 1
            if not same:
                wrong += 1
                open(os.path.join(WORK, "wrong%d.png" % n), "wb").write(png)
            sizes.append(len(png))
        check("%d screenshots, dot by dot (%d to %d bytes)" % (n, min(sizes), max(sizes)), not wrong, "%d wrong" % wrong)
        check("the picture says its kind", r["content"][1]["mimeType"] == "image/png" and "Mode 2" in text(r), text(r))
        # ---- MCP's stdio
        a = subprocess.run([prog, "-s"] + args, input="".join(json.dumps(m) + "\n" for m in (
            message("server/discover", id=1), message("notifications/x", None, None), message("tools/call", {"name": "screenshot"}, 2),
            message("nothing", id=3))) + "not json\n", capture_output=True, text=True)
        l = [json.loads(x) for x in a.stdout.split("\n")[:-1]]
        check("stdio: a line for each request", [x.get("id") for x in l] == [1, 2, 3, None] and l[2]["error"]["code"] == -32601
              and l[3]["error"]["code"] == -32700 and l[1]["result"]["content"][1]["type"] == "image", a.stdout[:300] + a.stderr)
        sdk(port)
        check("the server still runs", srv.poll() is None)
    finally:
        srv.terminate()


CSHARP = """#:package ModelContextProtocol@%s
#:property PublishAot=false
using ModelContextProtocol.Client;
using ModelContextProtocol.Protocol;
var opts = new HttpClientTransportOptions { Endpoint = new Uri(args[0]), TransportMode = HttpTransportMode.StreamableHttp,
    AdditionalHeaders = new Dictionary<string, string> { ["Authorization"] = "Bearer " + args[1] } };
await using var c = args[2] == "" ? await McpClient.CreateAsync(new HttpClientTransport(opts))
    : await McpClient.CreateAsync(new HttpClientTransport(opts), new McpClientOptions { ProtocolVersion = args[2] });
Console.WriteLine("server " + c.ServerInfo.Name + " " + c.NegotiatedProtocolVersion);
Console.WriteLine("tools " + string.Join(" ", (await c.ListToolsAsync()).Select(t => t.Name)));
var r = await c.CallToolAsync("read_screen", new Dictionary<string, object?>());
Console.WriteLine("text " + ((TextContentBlock)r.Content[0]).Text.Split('\\n')[0]);
r = await c.CallToolAsync("type_text", new Dictionary<string, object?> { ["text"] = args[3] });
Console.WriteLine("typed " + (r.IsError == true) + " " + ((TextContentBlock)r.Content[0]).Text);
r = await c.CallToolAsync("screenshot", new Dictionary<string, object?>());
var im = (ImageContentBlock)r.Content[1];
Console.WriteLine("image " + im.MimeType + " " + im.DecodedData.Length);
"""


def sdk_run(url, token, version, typed="x"):
    """the official C# client: its lines, or None if this PC does not have it"""
    dotnet = shutil.which("dotnet") or os.path.expanduser("~/.dotnet/dotnet")
    cache = os.path.expanduser("~/.nuget/packages/modelcontextprotocol")
    if not os.path.exists(dotnet) or not os.path.isdir(cache):
        return None
    d = os.path.join(WORK, "cs")
    os.makedirs(d, exist_ok=True)
    src = CSHARP % sorted(os.listdir(cache))[-1]
    p = os.path.join(d, "client.cs")
    if not os.path.exists(p) or open(p).read() != src:
        open(p, "w").write(src)
    r = subprocess.run([dotnet, "run", p, "--", url, token, version, typed], capture_output=True, text=True, cwd=d, timeout=600)
    return r.stdout + r.stderr


def sdk(port):
    put = open(os.path.join(WORK, "screen.bin"), "r+b")     # (a console again)
    put.write(bytes([0, 0]))
    put.close()
    for v in ("", OLD):
        out = sdk_run("http://127.0.0.1:%d/mcp" % port, TOKEN, v)
        if out is None:
            print("--    the C# client library is not on this PC: left out")
            return
        l = out.split("\n")
        check("the official C# client, %s" % (v or "as it likes"), l[0].startswith("server lincpc " + (v or "20")) and "drag" in l[1] and "$ ls" in l[2]
              and l[3].startswith("typed False") and l[4].startswith("image image/png"), out)


# ---- on LinCPC, without a network ------------------------------------------------------------------------
def disc_file(cpc, name):
    """a file of the disc in the drive, whole records (DATA format: 9 sectors a track from #C1, blocks of 1K)"""
    def block(n):
        return b"".join(bytes(cpc.disc_sector(k // 9, 0xC1 + k % 9)) for k in (2 * n, 2 * n + 1))
    cat = block(0) + block(1)
    out = {}
    want = name.upper().encode().split(b".")
    want = want[0].ljust(8) + (want[1] if len(want) > 1 else b"").ljust(3)
    for i in range(0, 2048, 32):
        e = cat[i:i + 32]
        if e[0] == 0 and bytes(b & 127 for b in e[1:12]) == want:
            out[e[12]] = b"".join(block(b) for b in e[16:32] if b)[:e[15] * 128]
    return b"".join(out[k] for k in sorted(out))


def same_picture(png, im):
    """is that PNG what the emulator shows (its frame, 768 x 272, the border around)? Dot by dot, and each colour
    always the same one, and nearly that. Without the first eight lines: on a console they are the status bar, whose
    clock has gone on since"""
    a = [[None] * 640] * 8 + picture(png)[16::2]
    w, h = im.size
    b = im.tobytes()
    b = [[tuple(b[(y * w + x) * 3:(y * w + x) * 3 + 3]) for x in range(w)] for y in range(h)]

    def at(x0, y0, rows):
        pairs = {}
        for y in rows:
            if y < 8:
                continue
            for p, q in zip(a[y], b[y0 + y][x0:x0 + 640]):
                if pairs.setdefault(p, q) != q:
                    return None
        return pairs if len(set(pairs.values())) == len(pairs) else None
    busy = sorted(range(8, 200), key=lambda y: -len(set(a[y])) * 1000 - sum(a[y][i] != a[y][i + 1] for i in range(639)))[:4]
    for y0 in range(h - 200 + 1):
        for x0 in range(0, w - 640 + 1, 2):
            if at(x0, y0, busy):
                p = at(x0, y0, range(200))
                if p:
                    return all(abs(c - d) < 48 for k, v in p.items() for c, d in zip(k, v))
    return False


def headless():
    import deskrig
    import cc as cctest
    from cpctest import MOD_CTRL  # noqa: F401
    shutil.copy(os.path.join(WORK, "tools.json"), os.path.join(WORK, "tools.txt"))
    D = "build/desk/"
    rig = deskrig.Desk("mcp", [("build/mcp/MCPD", "/usr/bin/mcpd"), ("build/mcp/tools.txt", "/usr/share/mcp/tools.json"),
                               (D + "DESKHELLO", "/usr/bin/deskhello"), (D + "DESKNOTE", "/usr/bin/desknote")],
                       apps=[("sdk/desk/apps/hello", "hello"), ("sdk/desk/apps/notepad", "notepad")], dirs=["/usr/share/mcp"])
    s = rig.s
    check("installed", not rig.failed, rig.failed)
    talks = [0]

    def talk(*messages, poke=None):
        """mcpd on the second console gets these messages, a line each, while the first is on the screen: its answers,
        and the emulator's picture at the end. poke: called two seconds after they began"""
        talks[0] += 1
        req = "".join(json.dumps(message("tools/call", {"name": n, "arguments": a}, i + 1)) + "\n"
                      for i, (n, a) in enumerate((("press_key", {"key": "ctrl+f1"}),) + messages))
        b = req.replace("\n", "\r\n").encode()
        open(os.path.join(rig.build, "REQ.TXT"), "wb").write(b + b"\x1a" * (-len(b) % 128))
        dsk = os.path.join(rig.build, "t%d.dsk" % talks[0])
        subprocess.run(["iDSK", dsk, "-n"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["iDSK", dsk, "-i", "REQ.TXT", "-t", "0"], cwd=rig.build, check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
        rig.shell("clear", 60)
        s.fkey(2)
        s.frames(100)
        cctest.swap(s, dsk)
        cctest.until(s, "cp /media/fd0/req.txt /tmp/a", "cp")
        s.line("clear; mcpd -s < /tmp/a > /tmp/b; echo end=$?", settle=0)
        s.frames(150)
        n = 0
        while rig.running("mcpd") and n < 30000:
            s.frames(10)
            n += 10
            if poke and n == 100:
                poke()
        s.frames(30)
        im = s.cpc.image()
        s.fkey(2)
        s.frames(100)
        said = s.text()
        cctest.until(s, "cp /tmp/b /media/fd0/b.bin", "cp", 6000)
        cctest.until(s, "umount /media/fd0", "um")
        out = disc_file(s.cpc, "b.bin").split(b"\n")[:-1]
        cctest.until(s, "mount /media/fd0", "mo")
        s.fkey(1)
        s.frames(100)
        out = [json.loads(l) for l in out]
        for o, m in zip(out[1:], messages):
            if "result" not in o:
                raise RuntimeError("%s: %s" % (m, o))
        check("  mcpd answered %d messages (%.1f s in all)" % (len(messages), n / 50), len(out) == len(messages) + 1, said)
        return [o["result"] for o in out[1:]], im, n

    area = []
    body = next(int(l[4:8], 16) for l in open(os.path.join(WORK, "MCPD.map")) if l.startswith("g D:") and " g_body " in l)

    def brim():
        """the room its stack has is filled while it waits, and looked at once it has ended (margin)"""
        for k in range(24):
            e = s.cpc.read_ram(s.sym["PROCTAB"] + 64 * k, 64)
            if e[0] not in (0, 5) and bytes(e[52:60]).split(b"\0")[0] == b"mcpd":
                base = 0x8000 + e[12] * 256
                at = s.word(base + 56 + body) + 2056    # (behind the message, its only memory from malloc)
                sp = e[8] | e[9] << 8
                if at < sp - 60:
                    s.cpc.write_ram(at, b"\xa5" * (sp - 60 - at))
                    area[:] = [at, sp - 60 - at]

    def margin():
        b = bytes(s.cpc.read_ram(*area))
        return len(b) - len(b.lstrip(b"\xa5"))

    def png(r):
        return base64.b64decode(r["content"][1]["data"], validate=True)
    # ---- a console
    r, im, _ = talk(("type_text", {"text": "clear; echo one two; echo $((6*7))\n"}), ("read_screen", {"wait_ms": 1500}), ("screenshot", {}))
    check("type_text and read_screen: a command and what it says", text(r[1]).split("\n")[:2] == ["one two", "42"], r[1])
    check("  the cursor behind the prompt", "of row 3." in r[1]["content"][1]["text"] and "tty1" in r[1]["content"][1]["text"], r[1])
    open(os.path.join(WORK, "console.png"), "wb").write(png(r[2]))
    check("screenshot of a console: the emulator's picture (%d bytes)" % len(png(r[2])), same_picture(png(r[2]), im))
    r, im, _ = talk(("type_text", {"text": "clear; sleep 500\n"}), ("press_key", {"key": "ctrl+c"}), ("type_text", {"text": "echo $?.\n"}),
                    ("read_screen", {"wait_ms": 1000}), ("read_screen", {"console": 2}), ("read_screen", {"console": 5}))
    check("press_key ctrl+c ends a program", "^C" in text(r[3]) and "130." in text(r[3]), text(r[3]))
    r2, im, _ = talk(("read_screen", {"wait_ms": 4000}), ("screenshot", {}), ("type_text", {"text": "x"}), ("press_key", {"key": "del"}), poke=brim)
    left = margin()                     # (with the network its stack is some 300 bytes deeper)
    check("its stack: %d bytes were never used" % left, left > 400)
    check("read_screen of the other console", not r[4]["isError"] and "tty2" in r[4]["content"][1]["text"] and "not the one" in r[4]["content"][1]["text"], r[4])
    check("  and of one without a session: refused", r[5]["isError"], r[5])
    long = "echo " + "abcdefghij" * 6 + "\n"
    r, im, _ = talk(("type_text", {"text": "clear\n" + long * 10 + "cat > /tmp/x\n" + "a line\n" * 70}), ("press_key", {"key": "ctrl+d"}),
                    ("type_text", {"text": "clear; wc /tmp/x\n"}), ("read_screen", {"wait_ms": 2000}), ("screenshot", {}))
    check("1.2 K typed ahead: nothing is lost", "70" in text(r[3]) and "490" in text(r[3]), text(r[3]))
    check("screenshot of a console that has scrolled", same_picture(png(r[4]), im))
    r, im, _ = talk(("click", {"x": 1, "y": 1}), ("move_mouse", {"x": 5, "y": 5}))
    check("a console has no pointer", r[0]["isError"] and r[1]["isError"])
    # ---- the desktop
    rig.startx("1 0 2 1")
    r, im, n = talk(("screenshot", {}))
    open(os.path.join(WORK, "desktop.png"), "wb").write(png(r[0]))
    check("screenshot of the desktop: the emulator's picture (%d bytes)" % len(png(r[0])), same_picture(png(r[0]), im) and "Mode 1" in text(r[0]), text(r[0]))
    r, im, _ = talk(("move_mouse", {"x": 300, "y": 120}))
    check("move_mouse: the pointer is there", (rig.desk("px"), rig.desk("py")) == (150, 60), (rig.desk("px"), rig.desk("py"), r))
    r, im, _ = talk(("press_key", {"key": "down", "hold_ms": 300}))
    check("press_key down, held: the desktop's pointer moves", rig.desk("py") > 64 and rig.desk("px") == 150, rig.desk("py"))
    e = rig.apps.index("Notepad")
    c = rig.col()
    # the start menu: its button, then the line of Notepad (deskrig's start does it so)
    r, im, _ = talk(("click", {"x": 3 * c * 2, "y": 388}))
    i = rig.desk("g_menu")
    check("click: the start menu is open", i < 12, i)
    m = s.cpc.read_ram(rig.data("desk") + rig.dsyms["g_win"] + 512 * i, 512)
    r, im, _ = talk(("click", {"x": (m[10] + 6) * c * 2, "y": (m[12] + 2 + 10 * e + 5) * 2}))
    check("click: Notepad starts", rig.wait(lambda: rig.shown("Notepad")), rig.windows())
    rig.idle("desknote")
    words = "The quick brown fox jumps over\nthe lazy dog, 0123456789 times.\nEnd (of it)!"
    r, im, _ = talk(("type_text", {"text": words}), ("screenshot", {"wait_ms": 2000}))
    check("type_text into a window", [l.rstrip() for l in rig.text("Notepad")[:3]] == words.split("\n"), rig.text("Notepad")[:4])
    open(os.path.join(WORK, "notepad.png"), "wb").write(png(r[1]))
    check("  and its picture (%d bytes)" % len(png(r[1])), same_picture(png(r[1]), im))
    x, y, w, h, _ = rig.win("Notepad")
    r, im, _ = talk(("drag", {"from_x": (x + 8) * c * 2, "from_y": (y + 4) * 2, "to_x": (x + 8) * c * 2 + 80, "to_y": (y + 4) * 2 + 20}),
                    ("screenshot", {"wait_ms": 2000}))
    x2, y2 = rig.win("Notepad")[:2]
    check("drag: the window is elsewhere", (x2 - x, y2 - y) == (40 // c, 10), (x, y, x2, y2))
    check("  and its picture", same_picture(png(r[1]), im))
    fox = "".join("%d. The quick brown fox jumps.\n" % k for k in range(1, 16))
    r, im, n = talk(("type_text", {"text": "\n" + fox}))
    got = "\n".join(l.rstrip() for l in rig.text("Notepad"))
    check("a longer text into a window, %.0f characters a second" % (len(fox) / (n / 50)), "15. The quick brown fox jumps." in got
          and "14. The quick brown fox jumps." in got and text(r[0]) == "Typed %d bytes." % (len(fox) + 1), got)
    x, y, w = rig.win("Notepad")[:3]
    r, im, _ = talk(("click", {"x": (x + w - 2) * c * 2 + 2, "y": (y + 4) * 2}))
    check("click on the box in its title: it asks or goes", rig.wait(lambda: rig.win("Notepad") is None or len(rig.windows()) > 1), rig.windows())
    # ---- pictures of every kind, put into the screen's memory: what the assembler makes of them (libx.asm)
    import ctypes
    import keep
    mem = keep.bank_ptr(s, 0xC0)
    kinds, todo = list(screens()), []   # (all noise is 95K in base 64, more than a file holds: forty lines of it)
    for k in (0, 15, 30):
        todo += [(kinds[k][0], kinds[k][1], kinds[k + 1][2][:40] + kinds[k + 5][2][40:160] + kinds[k + 2][2][160:]), kinds[k + 4], kinds[k]]
    for k, (mode, inks, lines) in enumerate(todo):
        def put():
            for y, l in enumerate(lines):
                at = (y & 7) * 2048 + (y >> 3) * 80
                ctypes.memmove(ctypes.addressof(mem.contents) + at, l, 80)
            s.cpc.write_ram(s.sym["GFX_MODE"], bytes([mode]))
            s.cpc.write_ram(s.sym["GFX_PAL"], bytes(inks))
        was = s.cpc.read_ram(s.sym["GFX_MODE"], 1), s.cpc.read_ram(s.sym["GFX_PAL"], 17)
        r, im, n = talk(("screenshot", {"wait_ms": 3000}), poke=put)
        s.cpc.write_ram(s.sym["GFX_MODE"], bytes(was[0]))
        s.cpc.write_ram(s.sym["GFX_PAL"], bytes(was[1]))
        try:
            got, want = picture(png(r[0])), dots(lines, mode, inks)
            diff = [(x, y) for y in range(len(want)) for x in range(len(want[y])) if got[y][x] != want[y][x]]
            box = diff and (min(x for x, _ in diff), min(y for _, y in diff), max(x for x, _ in diff), max(y for _, y in diff))
        except Exception as e:
            box = e
        # (the desktop's clock may turn to the next minute in between: its six columns at the end of the taskbar)
        ok = not box or isinstance(box, tuple) and box[0] >= 592 and box[1] >= 378
        check("  picture %d, Mode %d, dot by dot (%d bytes, %.1f s)%s" % (
            k + 1, mode, len(png(r[0])), n / 50 - 3, ", but for the clock" if ok and box else ""), ok, box)
    r, im, _ = talk(("press_key", {"key": "ctrl+f8"}), ("screenshot", {"wait_ms": 2000}), ("click", {"x": 9, "y": 9}))
    check("a text desktop, and that it has no pointer without a mouse", same_picture(png(r[1]), im) and text(r[1]) == "Text desktop 2"
          and r[2]["isError"], text(r[1]))
    check("the desktop lives", rig.data("desk") is not None)


# ---- on LinCPC in 1984, over the network ------------------------------------------------------------------
# Windows lets nobody but itself in to a program in a new folder, so a relay runs there: it keeps some
# connections open to this side, and joins one to LinCPC's port when something comes through it.
RELAY = r"""param([int]$to, [string]$wsl, [int]$back)
Add-Type -TypeDefinition @'
using System; using System.Net.Sockets; using System.Threading;
public class Relay {
    static void Copy(NetworkStream a, NetworkStream b, TcpClient x, TcpClient y) {
        var m = new byte[4096]; int n;
        try { while ((n = a.Read(m, 0, 4096)) > 0) b.Write(m, 0, n); } catch { }
        try { y.Client.Shutdown(SocketShutdown.Send); } catch { }
    }
    static void One(string wsl, int back, int to) {
        int bad = 0;
        while (bad < 30) {
            TcpClient a = null, b = null;
            try {
                a = new TcpClient(wsl, back); bad = 0;
                var s = a.GetStream(); var m = new byte[4096]; int n = s.Read(m, 0, 4096);
                for (int i = 0; n > 0 && b == null && i < 100; i++)
                    try { b = new TcpClient("127.0.0.1", to); } catch { Thread.Sleep(100); }
                if (b != null) {
                    var u = b.GetStream(); u.Write(m, 0, n);
                    var t = new Thread(() => Copy(s, u, a, b)); t.IsBackground = true; t.Start();
                    Copy(u, s, b, a); t.Join(500);
                }
            } catch { bad++; Thread.Sleep(500); }
            if (a != null) a.Close(); if (b != null) b.Close();
        }
    }
    public static void Run(string wsl, int back, int to) {
        var t = new Thread[4];
        for (int i = 0; i < 4; i++) { t[i] = new Thread(() => One(wsl, back, to)); t[i].Start(); }
        foreach (var x in t) x.Join();
    }
}
'@
[Relay]::Run($wsl, $back, $to)
"""


class Tunnel:
    """a port here that is LinCPC's port on the Windows side"""
    def __init__(self, work, to):
        import queue, socket, threading
        self.back, self.front, self.pool = socket.socket(), socket.socket(), queue.Queue()
        self.back.bind(("0.0.0.0", 0))
        self.front.bind(("127.0.0.1", 0))
        for s in (self.back, self.front):
            s.listen(16)
        self.port = self.front.getsockname()[1]
        ps1 = os.path.join(work, "relay.ps1")
        open(ps1, "w").write(RELAY)
        w = subprocess.run(["wslpath", "-w", ps1], capture_output=True, text=True).stdout.strip()
        wsl = subprocess.run(["hostname", "-I"], capture_output=True, text=True).stdout.split()[0]
        self.p = subprocess.Popen(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", w, str(to), wsl,
                                   str(self.back.getsockname()[1])], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

        def copy(a, b):
            try:
                while True:
                    d = a.recv(4096)
                    if not d:
                        break
                    b.sendall(d)
                b.shutdown(socket.SHUT_WR)
            except OSError:
                pass

        def accept():
            while True:
                try:
                    self.pool.put(self.back.accept()[0])
                except OSError:
                    return

        def serve():
            while True:
                try:
                    a = self.front.accept()[0]
                except OSError:
                    return

                def join(a=a):
                    b = self.pool.get()
                    t = threading.Thread(target=copy, args=(a, b), daemon=True)
                    t.start()
                    copy(b, a)
                    t.join(5)
                    a.close()
                    b.close()
                threading.Thread(target=join, daemon=True).start()
        for f in (accept, serve):
            threading.Thread(target=f, daemon=True).start()

    def close(self):
        self.back.close()
        self.front.close()
        self.p.terminate()


def in1984(emu):
    import tempfile
    import threading
    from sshd import stop_1984
    r = subprocess.run(["make", "-s", "mcp", "repo", "build/cpk/CPK", "dsk"], cwd=ROOT, capture_output=True, text=True)
    if not check("mcpd builds for LinCPC", r.returncode == 0, r.stdout + r.stderr):
        return
    work = tempfile.mkdtemp(prefix="mcp1984", dir=os.environ.get("TMPDIR"))
    rc = os.path.join(ROOT, "rootfs", "etc", "rc")
    saved = open(rc, "rb").read()
    try:                                # the boot disc, with an /etc/rc of the test's
        open(rc, "w").write("mount /mnt\nmount /usr\nchmod 755 /usr/bin/cpk\nsh /mnt/T.SH > /mnt/OUT.TXT\n")
        subprocess.run(["make", "dsk"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), os.path.join(work, "MT.DSK"))
    finally:
        open(rc, "wb").write(saved)
        subprocess.run(["make", "dsk"], cwd=ROOT, stdout=subprocess.DEVNULL)
    for f in os.listdir(emu):
        p = os.path.join(emu, f)
        (shutil.copytree if os.path.isdir(p) else shutil.copy)(p, os.path.join(work, f))
    exe = os.path.join(work, "1984.exe")
    os.chmod(exe, 0o755)
    sd = os.path.join(work, "sd")
    os.makedirs(os.path.join(sd, "usr", "bin"))
    shutil.copytree(os.path.join(ROOT, "dist", "repo", "0.9.0"), os.path.join(sd, "repo", "0.9.0"))
    shutil.copy(os.path.join(ROOT, "build", "cpk", "CPK"), os.path.join(sd, "usr", "bin", "cpk"))
    open(os.path.join(sd, "mcp.cnf"), "w").write("# the test's\ntoken %s\nport 8000\n" % TOKEN)
    open(os.path.join(sd, "T.SH"), "w").write(
        "cpk -y -s /mnt/repo/0.9.0 install mcp > /mnt/I.TXT\necho install=$?\nls -l /etc/mcp.conf\nmcpd -k\ncp /mnt/mcp.cnf /etc/mcp.conf\ncat /etc/svctab\n"
        "service mcp start\nservice\necho == done\n")
    win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
    open(os.path.join(work, "t.conf"), "w").write(
        "[machine]\nmodel=6128\nmemory=4160\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\nrtc=true\nsymbiface_mouse=true\n" % win)
    print("booting in 1984...")
    emu_p = subprocess.Popen([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\MT.DSK" % win,
                              "--paste=|disc\\nrun\"lincpc\\n", "--exit-after=60000"],
                             cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    tun = Tunnel(work, 8000)
    try:
        c = Client(tun.port, timeout=60)
        t0, a = time.time(), None
        while time.time() - t0 < 400 and not a:
            try:
                a = c.ask("server/discover")[1]
            except Exception:
                time.sleep(3)
        if not check("server/discover over the network", a and NOW in a["result"]["supportedVersions"], a):
            return
        print("  answered %d s after the start" % (time.time() - t0))

        def timed(what, f):
            t = time.time()
            r = f()
            print("  %-34s %.1f s" % (what, time.time() - t))
            return r
        s, h, _ = c.raw(body=b"{}", headers={"Authorization": "Bearer nonsense"})
        check("a wrong secret: 401", s == 401, (s, h))
        s, a = timed("tools/list", lambda: c.ask("tools/list"))
        check("tools/list", s == 200 and a["result"]["tools"] == json.load(open(os.path.join(WORK, "tools.json"))), a)
        for _ in range(30):
            if "login:" in text(c.tool("read_screen")):
                break
            time.sleep(3)
        r = timed("type_text, the login", lambda: c.tool("type_text", text="root\n"))
        time.sleep(2)
        c.tool("type_text", text="lincpc\n")
        for _ in range(20):
            r = timed("read_screen", lambda: c.tool("read_screen"))
            if "root@lincpc" in text(r):
                break
            time.sleep(1)
        check("logged in at the console, by type_text", "root@lincpc" in text(r), text(r))
        r = timed("type_text, a command", lambda: c.tool("type_text", text="clear; uname -a; cat /mnt/OUT.TXT\n"))
        r = c.tool("read_screen", wait_ms=1500)
        out = text(r)
        rel = open(os.path.join(ROOT, "src", "release.asm")).read().split('db "')[1].split('"')[0]
        check("uname says this system's number", rel in out, out)
        check("cpk install mcp: the secret is root's alone, the service is in the table", "install=0" in out and "-rw------- " in out
              and "mcp:/usr/bin/mcpd" in out, out)
        r = timed("screenshot", lambda: c.tool("screenshot"))
        p = picture(base64.b64decode(r["content"][1]["data"], validate=True))
        lit = sum(len(set(l)) > 1 for l in p)
        check("screenshot: 640 x 400, with letters on it", len(p) == 400 and len(p[0]) == 640 and lit > 100, lit)
        open(os.path.join(WORK, "net.png"), "wb").write(base64.b64decode(r["content"][1]["data"]))
        # the text desktops, whose pointer moves by cells: /dev/mouse says where it is
        c.tool("press_key", key="ctrl+f8")
        r = c.tool("move_mouse", x=8 * 33 + 4, y=16 * 7 + 8)
        check("a text desktop's pointer moves", not r["isError"] and text(c.tool("screenshot")).startswith("Text desktop 2"), r)
        c.tool("press_key", key="ctrl+f1")
        c.tool("type_text", text="clear; cat /dev/mouse\n")
        r = c.tool("read_screen", wait_ms=500)
        check("  to its place", "33 7 0" in text(r), text(r))
        # several at once: the next client waits while one is served
        got = []

        def one(k):
            try:                        # (the third of them takes longer: two come while it is answered)
                got.append(c.ask("ping", id=k)[1]["id"] if k % 3 else c.tool("read_screen", wait_ms=1000) and k)
            except Exception as e:
                got.append(repr(e))
        for n in range(8):
            th = [threading.Thread(target=one, args=(3 * n + k,)) for k in range(3)]
            for x in th:
                x.start()
                time.sleep(0.15 + 0.1 * (n % 3))        # (two in the same moment: the board keeps one, docs/MCP.md)
            for x in th:
                x.join()
        check("three clients, each while the one before is answered, eight times", sorted(got, key=str) == sorted(range(24), key=str), [g for g in got if isinstance(g, str)])
        out = timed("the C# client: five calls", lambda: sdk_run("http://127.0.0.1:%d/mcp" % tun.port, TOKEN, "", "echo from-c-sharp\n"))
        if out:
            check("the official C# client over the network", "server lincpc " in out and "image image/png" in out, out)
            check("  what it typed ran", "from-c-sharp" in text(c.tool("read_screen", wait_ms=1000)))
        n = 40
        t0 = time.time()
        ok = sum(c.ask("ping", id=k)[1]["id"] == k for k in range(n))
        check("%d requests one after another, %.2f s each" % (n, (time.time() - t0) / n), ok == n, ok)
        try:
            c.tool("type_text", text="clear; service mcp stop; service\n")
        except Exception:               # (it ends before it can answer)
            pass
        time.sleep(4)
        try:
            Client(tun.port, timeout=15).ask("ping")
            check("service mcp stop: nobody answers", False)
        except Exception:
            check("service mcp stop: nobody answers", True)
    finally:
        tun.close()
        stop_1984(work)
        emu_p.kill()
        emu_p.wait()
        if bad == 0:
            shutil.rmtree(work, ignore_errors=True)
        else:
            print("left in", work)


def main():
    a = sys.argv[1:]
    if not a or a[0] == "pc":
        on_pc()
    elif a[0] == "headless":
        headless()
    else:
        in1984(a[0])
    print("FAILED: %d" % bad if bad else "all passed")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
