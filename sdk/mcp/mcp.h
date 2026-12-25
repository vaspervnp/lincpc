// mcp.h - what the files of mcpd share (mcpd.cpp says what it is)
#ifndef MCP_H
#define MCP_H
#ifdef __LINCPC__
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
typedef unsigned long u32;
typedef unsigned u16;
// (their texts stay in the program's banks: private memory is what the desktop has little of)
// (what every line of a screenshot goes through, in one part: a call into another takes 0.2 ms)
#pragma first pf_line bank shot data piece b_put z_get z_set z_at z_ptr z_to o_room o_more o_flush pf_send peek
#pragma everypart o_str o_err o_empty o_server t_fail t_say js_find h_is k_look k_char
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned int u32;
typedef unsigned short u16;
#endif

// of the library (sdk/lib/libx.asm), for shot.cpp; on the PC in png.cpp
int png_line(char *z);
void png_flush(char *z);
void png_put(char *z, int bits, int n);
void png_sums(char *z);
void png_adler(char *z);
void crc32(const char *p, int n, char *crc);
void base64(const char *p, int threes, char *to);

#define MCP_VERSION "1.0"
#define MCP_PORT 8000
#define MCP_NOW "2026-07-28"            // the protocol's revision without sessions, and the last with them
#define MCP_OLD "2025-11-25"

enum { BODY = 2048 };                   // the longest message taken
enum { LINE = 160 };                    // of a line of the HTTP header, as much is kept

// ---- the platform (pf_lincpc.cpp, pf_linux.cpp) ----
int pf_start();                         // the screen and the keys can be reached: 0, or -1 (it said why)
int pf_option(char **argv, int *i, int argc);
int pf_install();
int pf_listen(int port, int patient);   // a socket that waits for clients, or -1 (patient: try a while)
int pf_take(int l);                     // a client that came to l: its connection (on LinCPC l itself), -1: none has
                                        // come yet, -2: l is of no use any more
void pf_nap(int n);                     // n fiftieths of a second, and nothing else
int pf_recv(int c, char *buf, int n);   // waits (a few seconds): bytes, 0 or -1: no more
int pf_send(int c, const char *buf, int n);
void pf_hangup(int c);
void pf_sleep(int ms);
int pf_load(const char *path, char *buf, int n);        // a file, n bytes of it at most: how many, or -1
int tools_read(char *b, int n, int at); // the list of tools: n bytes of it from `at` on
u16 pf_noise();                         // a number that is hard to foresee
int pf_save(const char *path, const char *text);        // a file that only its owner reads

// the screen
struct Screen {
    char shown;                         // 0-5 the consoles, 6-9 the desktops
    char drawn;                         // 1: a program draws on it (the desktop, a game)
    char mode;                          // 0, 1, 2
    char ink[17];                       // the colours of its pens and of the border, as the gate array has them
};
void pf_screen(Screen *s);
void pf_line(int y, char *to);          // the 80 bytes of its pixel line y
int pf_text(int tty, int *x, int *y);   // begins to read a console's text: 0, or -1: there is none; the cursor
void pf_row(int row, u16 *to);          // the 80 characters of a row, as Unicode

// the keyboard and the mouse
int pf_type(int c);                     // a byte, as if typed: 0; 1: nobody reads what is typed; -1: no terminal has the keys
void pf_typed();                        // waits until what was typed is read
void pf_settle(int most);               // waits until nothing runs but this program, so many fiftieths of a second at most
void pf_key(const char *down, int key, int mods);      // the matrix as it seems from now on; the key pressed now (255: none)
int pf_keyseen();                       // counts how often a program looked at the matrix
int pf_pointer(int *x, int *y);         // 0 there is none; 1 a program has the mouse (it alone knows where its
                                        // pointer is); 2 the text desktops' pointer, at column x, row y
int pf_mouse(int dx, int dy, int buttons);      // counts, right and down: 0, or -1: nobody reads them
int pf_released();                      // waits until the program has seen that no button is down: 0, or -1

// ---- http.cpp: a request comes in ----
extern char *g_body;                    // its message, with a 0 behind it
extern char g_token[80];
extern char g_hversion[24], g_hmethod[32], g_hname[48];         // what the header says of the message
extern char g_http;                     // 1 HTTP, 0 lines on stdin and stdout
void serve(int port);
void watch();                           // looks whether the next client has come: to be called while one waits for anything
void serve_lines();

// ---- out.cpp: the answer goes out ----
void o_begin(int status);               // HTTP's status; then the message:
void o_chr(int c);
void o_str(const char *s);
char *o_room(int least, int *room);     // where the next bytes go, for base64
void o_more(int n);
void o_num(int n);
void o_json(int c);                     // a character inside a JSON string (a code point)
void o_end();
void o_empty(int status, const char *more);     // an answer without a message; more lines of the header
extern int g_client;                    // the connection, or 1 for stdout
extern char g_broken;                   // the client has gone

// ---- json.cpp ----
char *js_skip(char *p);                 // behind the value at p, or 0: it is no JSON
char *js_find(char *object, const char *name);          // the value of that member, or 0
int js_text(char *v, char *to, int n);  // the string at v as UTF-8, up to n - 1 bytes: its length, -1: not a string
int js_int(char *v, int *n);            // the number at v: 1, or 0: none, or out of -9999 to 9999

// ---- rpc.cpp: a message is answered ----
void answer();                          // the one in g_body
void o_result();                        // {"jsonrpc":"2.0","id":...,"result":{"resultType":"complete",
void o_err(int status, const char *code, const char *text);

// ---- tools.cpp ----
void call_tool(char *name, char *args);
void t_say(const char *text);           // the result of a tool: a text
void t_fail(const char *text);          // the same, and that it did not work

// ---- shot.cpp ----
void shot(Screen *s);                   // the screen as a PNG in base 64
#endif
