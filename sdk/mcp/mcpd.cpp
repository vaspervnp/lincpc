// mcpd.cpp - an MCP server: a client of the Model Context Protocol (Claude, say) sees LinCPC's screen, types
// on its keyboard and moves its mouse, over the network (plan item 218, docs/MCP.md)
//
//      mcpd [-p port]          the server: http://<this machine>:8000/mcp (service mcp start)
//      mcpd -s                 messages on stdin, a line each, answers on stdout (MCP's stdio)
//      mcpd -k                 the secret that a client must send, made if there is none
//      mcpd --install          a line in /etc/svctab, and a secret (cpk runs this)
//
// Root's, because who can type here can do everything here; it needs a RAM expansion, for the calls of the
// kernel that it uses (GFX_LOOK to GFX_PUSH: base 0.9.9).
//
// On LinCPC:  tools/lcc.py sdk/mcp/mcpd.cpp -o MCPD --pages 20
// On Linux:   g++ -funsigned-char -o mcpd sdk/mcp/mcpd.cpp       (for its tests)
//
// This file is the whole program for the compiler: it takes the others in.
#include "mcp.h"
#ifdef __LINCPC__
#include "pf_lincpc.cpp"
#else
#include "pf_linux.cpp"
#endif
#include "out.cpp"
#include "json.cpp"
#include "shot.cpp"
#include "tools.cpp"
#include "rpc.cpp"
#include "http.cpp"

static const char *g_conf = "/etc/mcp.conf";
static int g_port = MCP_PORT;

// /etc/mcp.conf: "token SECRET" and "port N", a line each; # begins a remark
static void conf_load()
{
    char *b = g_body, *p, *q;
    int n = pf_load(g_conf, b, BODY), k;
    if (n < 0)
        return;
    b[n] = 0;
    for (p = b; *p; p = q) {
        for (q = p; *q && *q != '\n'; q++)
            ;
        if (*q)
            *q++ = 0;
        k = strlen(p);
        while (k && (p[k - 1] == ' ' || p[k - 1] == '\r'))
            p[--k] = 0;
        if (!memcmp(p, "token ", 6) && k < 80)
            strcpy(g_token, p + 6);
        else if (!memcmp(p, "port ", 5))
            g_port = atoi(p + 5);
    }
}

static int conf_make()                  // a new secret, of 20 letters and digits (5 bits each)
{
    char t[24], *b = g_body;
    int i;
    for (i = 0; i < 20; i++)
        t[i] = "abcdefghijkmnpqrstuvwxyz23456789"[pf_noise() & 31];
    t[20] = 0;
    strcpy(b, "# /etc/mcp.conf - mcpd, the MCP server (docs/MCP.md)\n"
              "# A client sends the secret in every request: Authorization: Bearer SECRET\n");
    strcat(b, "token ");
    strcat(b, t);
    strcat(b, "\nport 8000\n");
    if (pf_save(g_conf, b) < 0) {
        puts("mcpd: cannot write /etc/mcp.conf");
        return -1;
    }
    strcpy(g_token, t);
    return 0;
}

int main(int argc, char **argv)
{
    int i, lines = 0, key = 0;
    g_body = (char *)malloc(BODY + 8);
    memset(g_body, 0, BODY + 8);
    conf_load();
    for (i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-s"))
            lines = 1;
        else if (!strcmp(argv[i], "-k"))
            key = 1;
        else if (!strcmp(argv[i], "--install"))
            return pf_install() < 0 || !g_token[0] && conf_make() < 0;
        else if (!strcmp(argv[i], "-p") && i + 1 < argc)
            g_port = atoi(argv[++i]);
        else if (pf_option(argv, &i, argc) < 0) {
            puts("usage: mcpd [-p port] | -s | -k | --install");
            return 2;
        }
    if (key) {
        if (!g_token[0] && conf_make() < 0)
            return 1;
        puts(g_token);
        return 0;
    }
    if (pf_start() < 0)
        return 1;
    if (lines) {
        serve_lines();
        return 0;
    }
    if (!g_token[0] && conf_make() < 0)
        return 1;
    serve(g_port);
    return 1;
}
