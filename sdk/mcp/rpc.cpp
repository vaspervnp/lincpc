// rpc.cpp - the messages: JSON-RPC 2.0 as MCP has it, in both of its ages. A client of the revision
// 2026-07-28 says in every request which revision it speaks (_meta) and repeats a part of it in the
// header, which has to agree; an older one begins with "initialize". Nothing is remembered between two
// messages, so both can come in any order.

static char g_id[68];                   // the request's id as the client wrote it

static void about()                     // what a client tells its model of this machine
{
    o_str("This is an Amstrad CPC 6128, a Z80 home computer of 1985, running LinCPC, a small Unix-like system. "
    "Its screen shows one of six text consoles (tty1 to tty6, 80 columns: ctrl+f1 to ctrl+f6 on the keypad), a graphical "
    "desktop, or a game. On a console read_screen is much quicker than screenshot; the desktop and games need "
    "screenshot. The desktop is started with the command startx. The pointer's coordinates are those of "
    "screenshot's picture, 640 x 400. The machine is slow: a program takes seconds to start and a window about "
    "a second to be drawn, so look again before you conclude that something did not work.");
}

void o_err(int status, const char *code, const char *text)
{
    o_begin(status);
    o_str("{\"jsonrpc\":\"2.0\",");
    if (g_id[0]) {
        o_str("\"id\":");
        o_str(g_id);
        o_chr(',');
    }
    o_str("\"error\":{\"code\":");
    o_str(code);
    o_str(",\"message\":\"");
    o_str(text);
    o_chr('"');
    if (!strcmp(code, "-32022"))        // the revisions that would do
        o_str(",\"data\":{\"supported\":[\"" MCP_NOW "\",\"" MCP_OLD "\",\"2025-06-18\",\"2025-03-26\"]}");
    o_str("}}");
    o_end();
}

void o_result()
{
    o_begin(200);
    o_str("{\"jsonrpc\":\"2.0\",\"id\":");
    o_str(g_id);
    o_str(",\"result\":{\"resultType\":\"complete\",");
}

static void o_server(const char *name)  // who this is
{
    o_chr('"');
    o_str(name);
    o_str("\":{\"name\":\"lincpc\",\"title\":\"Amstrad CPC with LinCPC\",\"version\":\"" MCP_VERSION "\"}");
}

static int old_version(const char *v)
{
    return !strcmp(v, MCP_OLD) || !strcmp(v, "2025-06-18") || !strcmp(v, "2025-03-26");
}

static void tool_list()                 // /usr/share/mcp/tools.json, as it is
{
    int n, at = 0, room;
    char *to;
    o_result();
    o_str("\"ttlMs\":3600000,\"cacheScope\":\"public\",\"tools\":");
    for (;;) {
        to = o_room(128, &room);
        n = tools_read(to, room, at);
        if (n <= 0)
            break;
        o_more(n);
        at += n;
    }
    if (!at)
        o_str("[]");
    o_str("}}");
    o_end();
}

void answer()
{
    char method[32], v[24];
    char *id, *params, *meta, *name, *e;
    int modern = 0, n;
    g_id[0] = 0;
    e = js_skip(g_body);
    if (!e || *js_ws(e)) {
        o_err(400, "-32700", "Parse error");
        return;
    }
    id = js_find(js_ws(g_body), "id");
    if (id) {
        n = js_skip(id) - id;
        if (*id == '{' || *id == '[' || *id == 'n' || *id == 't' || *id == 'f' || n >= sizeof g_id) {
            o_err(400, "-32600", "Invalid request: the id");
            return;
        }
        memcpy(g_id, id, n);
        g_id[n] = 0;
    }
    if (js_text(js_find(js_ws(g_body), "method"), method, sizeof method) < 0) {
        o_err(400, "-32600", "Invalid request: one message with a method, please");
        return;
    }
    if (!id) {                          // a notification: there is nothing to say to it
        o_empty(202, "");
        return;
    }
    params = js_find(js_ws(g_body), "params");
    name = js_find(params, "name");
    meta = js_find(params, "_meta");
    v[0] = 0;
    js_text(js_find(meta, "io.modelcontextprotocol/protocolVersion"), v, sizeof v);
    if (v[0] || !strcmp(g_hversion, MCP_NOW)) {     // (Mcp-Method alone says nothing: C#'s client sends it to all)
        modern = 1;
        if (!v[0] || !js_find(meta, "io.modelcontextprotocol/clientCapabilities")) {
            o_err(400, "-32602", "Invalid params: _meta must have protocolVersion and clientCapabilities");
            return;
        }
        if (g_http && (strcmp(v, g_hversion) || strcmp(method, g_hmethod))) {
            o_err(400, "-32020", "Header mismatch: MCP-Protocol-Version and Mcp-Method must be the message's");
            return;
        }
        if (strcmp(v, MCP_NOW) && !old_version(v)) {
            o_err(400, "-32022", "Unsupported protocol version");
            return;
        }
        if (g_http && !strcmp(method, "tools/call") && memcmp(g_hname, "=?base64?", 9)) {
            n = strlen(g_hname);        // (a name that needs base 64 is none of ours: refused further on)
            if (!name || *name != '"' || !n || n < sizeof g_hname - 1 && (memcmp(name + 1, g_hname, n) || name[n + 1] != '"')) {
                o_err(400, "-32020", "Header mismatch: Mcp-Name must be the tool's name");
                return;
            }
        }
    } else if (g_hversion[0] && !old_version(g_hversion)) {
        o_err(400, "-32022", "Unsupported protocol version");
        return;
    }
    if (!strcmp(method, "initialize")) {
        v[0] = 0;
        js_text(js_find(params, "protocolVersion"), v, sizeof v);
        o_result();
        o_str("\"protocolVersion\":\"");
        o_str(old_version(v) ? v : MCP_OLD);
        o_str("\",\"capabilities\":{\"tools\":{}},");
        o_server("serverInfo");
        o_str(",\"instructions\":\"");
        about();
        o_str("\"}}");
        o_end();
    } else if (!strcmp(method, "server/discover")) {
        o_result();
        o_str("\"supportedVersions\":[\"" MCP_NOW "\",\"" MCP_OLD "\",\"2025-06-18\",\"2025-03-26\"],"
              "\"capabilities\":{\"tools\":{}},\"_meta\":{");
        o_server("io.modelcontextprotocol/serverInfo");
        o_str("},\"instructions\":\"");
        about();
        o_str("\",\"ttlMs\":3600000,\"cacheScope\":\"public\"}}");
        o_end();
    } else if (!strcmp(method, "ping")) {
        o_result();
        o_str("\"_meta\":{}}}");
        o_end();
    } else if (!strcmp(method, "tools/list"))
        tool_list();
    else if (!strcmp(method, "tools/call")) {
        char tool[24];
        if (js_text(name, tool, sizeof tool) < 0)
            tool[0] = 0;
        call_tool(tool, js_find(params, "arguments"));
    } else
        o_err(modern ? 404 : 200, "-32601", "Method not found");
}
