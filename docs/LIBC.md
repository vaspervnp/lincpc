# The C and C++ library

This is the reference of what a C or C++ program for LinCPC can call: every function, macro, constant, type and structure of the SDK's headers, as the library implements it. [SDK.md](SDK.md) tells how a program is built, loaded and debugged; [API.md](API.md) describes the system calls that most of `unistd.h` wraps; [LANGUAGES.md](LANGUAGES.md) compares the languages of LinCPC; [CSLIB.md](CSLIB.md) is the same reference for C#.

## 1. Two compilers, one library

| | `tools/lcc.py` | `cc` |
|---|---|---|
| runs on | the PC (Python 3 and RASM) | the CPC, inside LinCPC (the package `cc`; a RAM expansion) |
| language | C and a good part of C++ (section 2) | C with classes (section 2) |
| headers | `sdk/include`, and with `-I` any other directory (the cryptography of `sdk/crypto`, say) | `/usr/include` on the CPC: short copies kept in `sdk/cc/include` |
| library | `sdk/lib/crt0.asm`, `libx.asm` and `libc.asm`, assembled with the program; only the routines it calls are put in | `/usr/lib/libc.lib`: `crt0.asm` and all of `libc.asm` but the routines marked "lcc only", linked once by `tools/mklib.py`; every program carries all of it (2.1K). Every part of a program that is larger than a bank carries `/usr/lib/libcp.lib`, the same with its variables in private memory |
| `long`, `float` | yes (`libx.asm`) | no |

Both compilers follow the same conventions, so a routine of the library is the same routine for both: arguments pushed last one first, the result in HL (DE and HL for a `long` or a `float`), IX and IY kept, the C name `f` is the label `_f` ([SDK.md](SDK.md), section 5).

**Which compiler has what.** Every entry below says *both*, or *lcc only*. A routine is *lcc only* for one of three reasons:

- it is in `libx.asm`, which `cc` does not have, because `cc` has no `long` and no `float`: `atol`, `atof`, `labs`, `fabs`, `sqrt`, `floor`, and what `cout` and `cin` need for those types;
- it is in `tools/mklib.py`'s list `PC_ONLY`: routines that would cost every program of `cc` room for what few programs use. That is `div64`, `ptrace`, `waitpid`, `ptyopen`, `ptyread`, `ptyclose`, `lang_sys`, `romread`, `desk_sys`, `desk_call`, all of the screen (`gfx_*`), all of the sound (`snd_*`), the routines of the cryptography (`fe_*a`, `sha256_blka`, `sha512_blka`, `aes128_blka`, `ghash_mula`, `ghash_mul8a`) and the routines of the C# runtime;
- it is C code in a header that `cc`'s `/usr/include` does not have: `gfx.h`, `snd.h`, `music.h`, `desk.h`, `http.h`, `math.h`, `setjmp.h`, `lincpc.h` and the headers of `sdk/crypto`.

**The headers of `cc`.** `cc` has `stdio.h`, `stdlib.h`, `string.h`, `unistd.h`, `fcntl.h`, `errno.h` and `iostream`, kept short because every name costs it memory. A function that was not declared returns `int` in `cc`, so they declare only what returns a pointer: `malloc`, `itoa`, `strcpy`, `strcat`, `strchr`, `memcpy`, `memset`, `strerror_r`, `getcwd`. A program for `cc` that uses `memchr` or `memmove` as pointers declares them itself (`char *memmove(char *, char *, int);`). Of the constants, `cc`'s `unistd.h` has `O_RDONLY` `O_WRONLY` `O_RDWR` `O_CREAT` `O_TRUNC` `O_APPEND`, `COOKED`, `SIGINT`, `S_IFMT`, `S_IFDIR`, `struct stat` and `errno`; any other number of `lincpc.h` (section 5.8) is written into the program with a `#define`. `struct lc_time`, `struct jmp_buf`, `struct regs` and the network's `SOCK_STREAM` are not there either.

**What a header costs.** `lcc` compiles every function that the source and its headers define, called or not (a program in parts is the exception: its linker leaves out what nothing calls, [SDK.md](SDK.md) section 3). `gfx.h`, `snd.h`, `desk.h`, `http.h` and the crypto headers carry C code, so include them only where they are used: a `printf("%d\n", 1)` program is 622 bytes, and 2280 with `#include <gfx.h>` beside it. The declarations of `stdio.h`, `string.h`, `stdlib.h` and `unistd.h` cost nothing; of the library only the routines that are called come in.

## 2. The language

### Types

| type | `lcc` | `cc` |
|---|---|---|
| `char` | 8 bits, unsigned (also `signed char`) | 8 bits, unsigned |
| `bool` | 8 bits, `true` `false` | 8 bits |
| `short`, `int` | 16 bits, −32768 to 32767 | the same |
| `unsigned` (`int`) | 16 bits, 0 to 65535 | the same |
| `long`, `unsigned long` | 32 bits; `long long` is read as `long` | — |
| `float`, `double` | 32 bits, IEEE 754 single; `double` is the same type | — |
| pointers | 16 bits | 16 bits |
| `enum` | an `int`; its name is a type | an `int` |
| arrays | of several dimensions | of one dimension |
| `struct`, `class` | yes, also as arguments and results (copied byte by byte) | yes; pass a pointer |
| references `T &` | yes, not as members | — |
| `typedef`, `using Name = type;` | yes | — |

A decimal constant that does not fit an `int` is a `long` (`100000`, or `5L`); `0x8000` to `0xFFFF` are `unsigned`. `1.5` and `1.5f` are `float`. Arithmetic on `int` wraps. The arguments of a call are evaluated last one first by `lcc` and first one first by `cc`: depend on neither.

### What of C++

| | `lcc` | `cc` |
|---|---|---|
| classes | fields, member functions (inside the class or as `Name::f`), `this`, constructors (several, with `: Base(args), member(value)` lists), destructors, one base class, `virtual` and `= 0`, `Base::f()`; `public:` `private:` `protected:` read, not enforced | the same, with one constructor per class; 16 classes, 112 members, 48 virtual functions per program |
| `new` / `delete` | `new T`, `new T(args)`, `new T[n]` (constructors run for each element), `delete`, `delete[]` | `new T`, `new T(args)`, `new T[n]`, `delete` |
| overloading | several functions of one name, chosen by their arguments; operators (`operator+ - * / % == != < > <= >= [] () = += -= … << >> ! ~ ++ --`) as members or on their own; `ostream &operator<<(ostream &, const T &)` makes a class printable | — |
| templates | `template <class T>` (or `typename`, or `<int N>`) for functions and classes: `big(3, 7)`, `big<long>(a, b)`, `Stack<int, 8>`, `Box<Box<int>>` | — |
| streams | `cout`, `cin`, `endl` (section 5.6) | `cout` and `cin` for `char`, `int` and strings |
| other | declarations anywhere, `nullptr`, `const int N = 5;` (also `long` and `float`), casts written `float(x)`, `std::` and `using namespace std;` (accepted and ignored) | declarations anywhere, `const int N = 5;`, `std::` and `using namespace std;` |

