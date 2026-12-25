// hdb.h - HellenDB, a small relational database that speaks MariaDB's SQL and
// its client protocol. What all the parts share.
//
// The same source builds for LinCPC (tools/lcc.py, a program in several
// parts) and for Linux (g++ -funsigned-char): it keeps to the C++ both
// know, an int may have 16 bits, and everything that touches the system is
// behind the pf_ functions, which have a file for each (pf_lincpc.cpp,
// pf_linux.cpp). Files are written byte by byte in a stated order, so a
// database made on one machine reads on the other.
#ifndef HDB_H
#define HDB_H
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#ifdef __LINCPC__
typedef long i32;                       // 32 bits on both machines
typedef unsigned long u32;
// Every part of the program gets its own copy of these, so the texts they
// are called with can stay in the banks of the code: private memory, which
// all processes of LinCPC share, is too scarce for some 4K of messages.
// (They use what they are given at once and keep no pointer to it.)
#pragma everypart fail failn unsupported ieq word_of text add is_word gotw
#else
typedef int i32;
typedef unsigned int u32;
#endif
typedef unsigned short u16;

#define HDB_VERSION "10.6.0-HellenDB-0.2"       // a MariaDB number first: clients look at it

enum {
    NAMELEN = 12,                       // a database or a table: a name the file system takes
    COLNAME = 16,                       // a column, with the 0 that ends it
    MAXCOLS = 16,                       // columns of a table
    MAXROW = 300,                       // bytes of a row
    MAXSEG = 16,                        // files of a table, and of its indexes: 64K each at most
    SQLMAX = 640,                       // a statement
    NNODES = 64,                        // the parts of its expressions
    MAXSEL = 16,                        // columns of an answer
    MAXKEYS = 4,                        // ORDER BY and GROUP BY columns
    MAXTABS = 2,                        // tables in one SELECT
    MAXAGG = 4,                         // COUNT, SUM, MIN, MAX in one SELECT
    PATHLEN = 64,
    ARENA = 1600,                       // memory of a statement: rows, lists, what is sorted
    MAXDEPTH = 10,                      // brackets inside brackets
    MAXHIGH = 24,                       // operators on top of each other in an expression
    STACK_MIN = 200                     // bytes of stack that must be left before going deeper
};

enum { T_INT = 1, T_VARCHAR = 2, T_CHAR = 3 };                  // column types
enum { F_NOTNULL = 1, F_PRIMARY = 2, F_AUTOINC = 4, F_UNIQUE = 8, F_INDEX = 16 };
enum { V_NULL, V_INT, V_STR, V_DEC };  // V_DEC: num and len ten-thousandths (both below 0 if it is): what AVG gives

struct Value {
    int type;
    i32 num;
    const char *str;                    // len characters, not ended by a 0
    int len;
};

struct Column {
    char name[COLNAME];
    char type;
    char len;                           // of a string column: the most characters
    char flags;
    int off;                            // where its bytes are in a row
};

struct Table {
    int fd;                             // -1: not open. The file at hand,
    int seg;                            // which of the table's it is,
    unsigned per0, per;                 // and the rows that the first one takes, and every other
    int ncols, rowsize;
    unsigned hdr;                       // where the rows begin in the file
    unsigned nslots;                    // rows in the file, used or free
    unsigned maxslots;                  // that fit in its files
    unsigned pos;                       // the slot that the next tb_next() looks at
    unsigned fpos;                      // the slot the file stands at
    unsigned nfree;                     // free slots among them
    i32 autoinc;
    const char *db;                     // the database it is in
    unsigned chain, chash;              // rows found by an index: the next one + 1, the hash they have,
    int chno;                           // and which index (index.cpp)
    char name[NAMELEN + 1];
    Column col[MAXCOLS + 1];            // (one more: ALTER TABLE reads a new definition there)
};

// ---- where an answer goes: the terminal, or a client on the network ----
class Out {
public:
    virtual void ok(u32 affected, u32 insert_id) = 0;           // a statement without rows went well
    virtual void error(int code, const char *text) = 0;
    virtual void begin(int ncols) = 0;                          // rows come: first their columns,
    virtual void column(const char *name, int len, int type, int width) = 0;
    virtual void columns_end() = 0;
    virtual void cell(const Value *v) = 0;                      // then cell after cell,
    virtual void row_end() = 0;                                 // row after row,
    virtual void end() = 0;                                     // and that was all
};