Not there, in either: more than one base class, exceptions (`setjmp.h` is the way out of deep calls), namespaces of your own, `enum class`, `union`, `goto`, function pointers, default values for arguments, `static` members and `static` local variables, lambdas, `auto`, initial values in braces for a struct (`P p = {1, 2}`; arrays may have them), `x ?: y`, binary constants, macros with parameters, the standard containers and `string`, and a way for a function with `...` to reach its extra arguments (there is no `stdarg.h`: such functions can be declared, and the library's `printf` is one). `static` and `inline` in front of a global function or variable are accepted and mean nothing. What `cc` lacks besides is in [SDK.md](SDK.md), section 8: references, overloading, operators, templates, `union`, arrays of arrays, initial values for local arrays.

### The preprocessor

| | `lcc` | `cc` |
|---|---|---|
| `#include "file"`, `#include <file>` | `"file"` beside the source first, then the `-I` directories, then `sdk/include` | `"file"` beside the source, `<file>` from `/usr/include`; 4 deep |
| `#define NAME text` | yes; no parameters | the same |
| `#ifdef` `#ifndef` `#else` `#endif` | yes | yes |
| `#if` | `#if 0` is false, anything else true (no expressions) | — (an error) |
| `#undef` | yes | — (an error) |
| `#line N "file"`, `#line 0` | yes (for the map, [SDK.md](SDK.md) section 9) | yes |
| `#pragma` | section 4 | — (an error: `unknown directive`) |
| predefined | `__LINCPC__` (1) | `__LINCPC__` |

`#ifdef __LINCPC__` keeps what only LinCPC knows away from `g++`, which is how the test programs are compiled on the PC too. Both LinCPC compilers define it, and nothing tells one from the other, so a source meant for `cc` as well has no `#pragma`, `#if` or `#undef`.

## 3. Start and end

`crt0.asm` is the first thing in every program. The kernel starts the program with HL pointing at its argument string and IY at its private memory ([SDK.md](SDK.md), section 6). `crt0`:

1. sets the start of the heap (the bottom of private memory; in a program in parts, behind the data, which it first copies there from part 0 and clears);
2. cuts the argument string into words at blanks, in place. A word in double or single quotes is kept together, without the quotes. `argv[0]` is always `"prog"` (the kernel does not pass the program's name), the words follow, `argv[argc]` is 0. At most 11 words are taken; the rest of the line is dropped;
3. calls `main(argc, argv)`. `int main()` and `int main(int argc, char **argv)` both work;
4. ends the program with the low byte of what `main` returns as its exit status, which the parent's `wait` sees and the shell's `$?` shows.

`exit(status)` ends the program at once from anywhere, with the low byte of `status`. Neither runs destructors of global objects (they never run), and neither flushes anything: there is nothing to flush, since `printf`, `puts`, `putchar` and every statement with `cout` write their output before they return.

`errno` is an `int` of the program (`extern int errno;` in `unistd.h` and `errno.h`; `lcc` knows it without a header). A system call that fails leaves the error number there and returns −1; a call that succeeds leaves it alone.

```c
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    int i;
    for (i = 1; i < argc; i++)
        if (unlink(argv[i]) < 0) {
            char why[40];
            printf("%s: %s\n", argv[i], strerror_r(errno, why, 40));
            return 1;
        }
    return 0;
}
```

## 4. Memory

A program has its **image** (code, constants, globals; in a bank) and its **private memory** (stack and heap), as [SDK.md](SDK.md) section 3 explains. The private memory is `--pages N` pages of 256 bytes with `lcc` (default 4, at most 96) and `-m N` with `cc`. The stack grows down from its top. The heap starts at its bottom and grows up.

- `malloc(n)` moves the end of the heap up by `n` bytes and returns where it was. It fails (returns 0) when the heap would come within 128 bytes of the stack pointer as it is at that moment.
- `free(p)` and `delete` give nothing back: the memory comes back when the program ends. A program that allocates and frees in a loop runs out. Allocate what lives long once, and keep a pool of your own for the rest (`#pragma new`, below).
- `new T` takes its memory from `malloc`. When there is none it returns 0, but a constructor still runs on that 0: a program that can run out checks with `stackroom()` first, or uses `malloc` and a function of its own.
- Nothing checks the stack unless the program calls `stackguard()` (section 5.9). `stackroom()` says how much room it still has.
- `setbrk(p)` moves the end of the heap: for a program that manages a heap of its own (the C# runtime does).

**#pragma** lines give `lcc` instructions about memory and speed. `g++` ignores them (put them in `#ifdef __LINCPC__` to keep its warnings away); `cc` refuses them (section 2). [SDK.md](SDK.md), section 3, has the details.

| | |
|---|---|
| `#pragma everypart name ...` | every part of a program in parts gets its own copy of these functions, and strings written in calls to them stay in the bank instead of private memory |
| `#pragma first name ...` | these functions (`name*`: all that start so) go to the front of part 0, so that calls between them stay in one part |
| `#pragma new name` | `new Class` takes its memory from the program's function `name(size)` instead of `malloc` |
| `#pragma nonzero name other` | a call `name(x)` is `x` itself, with `other()` called first when it is 0 (a check done in line) |
| `#pragma element name routine [function]` | a call `name(p, i)` is the assembly routine, with `p` in BC and the `long` `i` in DEHL |
| `#pragma evenlocals` | every local variable begins at an even place of its frame (the collector of the C# runtime reads the stack by words) |
| `#pragma speed name ...`, `#pragma loops name ...` | the functions, or their loops, are left as they were compiled: no repeated code is shared out of them |

**Costs worth knowing.** The Z80 has no multiplication and no division. `__mul` (16 × 16 bits) runs a loop over the bits; a 16-bit division takes about 1400 T-states. `long` and `float` arithmetic are library routines of 24 to 32 steps for a multiplication or division (a `long` one between numbers that fit in 16 bits takes 16 steps). A call of a compiled function costs a frame (`call __enter`); a call into another part of a program in parts about 800 T-states ([SDK.md](SDK.md), section 3).

## 5. The headers

### 5.1 stdio.h

`NULL` (0) and `EOF` (−1). Output goes to descriptor 1 through a buffer of 64 bytes, which each of these functions writes out before it returns; input comes from descriptor 0. There is no `FILE` and no `fopen`: files are descriptors (`open`, `read`, `write`, section 5.9), and the error output is `write(2, ...)`.

**`int printf(const char *format, ...)`** — *both.* Writes the format with the arguments put in. The library's `printf` knows `%d` (signed `int`), `%u` (unsigned), `%x` (hexadecimal, lower case, no leading zeros), `%c`, `%s` and `%%`. It knows no widths, precisions or flags: any other character after `%` takes an argument, prints nothing for it, and what follows it is printed as text (`%5d` prints `d`). Returns 0, not the number of characters.

With `lcc`, when the format is written in the call itself and one of the arguments is a `long` or a `float` (or the format has `%l` or `%f`), the compiler takes the format apart and calls the printing routines directly. Then `printf` also knows `%ld`, `%lu`, `%lx` (for `long`), `%f` (six digits behind the point), `%.Nf` (N digits, up to 15; `%.0f` has no point), and `%g` and `%e`, which print as `cout` does (six digits that count, an exponent when needed). A width in front (`%8.2f`) is accepted and ignored. A `float` of 2^32 or more is printed with an exponent even by `%f`. A `long` or `float` passed with a format that is not written in the call (a variable) is not understood: the library's `printf` reads 16-bit arguments.

```c
printf("%s has %d files\n", dir, n);
printf("%ld bytes, %.1f%% free\n", total, free * 100.0 / total);   /* lcc only */
```

**`int puts(const char *s)`** — *both.* `s` and a newline. Returns 0.

**`int putchar(int c)`** — *both.* One character. Returns `c`. Each call is a system call: for many characters, collect them in a buffer and `write` it, or use `printf("%s")`.

**`int getchar(void)`** — *both.* Reads one byte from descriptor 0: the byte (0 to 255), or `EOF` at the end of input or on an error. On a terminal in its usual mode the user types a line and RETURN first; `getchar` then returns it a byte at a time, the newline last.

**`int getline(char *buf, int size)`** — *both.* Reads a line from descriptor 0 into `buf` with one `read` of at most `size - 1` bytes, and ends it with 0. A newline at its end is taken off. Returns the length (without the newline), or `EOF` at the end of input (`buf` is then empty). A line longer than `size - 1` comes in pieces, one per call. Not POSIX's `getline`, which allocates.

### 5.2 stdlib.h

`NULL`.

**`void exit(int status)`** — *both.* Ends the program with the low byte of `status` (section 3).

**`char *malloc(int n)`** — *both.* `n` bytes from the heap (section 4), or `NULL`. The memory is not cleared.

**`void free(char *p)`** — *both.* Does nothing (section 4).

**`int atoi(const char *s)`** — *both.* The number at the start of `s`: blanks are skipped (spaces only), a `-` makes it negative (a `+` is not read), then decimal digits up to the first other character. 0 when there are none. No overflow check: more than 32767 wraps.

**`long atol(const char *s)`** — *lcc only.* The same as a `long`; a `+` is allowed.

**`float atof(const char *s)`** — *lcc only.* A `float` from text: blanks, a sign, digits with a point, and an exponent (`1.5e-3`, `2E6`). Digits beyond what 32 bits hold move only the point.

**`char *itoa(int n, char *buf)`** — *both.* `n` in decimal into `buf` (7 bytes are enough), ended by 0; returns `buf`. Two arguments: there is no base.

**`int abs(int n)`** — *both.* `abs(-32768)` is −32768.

**`long labs(long n)`** — *lcc only.*

**`int rand(void)`** — *both.* The next pseudo-random number, 0 to 32767 (a 16-bit shift register). Every run starts with the same seed, 12345: call `srand` with something that changes, `srand((int)jiffies())` for example.

**`void srand(int seed)`** — *both.* Starts the sequence again from `seed` (0 counts as 1).

**`void div64(unsigned *a, unsigned *b, unsigned *r)`** — *lcc only.* Divides two unsigned numbers of 64 bits, each kept as four 16-bit words with the lowest first (little endian in memory): `a` becomes the quotient, `r` gets the remainder. `b` must not be 0. The compiler has no 64-bit type; the C# runtime keeps its `long` this way.

### 5.3 string.h

`NULL`. Lengths and counts are `int`: 0 to 32767 (`memcpy` and the like take up to 65535 if the count is passed as `unsigned`). Comparisons look at bytes as unsigned and return −1, 0 or 1. None of them checks for `NULL`.

| | |
|---|---|
| `int strlen(const char *s)` | *both.* The bytes before the 0. |
| `char *strcpy(char *to, const char *from)` | *both.* Copies `from` with its 0; returns `to`. |
| `char *strcat(char *to, const char *from)` | *both.* Appends `from` to the string in `to`; returns `to`. |
| `int strcmp(const char *a, const char *b)` | *both.* −1 when `a` sorts first, 0 when they are the same, 1 when `b` sorts first. |
| `char *strchr(const char *s, int c)` | *both.* The first byte `c` in `s` (also the 0 at its end, for `c` = 0), or `NULL`. |
| `char *memcpy(char *to, const char *from, int n)` | *both.* `n` bytes (`ldir`, 21 T-states a byte); returns `to`. The two must not overlap with `to` above `from`. |
| `char *memmove(char *to, const char *from, int n)` | *both.* The same; they may overlap. |
| `int memcmp(const char *a, const char *b, int n)` | *both.* −1, 0 or 1, over `n` bytes. In `lcc`'s programs two bytes at a time, 11.5 µs a byte (80 bytes that are the same: 1.2 ms with the call); in `cc`'s 19 µs, a shorter loop, since `cc` puts the whole library in every program (`lcc.py --lib-define LX_CMP1` chooses it too). |
| `char *memset(char *to, int c, int n)` | *both.* `n` bytes of `c`; returns `to`. |
| `char *memchr(const char *s, int c, int n)` | *both.* The first byte `c` of the `n` (`cpir`, 21 T-states a byte), or `NULL`. |
| `char *strerror_r(int err, char *buf, int size)` | *both.* The system's text for an error number into `buf`, from the kernel (`sysinfo(SI_STRERR)`); returns `buf`. `size` is not checked: give 40 bytes. |

There is no `strncpy`, `strncmp`, `strrchr`, `strstr`, `strdup`, `sprintf` or `toupper`; programs write the few lines they need. Putting text together in a buffer with `memcpy` and `itoa`, rather than a character at a time, is what makes a program fast ([SDK.md](SDK.md), section 1, on `fm.cpp`).

### 5.4 math.h

*lcc only*, for `float`.

| | |
|---|---|
| `float fabs(float x)` | `x` without its sign. |
| `float sqrt(float x)` | Five steps of Newton's method from a guess of half the exponent; 0 for a negative `x`. 14 ms. |
| `float floor(float x)`, `float ceil(float x)` | The largest whole number not above `x` (`floor(-1.5)` is −2), the smallest not below it. |
| `float sin(float x)`, `float cos(float x)`, `float tan(float x)` | Of an angle in radians. 24 ms, `tan` 49. From 1048576 on a `float` says nothing of an angle any more: as of 0. |
| `float atan(float x)`, `float atan2(float y, float x)` | The angle whose tangent is `x`, −π/2 to π/2; the angle of the point (`x`, `y`), −π to π. 18 to 20 ms. |
| `float exp(float x)` | e to the power of `x`; `inf` above 88.7, 0 below −87.3. 26 ms. |
| `float log(float x)`, `float log10(float x)` | The natural logarithm, and that of base 10. 28 to 30 ms. Of 0 and of what is below it: `-inf`. |
| `float pow(float x, float y)` | `x` to the power of `y`. A whole `y` of −255 to 255 multiplies (`pow(x, 3)`: 7 ms, and any sign of `x`); otherwise `exp(y * log(x))`, 52 ms, 0 for a negative `x`. |
| `M_PI`, `M_E` | π and e. |

**How exact they are**: at 40 points in each of three ranges a function, against the PC's double precision, the result was the nearest `float` or the one beside it (`tan` and `atan2` two beside it, once each). `pow` with a `y` that has a fraction loses more the larger the result is: up to 14 steps of the last bit, so five to six digits. They take the angle, or the number, into a small range and work out a polynomial there (the coefficients of the Cephes library). A program has only what it calls, 0.5K to 1K each beside the `float` arithmetic. A picture or a game that needs many sines makes a table of them once at its start.

`float` itself: six to seven digits, the four operations rounded as IEEE 754 says (the same bits as a PC), no numbers below 1.2e-38 (they become 0), no NaN, a division by 0 gives `inf` ([SDK.md](SDK.md), section 2). A cast from `float` to `int` or `long` cuts off what is behind the point.

### 5.5 setjmp.h

*lcc only.*

```c
struct jmp_buf { unsigned w[4]; };      /* the stack, the frame, the place, the calls between parts */
int setjmp(unsigned *b);
void longjmp(unsigned *b, int value);
```

`setjmp(b.w)` notes where the program is and returns 0. A later `longjmp(b.w, value)`, from any function that the function which called `setjmp` has called, directly or further down, returns from that `setjmp` once more, with `value` (1 to 255; 0 becomes 1). The function that called `setjmp` must not have returned in between. Its variables are in memory, not in registers, so they hold what they held at the `longjmp`. Destructors of the functions that are left do not run. It works across the parts of a program in parts: the calls between parts made since are forgotten. The C# runtime builds `try` and `throw` on it.

```c
struct jmp_buf fail;

void parse(const char *s)
{
    if (!*s)
        longjmp(fail.w, 1);
    /* ... */
}

int main()
{
    if (setjmp(fail.w)) {
        puts("empty input");
        return 1;
    }
    parse("");
    return 0;
}
```

### 5.6 iostream: cout and cin

The header is empty: `cout`, `cin` and `endl` are built into both compilers, and work without it. They are not objects of a library: the compiler turns each `<<` and `>>` into a call of a printing or reading routine.

- `cout << x` prints a `char` as a character, a `char *` as a string, an `int` and a `bool` as signed decimal numbers, an `unsigned` as unsigned, a pointer to anything else in hexadecimal. `lcc` adds `long` and `unsigned long`, `float` (as a PC prints it: six digits that count, no zeros at the end, `1e+06` from a million on, `inf`), and any class with an `operator<<`. `endl` is a newline. What a statement writes goes out at its end.
- `cin >> x` reads **a whole line** for each value: one value per line. Into a `char` array: the line without its newline, at most 79 characters (the array must hold 80). Into an `int`: the line's first 15 characters, through `atoi`. `lcc` adds `long` (`atol`) and `float` (`atof`), from the first 31 characters. What was printed before is written out first, so a prompt shows.

There is no `cerr`, no `hex`, `setw` or other manipulators, no `getline(cin, ...)` and no `string`.

```cpp
#include <iostream>
using namespace std;

int main()
{
    int age;
    char name[80];
    cout << "Name: ";
    cin >> name;
    cout << "Age: ";
    cin >> age;
    cout << name << " is " << age * 12 << " months old" << endl;
    return 0;
}
```

### 5.7 errno.h and fcntl.h

`errno.h` includes `lincpc.h` and declares `extern int errno;`. `fcntl.h` includes `unistd.h`, which has `open` and, through `lincpc.h`, its `O_` flags. Both exist so that sources written for other systems find what they include.

### 5.8 lincpc.h: the kernel's numbers

`tools/mksdk.py` writes it from `src/defs.asm`; `unistd.h` includes it. *lcc only* as a header (for `cc`, copy the numbers you need). [API.md](API.md) says what the system does with each.

| group | names (value) |
|---|---|
| clock | `HZ` (50): ticks of the clock in a second ("jiffies") |
| `open` flags | `O_RDONLY` (1), `O_WRONLY` (2), `O_RDWR` (3), `O_CREAT` (4), `O_TRUNC` (8), `O_APPEND` (16), `O_DIR` (32), `O_EXCL` (64) |
| file kinds (`st_mode`) | `S_IFMT` (0xF000, the mask), `S_IFDIR` (0x4000), `S_IFREG` (0x8000), `S_IFCHR` (0x2000), `S_IFIFO` (0x1000); the low 9 bits are the permissions, as `0644` |
| terminal (`ttymode`) | bit numbers `TL_ICANON` (0, line editing), `TL_ECHO` (1), `TL_ISIG` (2, CTRL+C sends `SIGINT`), `TL_MASK` (3, echo `*`), `TL_NDELAY` (4, a raw `read` returns at once when nothing waits); `COOKED` (7) is the usual mode, bits 0 to 2 |
| signals | `SIGHUP` (1), `SIGINT` (2), `SIGQUIT` (3), `SIGTRAP` (5), `SIGKILL` (9), `SIGTERM` (15), `SIGCONT` (18), `SIGSTOP` (19), `SIGTSTP` (20) |
| errors | `EPERM` (1), `ENOENT` (2), `ESRCH` (3), `EINTR` (4), `EIO` (5), `ENXIO` (6), `E2BIG` (7), `ENOEXEC` (8), `EBADF` (9), `ECHILD` (10), `EAGAIN` (11), `ENOMEM` (12), `EACCES` (13), `EBUSY` (16), `EEXIST` (17), `EXDEV` (18), `ENODEV` (19), `ENOTDIR` (20), `EISDIR` (21), `EINVAL` (22), `ENFILE` (23), `EMFILE` (24), `ENOTTY` (25), `ENOSPC` (28), `ESPIPE` (29), `EROFS` (30), `EPIPE` (32), `ENAMETOOLONG` (36), `ENOSYS` (38), `ENOTEMPTY` (39), `ENETDOWN` (40), `ECONNREFUSED` (41), `ETIMEDOUT` (42), `EHOSTUNREACH` (43), `EPROTO` (44), `EADDRINUSE` (45), `ENOTCONN` (46); `EMAX` (46) is the highest. `strerror_r` gives the text |
| system calls | `NR_EXIT` (0) to `NR_ROMREAD` (62): the numbers for `SYS` in assembler; a C program uses the functions instead |
| `gfx` requests | `GFX_OPEN` (0) … `GFX_MOUSE` (8), the sub-functions of system call 58, and `GFX_BLIT` (104), `GFX_BLITM` (107), `GFX_SAVE` (110), `GFX_FILL` (113), `GFX_COPY` (116), the addresses of the drawing routines in LOW; `gfx.h` wraps them |
| `snd` requests | `SND_PLAY` (0), `SND_STOP` (1), `SND_BUSY` (2), `SND_CLOSE` (3); `snd.h` wraps them |
| `ptrace` requests | `PT_ATTACH` (1), `PT_DETACH` (2), `PT_CONT` (3), `PT_STATUS` (4), `PT_WAIT` (5), `PT_PEEK` (6), `PT_POKE` (7), `PT_GETREGS` (8), `PT_SETREGS` (9) |
| `ioctl` requests | `TIOCGFLAGS` (1, the line flags), `TIOCSFLAGS` (2, set them), `TIOCSPGRP` (3), `TIOCGPGRP` (4), `TIOCGWINSZ` (5, columns and rows), `TIOCSLOGIN` (6, root), `TIOCGTTY` (7, which terminal), `TIOCFLUSH` (8), `TIOCRDOUT` (9), `TIOCSTI` (10, type a character into a remote terminal), `SIOCSTIMEO` (16), `SIOCSWTIMEO` (17, how long a socket's `write` may wait) |
| `sysinfo` | `SI_MEM` (0), `SI_PROC` (1), `SI_TERM` (2), `SI_UNAME` (3), `SI_BANK` (4), `SI_MOUNT` (5), `SI_HW` (6), `SI_LOAD` (7), `SI_STRERR` (8) |
| `wait` | `WNOHANG` (1), `WUNTRACED` (2) |

### 5.9 unistd.h: the system

Declares `errno` and includes `lincpc.h`. Most functions are a system call each, described in [API.md](API.md); this section gives how C calls them and what comes back. Unless it says otherwise, a function returns 0 or a result when it works, and −1 with the reason in `errno` when it fails. All are *both* unless marked *lcc only*.

**Files**

| | |
|---|---|
| `int open(const char *path, int flags, int mode)` | a descriptor, or −1. `flags`: `O_RDONLY`, `O_WRONLY` or `O_RDWR`, with `O_CREAT`, `O_TRUNC`, `O_APPEND`, `O_EXCL`; `mode`: the permissions of a file that `O_CREAT` makes (`0644`) |
| `int close(int fd)` | |
| `int read(int fd, char *buf, int n)` | the bytes read, 0 at the end, −1. A terminal in its usual mode gives a line at a time; a socket gives at most 128 bytes a call |
| `int write(int fd, const char *buf, int n)` | the bytes written, −1 |
| `int lseek(int fd, unsigned position)` | to `position` bytes from the start (there is no `SEEK_CUR` or `SEEK_END`); 0. Files of the RAM file system and of the SD card |
| `int lseekl(int fd, long position)` | the same with a 32-bit position, for files of the SD card over 64K (*lcc only* in practice, since `cc` has no `long`) |
| `int dup2(int oldfd, int newfd)` | `newfd` becomes a copy of `oldfd` |
| `int pipe(int *fd)` | a pipe: `fd[0]` to read, `fd[1]` to write |
| `int sync(void)` | writes the file system out now (on an M4 Board: saves the system to the SD card) |

**Names and directories**

| | |
|---|---|
| `int unlink(const char *path)` | removes a file |
| `int rename(const char *from, const char *to)` | |
| `int mkdir(const char *path, int mode)` | |
| `int rmdir(const char *path)` | an empty directory |
| `int chdir(const char *path)` | |
| `char *getcwd(char *buf, int size)` | the current directory into `buf`; returns `buf`. It never fails and does not look at `size`: give 48 bytes |
| `int chmod(const char *path, int mode)` | |
| `int chown(const char *path, int uid, int gid)` | root only; −1 for `uid` or `gid` leaves that one as it is |
| `int stat(const char *path, struct stat *st)` | fills in `struct stat` (below) |
| `int opendir(const char *path)` | a descriptor for `readdir` (close it with `close`) |
| `int readdir(int fd, char *name)` | the next name into `name` (15 bytes: up to 14 characters and the 0): 1, or 0 at the end, in the file system's order |

```c
struct stat {
    unsigned st_mode;          /* S_IFDIR, S_IFREG ... and the permission bits */
    unsigned st_uid;
    unsigned st_gid;
    unsigned st_size;          /* the size, low 16 bits */
    unsigned st_sizehi;        /* above 64K: only a file of the SD card can be that long */
    unsigned st_time;          /* FAT style: hour << 11 | minute << 5 | second / 2 */
    unsigned st_date;          /* FAT style: (year - 1980) << 9 | month << 5 | day; 0: no date */
    unsigned char st_nlink;
    unsigned char st_fs;       /* the kind of file system it is on */
};
```

```c
int fd = opendir("/home/cpc"), n = 0;
char name[15], path[64];
struct stat st;
while (readdir(fd, name) > 0) {
    strcpy(path, "/home/cpc/");
    strcat(path, name);
    if (stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR)
        n++;
}
close(fd);
printf("%d directories\n", n);
```

**Processes**

| | |
|---|---|
| `int getpid(void)` | this process's number |
| `int getuid(void)` | the user who started it |
| `int geteuid(void)` | whose rights it has: 0 under `su` and `sudo` |
| `int spawn(const char *path, const char *args)` | starts the program `path` with the argument string `args` (words separated by blanks, as its `crt0` will cut them; its `argv[0]` is not part of it) and the same descriptors: its pid |
| `int spawnfd(const char *path, const char *args, const char *fds)` | the same with other descriptors. `fds` is 4 bytes: the descriptors of this process that become 0, 1 and 2 of the program (255: closed), then 1 for a process group of its own, 0 for not, 2 to start it traced and stopped, 3 for both ([SDK.md](SDK.md), section 10) |
| `int exec(const char *path, const char *args)` | this process becomes that program; returns only when it fails (−1) |
| `int wait(int *status)` | waits for a child to end: its pid. `*status` gets its exit status, 128 + the signal when a signal ended it (a pointer of 0 is allowed) |
| `int waitpid(int pid, int flags)` | *lcc only.* Waits for that child: `pid` when it has ended; with `WNOHANG`, 0 while it still runs. No status |
| `int kill(int pid, int sig)` | sends a signal |
| `int signal(int sig, int ignore)` | 1: this process ignores `sig` (`signal(SIGINT, 1)` keeps CTRL+C off it); 0: as usual. A program it starts does not inherit it. There are no handlers |
| `int sleep(int seconds)` | sleeps; up to 1310 seconds (the ticks are a 16-bit number) |
| `int msleep(int milliseconds)` | sleeps, in steps of 20 ms (less than 20 sleeps no ticks) |
| `int vtctl(int operation, int argument)` | the consoles: 0 which one the screen shows, 1 switch to `argument` (0-9), 4 this process lets go of its terminal (what it starts then has none: a service), 6 the first console nobody uses |

```c
int pid = spawn("/bin/ls", "-l /tmp"), status;
if (pid < 0 || wait(&status) < 0)
    return 1;
printf("ls ended with %d\n", status);
```

**Terminals**

| | |
|---|---|
| `int isatty(int fd)` | 1 when `fd` is a terminal, else 0 (`errno` is not set) |
| `int ttymode(int fd, int flags)` | sets the line flags: `COOKED`, or a sum of `1 << TL_...` bits. `ttymode(0, 16)` (only `TL_NDELAY`) gives a game keys as they are pressed, unechoed, and a `read` that returns 0 at once when none is there |
| `int ioctl(int fd, int request, int arg)` | a `TIOC` or `SIOC` request (5.8): the byte the call answers, or −1. `ioctl(fd, TIOCGTTY, 0)`: the terminal `fd` is, 0-5 for tty1-6, 6-13 for pts/0-7 |
| `int ptyopen(void)` | *lcc only.* A remote terminal of the caller's own: `n` for `/dev/ptsn`, or −1. It has no screen: what programs write to it waits for `ptyread`, and `ioctl(fd, TIOCSTI, c)` on `/dev/ptsn` opened types `c` into it |
| `int ptyread(int fd, char *buf, int n)` | *lcc only.* That output, at most `n` bytes (255): how many, 0 for none |
| `int ptyclose(int n)` | *lcc only.* Hangs it up; what runs on it is hung up |
| `int lang_sys(int op, const void *p, int de, int bc)` | *lcc only.* System call 60, the console's language module, for root and the `lang` command: 0 allocates `bc` pages for it (their address), 1 copies `bc` bytes (128 at most) from `p` to offset `de`, 2 on, 3 off |

**The network** (with an M4 Board; TCP only, and four sockets for the whole system). A socket is a descriptor for `read`, `write` and `close`; `read` waits and returns 0 when the other side has closed. [SDK.md](SDK.md), section 4, explains servers and time limits.

| | |
|---|---|
| `SOCK_STREAM` | 1 |
| `int socket(int type)` | a descriptor; −1 with `ENETDOWN` when there is no network, `EPROTO` for any type but `SOCK_STREAM` |
| `int connect(int fd, const char *address, int port)` | `address`: 4 bytes, a.b.c.d; gives up after 10 seconds |
| `int resolve(const char *name, char *address)` | asks the name server for the 4 bytes of `name` ("a.b.c.d" is not a name: parse it yourself) |
| `int bind(int fd, int port)`, `int listen(int fd)` | a server's socket |
| `int accept(int fd)` | waits for a client. The listening socket becomes the connection, and the same descriptor comes back |
| `int socktimeout(int fd, unsigned ticks)` | how long `connect`, `accept` and `read` may wait on this socket, in 50ths of a second (1: not at all, 0: no limit); then they fail with `ETIMEDOUT` |
| `int sockavail(int fd)` | the bytes that wait to be read. `ioctl(fd, 0, 0)` is the socket's state: 0 open, 3 closed by the other side |

**What the system is**

| | |
|---|---|
| `int sysinfo(int what, int which, char *buf)` | copies one of the kernel's answers into `buf` (64 bytes are enough); numbers of two bytes are low byte first. `SI_UNAME`: four texts, each ended by 0: system, release, version, machine. `SI_MEM`: +0 K of RAM (2 bytes), +2 pages of 256 bytes for files (2), +4 free ones (2), +6 RAM banks, +7 free pages of process memory (of 127 with more than 5 banks, else of 64), +8 processes. `SI_HW`: +0 M4 Board, +1 SYMBiFACE II, +2 mouse, +3 clock, +4 boot device. `SI_TERM` (terminal `which`): +1 columns, +2 rows, +28 the desktop (1-4) of a window, 0 on a console, 128 or more for a login over the network. `SI_PROC`: process slot `which` (0-23), as `ps` shows it. `SI_STRERR`: the text of error `which` |
| `int netinfo(char *buf)` | 52 bytes: +0 bit 0 an M4 Board, bit 1 the network is up; +1 address (4), +5 netmask (4), +9 gateway (4), +13 name server (4), +17 MAC address (6), +35 host name |
| `unsigned uptime(int *seconds)` | minutes since the system started (the low 16 bits: 45 days); `*seconds` gets the seconds beyond them (the pointer must not be 0) |
| `long jiffies(void)` | 50ths of a second since the system started. A program of `cc` gets the low 16 bits |
| `int gettime(struct lc_time *t)` | the date and time |

```c
struct lc_time {
    int year;
    char month, day, hour, minute, second;
    char source;               /* 0 not set, 1 the SYMBiFACE II's clock, 2 set by hand */
};
```

**Memory and debugging**

| | |
|---|---|
| `unsigned stackroom(void)` | the bytes the stack may still grow before it reaches the heap (or the data of a program in parts) |
| `void stackguard(void)` | from now on every compiled function checks, as it starts, that its variables leave at least 96 bytes above the heap; one that finds no room ends the program with `Stack overflow.` and the trace of `stacktrace`, exit status 1. 60 T-states a call. A program of `cc` does this always. `lcc.py --lib-define LX_NOTRACE` leaves the trace out, 0.6K (cpk, which has to fit its ROMs) |
| `void stacktrace(void)` | writes `   at 0:01a3 0:0057 ...` to the error output: where it was called (part:offset), and the callers back to `main`, at most 16. `where` (or `tools/where.py` on the PC) turns them into lines of the source with the map ([SDK.md](SDK.md), section 9). The program goes on |
| `void setbrk(char *p)` | the heap ends at `p` from now on, for `malloc`, `stackroom` and `stackguard` |
| `int ptrace(int request, int pid, unsigned addr, int data)` | *lcc only.* What a debugger needs: the `PT_` requests ([SDK.md](SDK.md), section 10) |

```c
struct regs {                  /* PT_GETREGS and PT_SETREGS (SP and the bank are only read) */
    unsigned af, bc, de, hl, ix, iy, af2, bc2, de2, hl2, pc, sp;
    unsigned char bank;        /* the bank in the window */
    unsigned char unused;
};
```

### 5.10 gfx.h: the whole screen

*lcc only.* A program in the foreground of the console on the screen takes the whole screen in Mode 0, 1 or 2, draws, reads the keyboard matrix, and gives the screen back. [GAMES.md](GAMES.md) explains it all, with a game's loop; this is the list.

| | |
|---|---|
| `int gfx_open(int mode)` | takes the screen, blank, in that mode, with the firmware's colours. 0, or −1: `ENOTTY` (not in the foreground of the console on the screen), `EBUSY` (another program has it), `EINVAL`. It also forgets the key presses that came before |
| `int gfx_close(void)` | gives it back; the console's text shows again. Also done by the program's end, however it ends, and by `exec` |
| `int gfx_inks(const char *pens)` | 17 colours 0-26 (`GFX_BLACK` …): pens 0-15, then the border |
| `int gfx_wait(void)` | sleeps until the next frame (a 50th of a second); while the user is on another console, until he comes back. 1: the screen was lost and is back, blank: draw it all again; 0 otherwise |
| `int gfx_state(void)` | 0 the picture is shown, 1 the user is on another console, 2 the screen is not this program's |
| `int gfx_keys(char *matrix)` | 10 bytes: a bit for each key that is down now (`gfx_key` reads one) |
| `int gfx_press(char *keys)` | 10 bytes in the same order: a bit for each key that went down since the last call, however short the press |
| `int gfx_mouse(int *m)` | the SYMBiFACE II's mouse since the last call: `m[0]` counts across (+ right), `m[1]` up, `m[2]` the buttons now (1 left, 2 right) and in its high byte each button that was down since the last call |
| `int gfx_scroll(int offset)` | where the picture starts, 0-2047, even: hardware scrolling (GAMES.md, section 6) |
| `void gfx_blit(int at, const char *src, int w, int h)` | `w` bytes by `h` lines from memory to the screen |
| `void gfx_blitm(int at, const char *src, int w, int h)` | the same through a mask: `src` is pairs of bytes, the mask (1: the screen's bit stays) and the picture |
| `void gfx_save(int at, char *to, int w, int h)` | the screen to memory |
| `void gfx_fill(int at, int byte, int w, int h)` | a rectangle of one byte |
| `void gfx_copy(int at, int from, int w, int h)` | screen to screen |
| `int gfx_at(int x, int y)` | the offset of byte `x` (0-79) of line `y` (0-199): `((y & 7) << 11) + (y >> 3) * 80 + x` |
| `int gfx_key(const char *matrix, int key)` | 1 when `key` (`KEY_...`) is down in what `gfx_keys` or `gfx_press` gave |
| `int gfx_bit(int mode, int n, int pen)` | the bits of pixel `n` (0 the leftmost) of a byte in that pen |
| `int gfx_pen(int mode, int pen)` | a byte all of whose pixels are that pen (for `gfx_fill`) |
| `void gfx_plot(int mode, int x, int y, int pen)` | one pixel, `x` in pixels: reads the byte, changes it, writes it back. Slow |
| `void gfx_text(int mode, int at, const char *s, int pen, int paper)` | text in the system's 8×8 font: a character is 4 bytes wide in Mode 0, 2 in Mode 1, 1 in Mode 2. Characters above 127 print as `?` |

For a program of root's that does **not** hold the screen, `unistd.h` has `int gfx_sys(int op, const void *p, int de, int c)`: `GFX_LOOK` to `GFX_PUSH`, to look at whatever is shown and to put in keys and the mouse ([API.md](API.md), section 10). `mcpd` ([MCP.md](MCP.md)) is what uses it, and what `png_line` and its kin in `sdk/lib/libx.asm` were written for (`png_flush`, `png_put`, `png_sums`, `png_adler`, `crc32`, `base64`): `sdk/mcp/shot.cpp` shows how they make a PNG of a CPC's screen a line at a time.

The functions that return `int` return −1 with `errno` when the system refuses. The drawing routines (`gfx_blit` to `gfx_copy`) are not system calls: they jump into LOW through a table and take well under a millisecond for a sprite of 4 bytes by 8 lines. They draw nothing while the screen is not this program's or not shown. A line is at most 80 bytes wide.

The colours, in the firmware's order 0 to 26: `GFX_BLACK`, `GFX_BLUE`, `GFX_BRIGHT_BLUE`, `GFX_RED`, `GFX_MAGENTA`, `GFX_MAUVE`, `GFX_BRIGHT_RED`, `GFX_PURPLE`, `GFX_BRIGHT_MAGENTA`, `GFX_GREEN`, `GFX_CYAN`, `GFX_SKY_BLUE`, `GFX_YELLOW`, `GFX_WHITE`, `GFX_PASTEL_BLUE`, `GFX_ORANGE`, `GFX_PINK`, `GFX_PASTEL_MAGENTA`, `GFX_BRIGHT_GREEN`, `GFX_SEA_GREEN`, `GFX_BRIGHT_CYAN`, `GFX_LIME`, `GFX_PASTEL_GREEN`, `GFX_PASTEL_CYAN`, `GFX_BRIGHT_YELLOW`, `GFX_PASTEL_YELLOW`, `GFX_BRIGHT_WHITE`.

The keys, the CPC's numbers (line × 8 + bit of the matrix): `KEY_UP` 0, `KEY_RIGHT` 1, `KEY_DOWN` 2, `KEY_ENTER` 6 (the small one), `KEY_LEFT` 8, `KEY_COPY` 9, `KEY_CLR` 16, `KEY_RETURN` 18, `KEY_SHIFT` 21, `KEY_CTRL` 23, `KEY_P` 27, `KEY_0` 32, `KEY_9` 33, `KEY_O` 34, `KEY_I` 35, `KEY_L` 36, `KEY_K` 37, `KEY_M` 38, `KEY_8` 40, `KEY_7` 41, `KEY_U` 42, `KEY_Y` 43, `KEY_H` 44, `KEY_J` 45, `KEY_N` 46, `KEY_SPACE` 47, `KEY_6` 48, `KEY_5` 49, `KEY_R` 50, `KEY_T` 51, `KEY_G` 52, `KEY_F` 53, `KEY_B` 54, `KEY_V` 55, `KEY_4` 56, `KEY_3` 57, `KEY_E` 58, `KEY_W` 59, `KEY_S` 60, `KEY_D` 61, `KEY_C` 62, `KEY_X` 63, `KEY_1` 64, `KEY_2` 65, `KEY_ESC` 66, `KEY_Q` 67, `KEY_TAB` 68, `KEY_A` 69, `KEY_CAPS` 70, `KEY_Z` 71, `KEY_JOY_UP` 72, `KEY_JOY_DOWN` 73, `KEY_JOY_LEFT` 74, `KEY_JOY_RIGHT` 75, `KEY_FIRE2` 76, `KEY_FIRE1` 77, `KEY_DEL` 79.

```cpp
#include <gfx.h>

char pens[17] = {GFX_BLACK, GFX_BRIGHT_YELLOW, GFX_BRIGHT_CYAN, GFX_BRIGHT_RED,
                 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, GFX_BLACK};
char keys[10];

int main()
{
    int x = 38;
    if (gfx_open(1) < 0)
        return 1;
    gfx_inks(pens);
    for (;;) {
        if (gfx_wait())                                         /* the screen came back */
            gfx_text(1, gfx_at(0, 0), "ESC ends", 3, 0);
        gfx_keys(keys);
        if (gfx_key(keys, KEY_ESC))
            break;
        gfx_fill(gfx_at(x, 100), 0, 2, 8);                      /* where it was */
        if (gfx_key(keys, KEY_LEFT) && x > 0) x--;
        if (gfx_key(keys, KEY_RIGHT) && x < 78) x++;
        gfx_fill(gfx_at(x, 100), gfx_pen(1, 2), 2, 8);          /* a block of pen 2 */
    }
    gfx_close();
    return 0;
}
```

### 5.11 snd.h: sound

*lcc only.* Notes queued on the AY chip's three channels (A, B, C = 0, 1, 2), played in the background 50 steps a second. [GAMES.md](GAMES.md), section 5.

A note is 6 bytes: the tone's period (2 bytes; 0 no tone), the noise's period (1-31; 0 no noise), the volume (0-15, low 4 bits) with the fade in the high 4 bits (0 the volume stays; n one step quieter every n frames), the frames it lasts (1-255), and a slide added to the period every frame (−128 to 127).

| | |
|---|---|
| `int snd_play(int channel, const char *notes, int count)` | queues `count` notes on the channel: how many went in (a queue holds 8); −1: `EBUSY` (another program has the sound), `EINVAL`. The first call makes the sound this program's |
| `int snd_stop(int channels)` | the channels of the bits (1 A, 2 B, 4 C; 7 all) drop their notes and are silent |
| `int snd_busy(int channel)` | the notes the channel still has, the one playing counted |
| `int snd_close(void)` | silence; the sound is free for other programs (also at the program's end) |
| `int snd_scale[12]` | the periods of C0 to B0 |
| `int snd_pitch(int octave, int semitone)` | a note's period: octave 0-8 (4 is middle C), semitone 0 (C) to 11 (B) |
| `int snd_period(int hz)` | the period of a tone of `hz` Hz (16 to 62500): 62500 / hz |
| `void snd_note(char *note, int period, int noise, int volume, int fade, int frames, int slide)` | fills the 6 bytes of a note |
| `int snd_tone(int channel, int period, int frames, int volume)` | queues one tone |
| `int snd_noise(int channel, int noise, int frames, int volume)` | queues a noise that fades over its frames: a bang, a crash |

```cpp
#include <snd.h>

char tune[2 * 6];
snd_note(tune, snd_pitch(4, 0), 0, 12, 0, 10, 0);        /* C4, 10 frames */
snd_note(tune + 6, snd_pitch(4, 7), 0, 12, 2, 25, 0);    /* G4, fading */
snd_play(0, tune, 2);
while (snd_busy(0) > 0)
    msleep(20);
snd_close();
```

**`music.h`: songs** (*lcc only*). A song made with the desktop's Music (or by `tools/mkmus.py` from a text), played over `snd.h` while the program goes on. File, For C++ in Music writes it as a header, `const char NAME[] = {...}`; a file `.mus` read into memory is the same bytes. The header's comment describes them.

| | |
|---|---|
| `int mus_open(const char *song)` | the song to play: 0, or −1 when these bytes are none |
| `void mus_start(int pos, int row)` | plays it from that position and row; `mus_start(0, 0)` from its beginning |
| `int mus_poll(void)` | sends the notes that are due soon (a second ahead) to the system: 1 while it plays, 0 when it has ended. A game calls it at every picture; it comes back at once when there is nothing to send |
| `int mus_idle(void)` | so many frames until `mus_poll` has something to do, about: for a program that sleeps between |
| `void mus_effect(int ch, const char *notes, int count)` | notes of `snd.h` on a channel, at once; the song goes on under them and is heard there again after them |
| `void mus_note(int ch, int note, int ins, int vol, int frames)` | one note with an instrument of the song: `note` 1 to 96 (C1 to B8), `vol` 0 the instrument's own |
| `int mus_where(void)` | what is heard now: the position * 256 + the row |
| `void mus_stop(void)` | silence |

### 5.12 desk.h: windows on the desktop

*lcc only.* A program's windows on LinCPC's desktop (`startx`). The desktop draws the windows and their controls; the program describes them and gets events. Places and widths are in columns of 4 pixels and in lines; a window's own places start under its title bar. [DESKTOP.md](DESKTOP.md) explains the desktop; `LinCPC.Desktop` is the same for C# ([CSLIB.md](CSLIB.md)).

Everything goes through `desk_sys`, system call 61 (the desktop's kernel module), as messages of up to 64 bytes. The header has two globals, `char desk_msg[64]` (the message being made) and `int desk_nctl[16]` (the controls each window has had, which numbers them).

| | |
|---|---|
| `int desk_sys(int op, const void *p, int de, int bc)` | the system call itself (in the library): what it answers, or −1 |
| `int desk_open(void)` | joins the desktop with a mailbox of one page (4 messages): 0, or −1 when no desktop runs |
| `int desk_join(int pages)` | the same with a mailbox of 1-4 pages; a program that gets many keys (a terminal) wants 2 |
| `void desk_close(void)` | leaves the desktop |
| `int desk_send(int n)` | sends the first `n` bytes of `desk_msg`; when the desktop's mailbox is full it tries again every 20 ms, for a second. 0, or −1 |
| `int desk_text(int at, const char *s)` | copies `s` into `desk_msg` from `at`, cut at byte 61: the length of the message with its 0 |
| `int win_new(const char *title, int x, int y, int w, int h)` | a window, not shown yet: its number (1-15), or −1 |
| `void win_menu(int win, const char *menu)` | a menu on the window's menu bar (4 at most, before `win_show`): its title and items after `\|`, 59 characters in all: `"File\|Open\|Save\|Quit"` |
| `void win_show(int win)`, `void win_close(int win)` | |
| `void win_keys(int win, int ctl)` | what is typed goes to field `ctl`; 0: to the program, as `EV_KEY` |
| `int desk_ctl(int kind, int win, int x, int y, int w, const char *text)` | makes a control of a kind (a letter of the protocol): its number, or −1. The functions below use it |
| `int ctl_label(int win, int x, int y, const char *text)` | a text: the control's number |
| `int ctl_button(int win, int x, int y, int w, const char *text)` | a button `w` columns wide: a click is `EV_CLICK` |
| `int ctl_field(int win, int x, int y, int w, const char *text)` | a line to type in (32 characters); the first of a window gets the keys, a click gives them to another. RETURN is `EV_ENTER` |
| `int ctl_list(int win, int x, int y, int w, int rows)` | lines to choose from (24 at most, 21 characters shown), `rows` seen at once: a choice is `EV_SELECT` |
| `void list_add(int win, int ctl, const char *text)`, `void list_clear(int win, int ctl)` | fill and empty a list |
| `int ctl_grid(int win, int x, int y, int cols, int rows)` | cells of text, up to 80 × 25 (six grids at once on the desktop), 4 × 7 pixels each, that the program writes and the desktop keeps; bit 7 of a character is inverse video. A click is `EV_GRID` |
| `int desk_cell(int kind, int win, int ctl, int row, int col)` | puts the head of a grid message into `desk_msg`: 5, its length |
| `void grid_put(int win, int ctl, int row, int col, const char *text)` | up to 56 characters into a grid from `row`, `col` |
| `void grid_cursor(int win, int ctl, int row, int col)` | the cursor there (`row` −1: none) |
| `void grid_mark(int win, int ctl, int row)` | a row shown chosen (−1: none) |
| `void grid_scroll(int win, int ctl, int n)` | up by `n` rows, blank ones below |
| `void grid_clear(int win, int ctl)` | |
| `int ctl_icon(int win, int x, int y, int icon)` | an icon (`ICON_...`), 2 columns by 7 lines; a click is `EV_CLICK` |
| `char icon_char(int icon)` | the character that shows that icon in a grid (two cells wide: put a space after it) or first in a list line |
| `int ctl_scroll(int win, int x, int y, int h)` | a scroll bar, 2 columns wide, `h` lines (24 or more): its arrows and track give `EV_SCROLL` |
| `void scroll_set(int win, int ctl, int top, int total, int shown)` | `shown` of `total` lines are seen, from line `top`: the thumb's place and size |
| `void ctl_text(int win, int ctl, const char *text)` | a label's or a button's new text |
| `void ctl_place(int win, int ctl, int x, int y, int w, int h)` | (with `DESK_SIZE` defined before `desk.h`; desk 2.23) the control at `x`, `y`, and its size: a grid `w` columns by `h` rows (it is empty then: put its text again), a list `w` wide with `h` rows, a scroll bar `h` lines, a button or a field `w` wide; for a window whose size the user changed (`EV_SIZE`) |
| `void desk_reload(void)` | the desktop reads `~/.deskrc` again |
| `void desk_busy(int on)` | 1: the pointer is an hourglass while the program is at work; 0: done |
| `int desk_event(struct DeskEvent *e, int ticks)` | the next event, waiting up to `ticks` 50ths of a second (−1: for ever): 1; 0 when none came in that time; −1 when the desktop is gone or ends (`EV_QUIT`) |

```c
struct DeskEvent {
    int kind;                  /* EV_... */
    int win, ctl, key, col;
    char text[60];
};
```

| `kind` | meaning |
|---|---|
| `EV_NONE` | nothing |
| `EV_CLICK` | button or icon `ctl` of window `win` clicked |
| `EV_CLOSE` | window `win` is to be closed (the program closes it) |
| `EV_KEY` | keys typed in `win` that no field takes: the first in `key`, all in `text` (a cursor key is ESC [ A, B, C or D) |
| `EV_ENTER` | RETURN in field `ctl`; its text in `text` |
| `EV_SELECT` | line `key` of list `ctl` chosen |
| `EV_MENU` | item `key` of menu `ctl` chosen (0: the first item that `win_menu` gave) |
| `EV_GRID` | a click on grid `ctl` at row `key`, column `col` |
| `EV_SCROLL` | scroll bar `ctl` asks `key`: `SCROLL_UP`, `SCROLL_DOWN`, `SCROLL_PAGEUP`, `SCROLL_PAGEDOWN`; the program moves and says so with `scroll_set` |
| `EV_SIZE` | (with `DESK_SIZE` defined before `desk.h`; desk 2.23) the user gave window `win` another size: `ctl` columns wide, `key` lines under its title and menus. The program lays it out with `ctl_place`; without `DESK_SIZE` it is not told, and the desktop shows what fits |
| `EV_QUIT` | the desktop ends |

The icons: `ICON_UP`, `ICON_DOWN`, `ICON_LEFT`, `ICON_RIGHT`, `ICON_CLOSE`, `ICON_FOLDER`, `ICON_FILE`, `ICON_TERMINAL`, `ICON_NOTEPAD`, `ICON_SETTINGS`, `ICON_TASKS`, `ICON_INFO`, `ICON_HELLO`, `ICON_OK`, `ICON_WARN`, `ICON_DISK`, `ICON_HOME`, `ICON_LEAVE`, `ICON_WINDOW`, `ICON_PLAY`, `ICON_SHEET`, `ICON_DOC`, `ICON_MAIL`, `ICON_WEB`, `ICON_PAINT` (0 to 24; the last with desk 2.33), `ICON_MUSIC`, `ICON_CARDS`, `ICON_MINE`, `ICON_SLIDES`, `ICON_CALENDAR`, `ICON_CHESS`, `ICON_ZIP` (25 to 31; desk 2.34).

With `DESK_RIGHT` defined before `desk.h` (or `DESK_DRAW`) a click of the right button on a grid is `EV_RIGHT`, with `ctl`, `key` and `col` as `EV_GRID` has them (desk 2.34).

`deskdraw.h` (after `desk.h`, with `DESK_DRAW` defined before it; desk 2.33) is for a program that draws a picture in the desktop's memory itself, as Paint does: `canvas_new`, `canvas_view`, `canvas_show`, `canvas_inks`, `canvas_x`, `win_draws` and `win_next`, with the events `EV_STORE` (where the picture is), `EV_UP` (the button let go over it) and `EV_MODE` (its desktop's mode is about to change, or has). [DESKTOP.md](DESKTOP.md) and the header's comments explain them.

```cpp
#include <desk.h>

int main()
{
    if (desk_open() < 0)
        return 1;                               /* no desktop runs */
    int w = win_new("Hello", 20, 30, 40, 60);
    ctl_label(w, 2, 8, "Hello, world");
    int ok = ctl_button(w, 14, 30, 12, "OK");
    win_show(w);
    struct DeskEvent e;
    while (desk_event(&e, -1) > 0)
        if (e.kind == EV_CLOSE || (e.kind == EV_CLICK && e.ctl == ok))
            break;
    desk_close();
    return 0;
}
```

### 5.13 http.h: fetching over HTTP

*lcc only* (it uses `long`). A file over HTTP/1.0 with the M4 Board's sockets; the code is in the header. Plain `http://` only: the M4 has no TLS. A redirect (301, 302, 303, 307, 308) to another `http://` address is followed, three times at most. A connection waits 20 seconds without a byte at most.

| | |
|---|---|
| `struct http` | `fd`, `status`, `long length` (the Content-Length, −1 when the server did not say), `long left` (body bytes still to come, −1 until the server closes), `char location[100]` (where a redirect points), and a buffer of 128 bytes with `n` and `at` |
| `int http_open(struct http *h, const char *url)` | connects, sends `GET`, reads the head: the status of the answer (200, 404 …), or a negative `HTTP_E` number |
| `int http_read(struct http *h, char *buf, int size)` | bytes of the body: how many, 0 at its end, −1 when the connection broke before `length` bytes |
| `void http_close(struct http *h)` | |
| `const char *http_error(int r)` | what an answer of `http_open` means, in words |
| `int http_url(const char *url, char *host, int *port, char *path)` | `http://host[:port]/path` into its parts (`host` 64 bytes, `path` 100): 0, `HTTP_EURL` or `HTTP_ETLS` |
| `int http_one(struct http *h, const char *url)`, `int http_line(struct http *h, char *line, int size)`, `int http_byte(struct http *h)`, `int http_is(const char *line, const char *name)` | the steps of `http_open`: one request, a line of the head, a byte, a header's name (any case) |

| error | |
|---|---|
| `HTTP_EURL` (−2) | not an address of the form `http://host[:port]/path` |
| `HTTP_ETLS` (−3) | `https://` |
| `HTTP_EHOST` (−4) | the host's name is not known (or there is no network) |
| `HTTP_ECONN` (−5) | the host did not take the connection |
| `HTTP_EPROTO` (−6) | what came back is not HTTP, or too many redirects |
| `HTTP_ENET` (−7) | no socket: no M4 Board, or the network is down |

```cpp
#include <stdio.h>
#include <http.h>

int main(int argc, char **argv)
{
    struct http h;
    char buf[128];
    int n, r = http_open(&h, argv[1]);
    if (r != 200) {
        printf("%s\n", http_error(r));
        return 1;
    }
    while ((n = http_read(&h, buf, sizeof buf)) > 0)
        write(1, buf, n);
    http_close(&h);
    return 0;
}
```

## 6. In the library without a header

These routines are in `libc.asm` for programs that declare them themselves. Copy the declaration as it stands here.

| | |
|---|---|
| `int romread(int slot, unsigned addr, void *buf, int n)` | *lcc only.* System call 62: `n` bytes (1-128) of the upper ROM in `slot`, from `addr` (#C000-#FFFF): `n`, or −1. `cpkrom` copies ROMs into files with it (`sdk/examples/cpkrom.cpp`) |
| `void bytes_down(char *p, int n)` | *both.* Every byte of the `n` that is not 0 becomes one less: a game's many timers counted down in one call (`sdk/vrouves2`) |
| `int desk_call(int address, ...)` | *lcc only.* Jumps to a routine at `address` that finds its arguments on the stack after it: how the desktop (`sdk/desk/desk.cpp`) calls the copying routines of its kernel module |
| `void gfx_scene(char *hdr, char *tiles, char *map, char *images, char *list, char *dirty, char *buf)` | *lcc only.* Draws a scene of tiles and sprites: every cell that is marked in `dirty` or that a sprite moved over, a row of cells at a time through `buf` (`cols × w × h` bytes). `hdr`: x and y of the map on the screen (bytes, lines), columns, rows, tile width (bytes) and height (lines), number of sprites, the first row the program covers and how many, 7 bytes unused, then at +16 the 256 masks of a picture byte. `images`: per image its offset (2 bytes, from `images`), width, height, then the pictures (pen 0 is transparent). `list`: 8 bytes a sprite: x, y, image (255 none), and the same as it was last drawn. `LinCPC.Graphics.Scene` is built on it ([GAMES.md](GAMES.md), section 7a) |
| `void gfx_glyphs(int at, char *hdr, char *font, char *text, int n, char *buf, int stride)` | *lcc only.* `n` glyphs of `text` (glyph numbers) in a font of the program's own, onto the screen at `at` by way of `buf`, or with `at` = −1 only into `buf`, a line every `stride` bytes. `hdr`: lines a glyph, bytes a glyph, pixels a byte, a byte unused, then the screen byte for each pattern of pixels. `font`: a byte per row, the leftmost pixel in bit 7. `LinCPC.Graphics.Font` |
| `char *gfx_unrle(char *src, char *end, char *dst, int room)` | *lcc only.* Unpacks one line of a run-length coded picture from `src` (up to `end`) into `dst` (`room` bytes): a byte 1-127 is that many bytes as they are, 129-255 the next byte (n − 128) times, 128 the end of the line, 0 the end of the picture. Returns where the next line starts, 0 at the end of the picture, 1 when the line goes beyond `end` or `room`. `LinCPC.Graphics.Rle` |

`sdk/cs/lib/gfxcs.h` declares the three `gfx_` routines. The routines of the cryptography (`fe_adda` …) are declared by their headers (section 7).

Names that begin with two underscores (`__mul`, `__div`, `__enter`, `__leave`, `__putc`, `__flush`, `__pint`, `__fadd`, `__lmul`, `__cse4` …) are the compilers' helpers: arithmetic, comparisons, frames, the output buffer, the printing routines of `cout` and `printf`, `long` and `float` arithmetic, and the C# runtime's element access. They are not an interface and may change.

## 7. Cryptography: sdk/crypto

*lcc only.* What an SSH server needs, in headers of C++ code: SHA-256, SHA-512, ChaCha20 and Poly1305, AES-128 and GHASH, X25519 and Ed25519. They are not in `sdk/include`: compile with `-I sdk/crypto`, or include them by a path. Three macros, defined before the include, put the hot loops into the library's assembly routines:

| | |
|---|---|
| `SHA_ASM` | a block of SHA-256 is `sha256_blka`, about 13 times faster; of SHA-512 `sha512_blka` |
| `FE_MUL_ASM` | the field's `fe_mul`, `fe_sqr`, `fe_add`, `fe_sub`, `fe_mulx`, `fe_mulw` are `fe_mula`, `fe_sqra`, `fe_adda`, `fe_suba`, `fe_mulxa`, `fe_mulwa`: a product is the sum of multiples of one number (5 pages) instead of 16-bit multiplications |
| `AES_ASM` | a block of AES-128 is `aes128_blka`, `ghash_mul4` is `ghash_mula`, `ghash_mul8` is `ghash_mul8a`, and `aes128_ctr` and `ghash8_blocks` take their blocks one after the other in the library (`aes128_ctra`, `ghash8_blocksa`) |

Everything is bytes in memory: keys, digests and messages are `unsigned char *`, lengths `unsigned` (a message below 64K per call; the hashes count up to 512M in all). A digest buffer must be as long as the digest. `tests/crypto.py` checks each against Python's `cryptography` and times it on the CPC. Costs: an X25519 scalar multiplication is 1287 `fe_mul` (765 of them `fe_mulx`), 1274 `fe_sqr` and 255 short `fe_mul`, about 82 seconds with `FE_MUL_ASM` (147 until plan item 211); a block of AES-GCM as `aes128_ctr` and `ghash8_blocks` seal it 9 ms.

### sha256.h

| | |
|---|---|
| `struct sha256` | `unsigned long h[8]` (the state), `unsigned char buf[64]`, `unsigned n` (bytes in `buf`), `unsigned long len` (bytes so far) |
| `void sha256_init(struct sha256 *s)` | |
| `void sha256_add(struct sha256 *s, unsigned char *p, unsigned n)` | adds `n` bytes; as often as there is more. A whole block at the start of the buffer is taken from where it is |
| `void sha256_done(struct sha256 *s, unsigned char *out)` | the 32 bytes of the digest |
| `void sha256_block(struct sha256 *s, unsigned char *p)` | one block of 64 bytes into the state |
| `unsigned long ror32(unsigned long x, int n)`, `unsigned long sha256_k[64]` | the rotation and the constants (without `SHA_ASM`) |
| `void sha256_blka(unsigned long *h, unsigned char *p, unsigned char *work)`, `unsigned char sha256_work[544]` | with `SHA_ASM`: the library's block, and its work space |

```cpp
#include "sha256.h"
unsigned char d[32];
struct sha256 s;
sha256_init(&s);
sha256_add(&s, (unsigned char *)"abc", 3);
sha256_done(&s, d);              /* ba7816bf ... */
```

### sha512.h

The same for SHA-512. A 64-bit word is two `unsigned long`s, the low one first.

| | |
|---|---|
| `struct sha512` | `unsigned long h[16]` (8 words: low half, high half), `unsigned char buf[128]`, `unsigned n`, `unsigned long len` |
| `void sha512_init(struct sha512 *s)`, `void sha512_add(struct sha512 *s, unsigned char *p, unsigned n)`, `void sha512_done(struct sha512 *s, unsigned char *out)` | as for SHA-256; the digest is 64 bytes |
| `void sha512_block(struct sha512 *s, unsigned char *p)` | one block of 128 bytes |
| `void s512_ror(unsigned long *r, unsigned long *x, int n)`, `void s512_add(unsigned long *r, unsigned long *x)`, `void s512_sig(unsigned long *r, unsigned long *x, int a, int b, int c)`, `unsigned long sha512_k[160]` | 64-bit rotation, addition and the sigma functions out of 32-bit halves, and the constants (without `SHA_ASM`) |
| `void sha512_blka(unsigned long *h, unsigned char *p, unsigned char *work)`, `unsigned char sha512_work[1344]` | with `SHA_ASM` |

### chacha.h

ChaCha20 with the 64-bit nonce and counter of the original design (as OpenSSH's `chacha20-poly1305@openssh.com` uses it), and Poly1305.

| | |
|---|---|
| `void chacha_block(unsigned char *out, unsigned char *key, unsigned char *nonce, unsigned long counter)` | 64 bytes of key stream: `key` 32 bytes, `nonce` 8, the block counter (its high 32 bits are 0) |
| `void poly1305(unsigned char *out, unsigned char *m, unsigned n, unsigned char *k)` | the 16-byte tag of `n` bytes at `m` with the 32-byte one-time key `k` (17 limbs of 8 bits, as TweetNaCl) |
| `unsigned long rol32(unsigned long x, int n)`, `unsigned long chacha_le32(unsigned char *p)`, `void chacha_qr(unsigned long *x, int a, int b, int c, int d)`, `void poly1305_add(unsigned long *h, unsigned long *c)` | the steps: a rotation, a little-endian word, a quarter round, an addition of limbs |

### aes.h

AES-128 and GHASH, the parts of AES-GCM (`aes128-gcm@openssh.com`).

| | |
|---|---|
| `void aes128_key(unsigned char *rk, unsigned char *key)` | 176 bytes of round keys from a 16-byte key (makes the S-box the first time) |
| `void aes128_block(unsigned char *rk, unsigned char *in, unsigned char *out)` | encrypts one block of 16 bytes |
| `void ghash_mul(unsigned char *x, unsigned char *h)` | `x = x · h` in GCM's GF(2^128), bit by bit |
| `void ghash_table(unsigned char *tab, unsigned char *h)`, `void ghash_mul4(unsigned char *x, unsigned char *tab)` | a table of 304 bytes for `h`, once a key, and the product by it 4 bits at a time (Shoup) |
| `void ghash_table8(unsigned char *tab, unsigned char *h)`, `void ghash_mul8(unsigned char *x, unsigned char *tab)` | a table of 4640 bytes that starts on a page boundary (an address with 0 as its low byte), 8 bits at a time: three times as fast again |
| `void aes128_ctr(unsigned char *rk, unsigned char *cb, unsigned char *p, int n)` | `p ^=` the key stream of the counter block `cb`, `n` bytes in whole blocks; the last 4 bytes of `cb` count up, big endian (GCM's counter) |
| `void ghash8_blocks(unsigned char *x, unsigned char *c, int n, unsigned char *tab)` | for each block of `c` (`n` bytes, whole blocks): `x ^=` it, `x = x · h` by the table of `ghash_table8` |
| `void aes_init()`, `unsigned char aes_xt(unsigned char x)`, `void ghash_half(unsigned char *r, unsigned char *v)`, `unsigned ghash_last4[16]` | the S-box, x · 2 in GF(2^8), a shift right in GF(2^128), the reduction words of the 4-bit table |
| `aes_sbox` | the S-box: an array of 256 bytes, or with `AES_ASM` a pointer to it in `aes_tabs` (767 bytes: the S-box on a page boundary and x · 2 in the next page) |
| `aes128_blka`, `aes128_ctra`, `ghash_mula`, `ghash_mul8a`, `ghash8_blocksa` | with `AES_ASM`: the library's routines, `(rk, in, out, tab)`, `(rk, cb, p, n, tab)`, `(x, tab)`, `(x, tab)`, `(x, c, n, tab)` |

### x25519.h

Curve25519 Diffie-Hellman (RFC 7748). A number of the field (mod p = 2^255 − 19) is `fe`, 16 limbs of 16 bits, little endian, kept below 2^256 and not fully reduced until `fe_pack`.

| | |
|---|---|
| `void x25519(unsigned char *out, unsigned char *scalar, unsigned char *point)` | `out = scalar · point`, all 32 bytes, little endian. `x25519(shared, my_secret, their_public)`; `x25519(my_public, my_secret, x25519_base)` |
| `unsigned char x25519_base[32]` | the base point, 9 |
| `typedef unsigned fe[16]`, `fe x25519_a24` | the field's numbers; 121665 |
| `void fe_init()` | finds the pages of `FE_MUL_ASM` once (nothing without it) |
| `void fe_copy(unsigned *r, unsigned *a)`, `void fe_set(unsigned *r, unsigned v)` | |
| `void fe_add(unsigned *r, unsigned *a, unsigned *b)`, `void fe_sub(unsigned *r, unsigned *a, unsigned *b)` | mod p |
| `void fe_mul(unsigned *r, unsigned *a, unsigned *b)`, `void fe_sqr(unsigned *r, unsigned *a)` | mod p; with `FE_MUL_ASM` put a short number first (it skips its zero bytes) |
| `void fe_mulx(unsigned *r, unsigned *a)` | `r = a · b` mod p with the `b` of the product before (of a square: its `a`): with `FE_MUL_ASM` its multiples are still there, a fifth less work |
| `void fe_mulw(unsigned char *r, unsigned char *a, unsigned char *b)` | the whole product of two numbers of 32 bytes: 64 bytes at `r` (apart from `a` and `b`), not mod p; for numbers mod L |
| `void fe_sqn(unsigned *r, unsigned *a, int n)` | `a` to the power 2^n |
| `void fe_inv(unsigned *r, unsigned *a)` | 1 / `a` |
| `void fe_pack(unsigned char *out, unsigned *a)`, `void fe_unpack(unsigned *r, unsigned char *in)` | fully reduced, as 32 bytes, and back |
| `void fe_cswap(unsigned *a, unsigned *b, int bit)` | swaps when `bit` is 1, with the same work either way |
| `fe_adda`, `fe_suba`, `fe_mula`, `fe_sqra`, `fe_mulxa`, `fe_mulwa`, `unsigned char fe_qtab[1535]`, `unsigned char fe_qpage` | with `FE_MUL_ASM`: the library's routines, their 5 pages (15 multiples, the sum) and the page they start on |

### ed25519.h

Ed25519 signatures (RFC 8032), for an SSH host key. Includes `x25519.h` and `sha512.h`. The scalar multiplication is not of constant time: it is meant for the public key, once, and for nonces prepared while nobody can watch.

| | |
|---|---|
| `void ed25519_key(unsigned char *a, unsigned char *prefix, unsigned char *pub, unsigned char *seed)` | from the 32-byte secret `seed`: the scalar `a`, the `prefix` for RFC 8032's nonces, the public key `pub` (32 bytes each) |
| `void ed25519_sign(unsigned char *sig, unsigned char *m, unsigned n, unsigned char *a, unsigned char *prefix, unsigned char *pub)` | the 64-byte signature of `n` bytes at `m`, as RFC 8032 makes it |
| `void ed25519_nonce(unsigned char *r, unsigned char *R, unsigned char *rnd)` | prepares a nonce from 64 random bytes: `r` = `rnd` mod L, `R` = r·B packed. Minutes of work, done ahead |
| `void ed25519_finish(unsigned char *sig, unsigned char *R, unsigned char *r, unsigned char *m, unsigned n, unsigned char *a, unsigned char *pub)` | the signature with a prepared nonce: two SHA-512s and a product mod L. As good as RFC 8032's when `r` is secret and used once |
| `struct ge`, `void ge_add(struct ge *r, struct ge *p, struct ge *q)`, `void ge_dbl(struct ge *r, struct ge *p)`, `void ge_base_mul(struct ge *r, unsigned char *s)`, `void ge_pack(unsigned char *out, struct ge *p)` | points in extended coordinates (`fe x, y, z, t`): addition, doubling, `s`·B, the 32-byte form |
| `void sc_reduce(unsigned char *r, unsigned char *h)`, `int sc_addsub(unsigned char *r, unsigned char *x, int nx, unsigned char *k, unsigned char *p, int n)` | scalars: `r = h` mod L, `h` 64 bytes (three products of `fe_mulw`: 0.13 s); `r = x + k − p` over `n` bytes, 0 when below 0 |
| `void ed_hash(unsigned char *out, unsigned char *a, unsigned char *b, unsigned char *m, unsigned n)` | SHA-512 of `a` and `b` (32 bytes each, or 0 for none) and `m` |
| `fe ed_d2`, `fe ed_bx`, `fe ed_by`, `ed_lb`, `ed_c`, `ed_c16`, `ed_k1`, `ed_k2` | 2d, the base point; L, c = L − 2^252, 16c, 2^133 L, 2^8 L as bytes |

## 8. Index

Every function, by name: the header that declares it and which compiler has it. *lcc* means `tools/lcc.py` only; *both* means `cc` too.

| function | header | | function | header | |
|---|---|---|---|---|---|
| `abs` | stdlib.h | both | `getline` | stdio.h | both |
| `accept` | unistd.h | both | `getpid` | unistd.h | both |
| `aes128_*`, `aes_*`, `ghash_*` | aes.h | lcc | `gettime` | unistd.h | both |
| `atof` | stdlib.h | lcc | `getuid` | unistd.h | both |
| `atoi` | stdlib.h | both | `http_*` | http.h | lcc |
| `atol` | stdlib.h | lcc | `ioctl` | unistd.h | both |
| `bind` | unistd.h | both | `isatty` | unistd.h | both |
| `bytes_down` | (none) | both | `itoa` | stdlib.h | both |
| `canvas_*` | deskdraw.h | lcc | | | |
| `chacha_*`, `poly1305*`, `rol32` | chacha.h | lcc | `jiffies` | unistd.h | both (cc: 16 bits) |
| `chdir` | unistd.h | both | `kill` | unistd.h | both |
| `chmod` | unistd.h | both | `labs` | stdlib.h | lcc |
| `chown` | unistd.h | both | `lang_sys` | unistd.h | lcc |
| `close` | unistd.h | both | `list_add`, `list_clear` | desk.h | lcc |
| `connect` | unistd.h | both | `listen` | unistd.h | both |
| `ctl_*` | desk.h | lcc | `longjmp` | setjmp.h | lcc |
| `desk_*` | desk.h | lcc | `lseek` | unistd.h | both |
| `desk_call` | (none) | lcc | `lseekl` | unistd.h | lcc (needs `long`) |
| `div64` | stdlib.h | lcc | `malloc` | stdlib.h | both |
| `dup2` | unistd.h | both | `memchr` | string.h | both |
| `ed25519_*`, `ge_*`, `sc_*`, `ed_hash` | ed25519.h | lcc | `memcmp` | string.h | both |
| `exec` | unistd.h | both | `memcpy` | string.h | both |
| `exit` | stdlib.h | both | `memmove` | string.h | both |
| `fabs` | math.h | lcc | `memset` | string.h | both |
| `fe_*`, `x25519` | x25519.h | lcc | `mkdir` | unistd.h | both |
| `floor` | math.h | lcc | `msleep` | unistd.h | both |
| | | | `mus_*` | music.h | lcc |
| `free` | stdlib.h | both | `netinfo` | unistd.h | both |
| `geteuid` | unistd.h | both | `open` | unistd.h | both |
| `getchar` | stdio.h | both | `opendir` | unistd.h | both |
| `getcwd` | unistd.h | both | `pipe` | unistd.h | both |
| `gfx_*` (screen, keys, mouse, drawing) | gfx.h | lcc | `printf` | stdio.h | both (cc: the library's formats) |
| `gfx_scene`, `gfx_glyphs`, `gfx_unrle` | (none) | lcc | `ptrace` | unistd.h | lcc |
| `grid_*` | desk.h | lcc | `ptyopen`, `ptyread`, `ptyclose` | unistd.h | lcc |
| `icon_char` | desk.h | lcc | `putchar` | stdio.h | both |
| `puts` | stdio.h | both | `strcat` | string.h | both |
| `rand` | stdlib.h | both | `strchr` | string.h | both |
| `read` | unistd.h | both | `strcmp` | string.h | both |
| `readdir` | unistd.h | both | `strcpy` | string.h | both |
| `rename` | unistd.h | both | `strerror_r` | string.h | both |
| `resolve` | unistd.h | both | `strlen` | string.h | both |
| `rmdir` | unistd.h | both | `sync` | unistd.h | both |
| `romread` | (none) | lcc | `sysinfo` | unistd.h | both |
| `scroll_set` | desk.h | lcc | `ttymode` | unistd.h | both |
| `setbrk` | unistd.h | both | `unlink` | unistd.h | both |
| `setjmp` | setjmp.h | lcc | `uptime` | unistd.h | both |
| `sha256_*`, `ror32` | sha256.h | lcc | `vtctl` | unistd.h | both |
| `sha512_*`, `s512_*` | sha512.h | lcc | `wait` | unistd.h | both |
| `signal` | unistd.h | both | `waitpid` | unistd.h | lcc |
| `sleep` | unistd.h | both | `win_*` | desk.h (`win_draws`, `win_next`: deskdraw.h) | lcc |
| `snd_*` | snd.h | lcc | `write` | unistd.h | both |
| `sockavail`, `socket`, `socktimeout` | unistd.h | both | `srand` | stdlib.h | both |
| `spawn`, `spawnfd` | unistd.h | both | `sqrt` | math.h | lcc |
| `stackguard`, `stackroom`, `stacktrace` | unistd.h | both | `stat` | unistd.h | both |