// ---- the system underneath (pf_lincpc.cpp, pf_linux.cpp) ----
enum { PF_READ, PF_RDWR, PF_CREATE };
int pf_open(const char *path, int how);         // a descriptor, or -1
int pf_read(int fd, char *buf, int n);
int pf_write(int fd, const char *buf, int n);
int pf_seek(int fd, unsigned pos);
void pf_close(int fd);
int pf_size(const char *path, unsigned *size);  // 0, or -1: no such file
int pf_isdir(const char *path);
int pf_mkdir(const char *path);
int pf_rmdir(const char *path);
int pf_unlink(const char *path);
int pf_rename(const char *path, const char *to);
void pf_tmp(char *path);                        // how the names of this process's passing files begin
int pf_opendir(const char *path);               // a handle, or -1
int pf_readdir(int d, char *name);              // 1 and the next name (15 characters at most), 0 at the end
void pf_closedir(int d);
int pf_getline(const char *prompt, char *buf, int size);        // a typed line without its newline: its length, -1 at the end
int pf_isatty(void);                            // is somebody typing?
unsigned pf_random(void);                       // 16 bits that are not the same every time
unsigned pf_stack(void);                        // bytes the stack may still grow
int pf_listen(int port, int patient);           // a socket that waits for clients, or -1 (patient: try a while)
int pf_accept(int l, int wait);                 // a client that came to l: its handle (on LinCPC l itself),
                                                // -1 nobody yet (wait: until somebody comes), -2 l is broken
int pf_ready(int c);                            // has the client sent something, or gone?
void pf_nap(int n);                             // sleep n times 20 ms
int pf_recv(int c, char *buf, int n);           // up to n bytes; 0 or less: the client is gone
int pf_send(int c, const char *buf, int n);
void pf_hangup(int c);
int pf_connect(const char *host, int port);     // a connection to a server (a name or a.b.c.d), or -1
void pf_getpass(const char *prompt, char *buf, int size);      // a typed password, not shown

// ---- util.cpp ----
extern int g_errno;                             // what went wrong with the statement at hand, 0: nothing
extern char g_errmsg[];
int fail(int code, const char *text, const char *arg);         // -1, with the error set (%s in text: arg)
int failn(int code, const char *text, const char *arg, int n); // the same for n characters of arg
const char *sqlstate(int code);
int fmt_num(i32 v, char *out);                  // decimal digits and a 0: how many
int str_num(const char *p, int n, i32 *out);    // the number in a string: 1 if that is all it holds
int ieq(const char *p, int n, const char *word);        // n characters are that word, whatever the case
int cmp_str(const char *a, int an, const char *b, int bn);     // as MariaDB compares: no case, no blanks at the end
i32 to_num(const Value *v);                     // a string counts as the number it begins with
int cmp_values(const Value *a, const Value *b); // < 0, 0, > 0; neither is NULL
int like(const char *s, int sn, const char *pat, int pn);
unsigned get16(const char *p);
void put16(char *p, unsigned v);
i32 get32(const char *p);
void put32(char *p, i32 v);
char *arena_get(int n);                         // n bytes that last as long as the statement, or 0
extern char g_arena[];
extern int g_atop;

// ---- sha1.cpp ----
void sha1(const char *data, int len, char *out);        // of at most 55 bytes

// ---- store.cpp ----
extern char g_data[];                           // the directory the databases are in
extern char *g_db;                              // the one in use, "" for none
extern Table g_tab[];
int name_ok(const char *p, int n, char *out);   // a name for a database or a table, in small letters: 0 or -1
void db_path(char *out, const char *db, const char *table);
void seg_path(char *out, const char *db, const char *name, int index, int seg);        // a file of a table, or
                                                // (index) of its indexes
int tb_move(const char *db, const char *name, const char *to);  // all of them get another name (0: they go)
int db_exists(const char *db);
int tb_create(const char *db, const char *name, Table *t);
int tb_open(Table *t, const char *db, const char *name);
void tb_close(Table *t);
void tb_rewind(Table *t);
int tb_next(Table *t, char *row);               // the next row: 1, 0 at the end, -1 for an error; its slot is t->pos - 1
int tb_fetch(Table *t, unsigned slot, char *row);
int tb_store(Table *t, unsigned slot, const char *row);
int tb_sync(Table *t);                          // the header again (the auto_increment number)
int tb_column(Table *t, const char *p, int n);  // the column of that name, or -1
void row_get(Table *t, const char *row, int c, Value *v);
int row_put(Table *t, char *row, int c, const Value *v, int rowno);
void row_clear(Table *t, char *row);
enum { NOSLOT = 0xFFFF };
int tb_place(Table *t, const char *row, unsigned self, char *other, unsigned *slot);
                                                // may this row be stored (self: the slot it is in, or NOSLOT)?
                                                // 0 and a slot for a new one, or -1: a key is there already

int duplicate(Table *t, int c, const Value *v);  // -1, with the error for a key that is there already
int tb_flags(Table *t, int c);                  // the flags of column c, to the file
int tb_columns(Table *t);                       // all of the columns' definitions, to the file

// ---- index.cpp: finding rows by a value ----
int ix_has(Table *t, int c);                    // has the column an index?
unsigned ix_room(Table *t);                     // the rows a table with these indexes can have
int ix_open(Table *t);                          // the indexes at hand, made if need be: 0, or -1
void ix_close(void);
int ix_begin(Table *t);                         // around changes: 0, or -1 with the error set
int ix_put(Table *t, unsigned slot, const char *old, const char *nw);
void ix_end(Table *t);
int ix_first(Table *t, int c, const Value *v);  // the rows whose column c may be v (some may not be),
int ix_next(Table *t, char *row);               // one after the other, as tb_next gives them
int ix_find(Table *t, int c, const Value *v, unsigned self, char *other);
int ix_name(Table *t, int c, char *name);
int ix_rename(Table *t, int c, const char *p, int n);
void ix_unlink_file(Table *t);
int ix_unique(Table *t, int c, char *row, char *other); // has every row a value of its own there? 0, or -1 and the error

// ---- sql.cpp: a statement, read ----
enum {
    S_SELECT = 1, S_INSERT, S_UPDATE, S_DELETE, S_CREATE_DB, S_DROP_DB, S_CREATE_TABLE, S_DROP_TABLE,
    S_USE, S_SHOW_DBS, S_SHOW_TABLES, S_DESCRIBE, S_SHOW_VARS, S_SHOW_INDEX, S_SHOW_NONE,       // (these six from
    S_NOTHING, S_SET_PASSWORD, S_DROP_USER, S_CREATE_INDEX, S_DROP_INDEX,      // S_SHOW_DBS on answer with rows)
    S_ALTER, S_RENAME, S_SHOW_CREATE
};
enum {
    N_INT = 1, N_STR, N_NULL, N_COL, N_VAR, N_FUNC, N_AGG,
    N_ADD, N_SUB, N_MUL, N_DIV, N_MOD, N_NEG,
    N_EQ, N_NE, N_LT, N_LE, N_GT, N_GE, N_AND, N_OR, N_NOT, N_ISNULL, N_LIKE
};
enum { A_COUNT_ALL = 1, A_COUNT, A_SUM, A_AVG, A_MIN, A_MAX };
enum { FN_DATABASE = 1, FN_VERSION, FN_USER, FN_LENGTH, FN_CONNECTION_ID, FN_LAST_INSERT_ID };

struct Node {
    char op, l, r, tab;                 // l, r: other nodes. A column: l its number, tab its table.
                                        // COUNT, SUM ...: tab 1 for (DISTINCT x)
    i32 num;                            // a number. A column: -1 once it is found in a table, before that
                                        // where the name of the table is written, if one was given
    const char *str;                    // a string, the name of a column or of a variable
    int len;
};

struct SelItem {
    int node;                           // -1: every column (of the table with this name, if there is one)
    const char *name;                   // the heading
    int len;
};

struct Stmt {
    int kind;
    int ntab;
    const char *tname[MAXTABS];
    int tlen[MAXTABS];
    const char *alias[MAXTABS];
    int alen[MAXTABS];
    const char *db;                     // a database named in the statement
    int dblen;
    int nsel;
    SelItem sel[MAXSEL];
    int where, having;                  // a node, or -1
    int on;                             // of a LEFT JOIN: what makes two rows a pair
    int left;                           // 1: LEFT JOIN, 2: RIGHT JOIN (every row of that table is in the answer)
    int distinct, explain;
    int ngroup, group[MAXKEYS];
    int norder, order[MAXKEYS], desc[MAXKEYS];
    i32 limit, offset;                  // limit -1: none
    int nset;                           // UPDATE ... SET, and the columns that an INSERT names
    const char *setcol[MAXCOLS];
    int setlen[MAXCOLS];
    char setval[MAXCOLS];
    int nagg;                           // COUNT(), SUM() ...: their nodes
    char agg[MAXAGG];
    int nvals, percol;                  // INSERT: the values, row after row
    char vals[NNODES];
    int ifexists;                       // IF EXISTS, IF NOT EXISTS
    int full;                           // SHOW FULL
    const char *str;                    // a password; SHOW ... LIKE: the pattern
    int slen;
};

extern Node g_node[];
extern int g_nnodes;
extern Stmt g_st;
int parse(char *sql);                   // 0, or -1 with the error set. Table definitions go to g_tab[0]
int unsupported(const char *what);      // -1, with error 1235 set
int alter_list(Table *t, char *map, char *names, const char **to, int *tolen);  // what ALTER TABLE says, done to t
extern int g_params;                    // a ? is good in a statement (one that is only prepared)
extern char g_sqlbuf[];                 // where a statement is read to: from a client or from the terminal

// ---- alter.cpp ----
void do_alter(Out *out);                // ALTER TABLE, RENAME TABLE
void do_show_create(Out *out);

// ---- exec.cpp ----
int open_tables(void);                  // those of the statement: 0 or -1
const char *the_db(void);               // the database the statement is about, or 0
void heads(const char *h, int n);       // the columns of an answer: n names, each ended by a 0
extern u32 g_insert_id;
extern const char *g_user;              // who is asking
void execute(Out *out);                 // the statement in g_st
void run(char *sql, Out *out);          // all of it: read, do, answer
int user_hash(const char *name, char *hash);    // 1 and the 20 bytes, 0: no password, -1: no such user

// ---- proto.cpp ----
void serve(int port);                   // answer clients on that port, several at a time, for ever

#endif
