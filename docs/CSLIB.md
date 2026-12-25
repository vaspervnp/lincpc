# The C# library: a reference

What a C# program for LinCPC can call: every namespace, type and member, with its signature and with what differs from .NET. [CSHARP.md](CSHARP.md) is the guide to `lcs`, the C# compiler on the PC (the language, the cost in bytes and milliseconds, projects, the tests), [CSC.md](CSC.md) the guide to `csc`, the smaller compiler that runs in LinCPC; this page is the list both of them leave short. [LANGUAGES.md](LANGUAGES.md) puts C# beside the other languages of the system, [API.md](API.md) lists the system calls and [LIBC.md](LIBC.md) the C and C++ library that `static extern` reaches (section 12).

Sections 1 to 11 are the library of `lcs`. Section 13 is the library of `csc`, which is much smaller.

## 0. How to read this page

**Where things come from.** The library of `lcs` has three sources, and a program sees no seam between them:

| | |
|---|---|
| built into the compiler | `string`, the numbers, `char`, `object`, `Console.Write`/`WriteLine`/`ReadLine`, `Math`, `MathF`, `BitConverter`, `GC`, `Environment.Exit`/`NewLine`/`GetCommandLineArgs`, `List<T>`'s core, `StringBuilder`, `Task`, `Thread.Sleep`, `Nullable<T>` (`tools/cs/lib.py`, `tools/cs/more.py`, with the routines of `sdk/cs/csrt.cpp`, `csnum.cpp` and `csdec.cpp`) |
| the prelude | everything else of `System`, `System.Collections.Generic`, `System.Linq`, `System.IO`, `System.Text`, `System.Diagnostics`, `System.Threading`: C# in `sdk/cs/prelude.cs`, read with every program |
| the libraries | `System.Net`, `System.Net.Sockets`, `System.Net.Http`, `LinCPC`, `LinCPC.Graphics`, `LinCPC.Audio`, `LinCPC.Desktop`: C# in `sdk/cs/lib`, brought in by a `using` line (section 14) |

Of all three, a program carries only what it uses: the classes it names, and of those the methods it calls. A member that is not listed here is not there; `lcs` refuses it with "is not there (or not yet)", "has no method ...", or names the overloads it does have:

```
t.cs(1): error: Path.Combine does not take (string, string, string, string); it takes (string, string); (string, string, string)
```

**Names that begin with `cs_`** (`cs_C`, `cs_Box<T>`, `cs_handle()`, `cs_bytes()` ...) are public because the library's own classes call each other through them. They are not part of the interface: a program does not call them, and they may change.

**Signatures** are written as C# declares them. `IEnumerable<T>` as a parameter takes anything a `foreach` goes through: an array, a `List<T>`, a `string` (its `char`s), a `HashSet<T>`, `Stack<T>`, `Queue<T>`, a `Dictionary<K, V>` (its `KeyValuePair<K, V>`s), what LINQ gives, and a class of one's own with `GetEnumerator()`. `ICollection<T>`, `IList<T>`, `IReadOnlyList<T>` and `IReadOnlyCollection<T>` are other names for the same thing. As the type of a value, `IEnumerable<T>` is a `List<T>` (section 6).

**Differs** marks what is not as in .NET. Some things differ everywhere and are not repeated at each member:

- `char` is 8 bits, a character of the CPC; a string is bytes and cannot hold a 0.
- `int` and `uint` are 32 bits as in .NET; an enum is 16 bits.
- One thread. `async` methods run to their end when called; `await` takes the result.
- The clock ticks every 20 ms: every time and every time limit goes in such steps.
- The culture is .NET's invariant culture: `.` before decimals, no thousands in `ToString()`, strings ordered as the invariant culture orders ASCII.

## 1. Namespaces

Every file sees these without a `using` line, as `dotnet run file.cs` does (a project with `<ImplicitUsings>` off sees none of them):

| namespace | types |
|---|---|
| `System` | `object`, `string`, `char`, `bool`, the numbers, `Math`, `MathF`, `BitConverter`, `Console`, `ConsoleKeyInfo`, `ConsoleKey`, `ConsoleModifiers`, `ConsoleColor`, `Environment`, `GC`, `Array`, `Random`, `DateTime`, `TimeSpan`, `Uri`, `UriKind`, `StringComparison`, `Action<...>`, `Func<...>`, `Predicate<T>`, `Comparison<T>`, `Converter<TIn, TOut>`, `IDisposable`, `IComparable<T>`, `IEquatable<T>`, `ValueTuple<...>`, `Exception` and its children (section 3) |
| `System.Collections.Generic` | `List<T>`, `Dictionary<K, V>`, `KeyValuePair<K, V>`, `HashSet<T>`, `Stack<T>`, `Queue<T>`, `IEnumerable<T>` (and its other names), `KeyNotFoundException` |
| `System.Linq` | `Enumerable` (the extension methods), `OrderedEnumerable<T>`, `Grouping<K, T>` |
| `System.IO` | `File`, `FileInfo`, `Directory`, `Path`, `Stream`, `FileStream`, `TextWriter`, `StreamWriter`, `StreamReader`, `FileMode`, `FileAccess`, `FileShare`, `SeekOrigin`, `IOException` and its children |
| `System.Threading` | `Thread`, `Timeout`, `CancellationTokenSource`, `CancellationToken` |
| `System.Threading.Tasks` | `Task`, `Task<T>`, `ValueTask`, `ValueTask<T>`, `TaskCanceledException` |
| `System.Net.Http` | `HttpClient` and its classes: a library, fetched when a file names one of them (section 15) |

These want their `using` line, as on the PC:

| namespace | types |
|---|---|
| `System.Text` | `StringBuilder`, `Encoding` |
| `System.Diagnostics` | `Stopwatch`, `Process` |
| `System.Runtime.InteropServices` | `DllImport` (section 12) |
| `System.Net.Http.Headers` | the classes of headers (section 15) |
| `System.Net`, `System.Net.Sockets` | libraries (section 15) |
| `LinCPC`, `LinCPC.Graphics`, `LinCPC.Audio`, `LinCPC.Desktop` | libraries (sections 16 to 19) |

Without it, `lcs` says which line is missing:

```
prog.cs(3): error: Stopwatch is in the namespace System.Diagnostics: write "using System.Diagnostics;" at the top of the file, or System.Diagnostics.Stopwatch
```

A name in full works anywhere without a `using`: `System.Text.StringBuilder`, `System.IO.File.Exists(path)`. Not there at all: `System.Globalization`, `System.Reflection`, `System.Collections` without `.Generic` (the non-generic collections), `System.Buffers`, `System.Numerics`.

## 2. `System`: the types of the language

### `object`

| member | |
|---|---|
| `string ToString()` | a class's own `override`, else its name in full (`Shop.Item`); a record's and a struct's as .NET writes them |
| `bool Equals(object o)` | a class's own `override`, else the same object; a struct and a record by their fields |
| `int GetHashCode()` | a class's own `override`, else from the object's address |
| `Type GetType()` | `.Name` and `.FullName` (strings). **Differs:** a generic class says ``List`1``, without its type arguments; there is nothing else of reflection |
| `static bool Equals(object a, object b)` | |
| `static bool ReferenceEquals(object a, object b)` | |
| `typeof(T)` | `.Name` and `.FullName`, as `GetType()` |

A number, a `char`, a `bool`, an enum or a struct where an `object` is asked for is boxed (a small object of the heap), and comes back with a cast or a pattern: `(int)o`, `o is string s`, `case double d:`. A cast to the wrong type throws `InvalidCastException`.

### Numbers

| C# | bits | `MinValue` / `MaxValue` | |
|---|---|---|---|
| `sbyte`, `byte` | 8 | as .NET | |
| `short`, `ushort` | 16 | as .NET | |
| `int`, `uint` | 32 | as .NET | |
| `long`, `ulong` | 64 | as .NET | |
| `float` | 32 | as .NET, and `Epsilon`, `NaN`, `PositiveInfinity`, `NegativeInfinity` | IEEE 754 |
| `double` | 64 | the same | IEEE 754, each operation rounded as the standard says |
| `decimal` | 96 bits and a scale | `MinValue`, `MaxValue`, and `Zero`, `One`, `MinusOne` | as .NET: `1.10m` stays `1.10`; halves round to even |

Not there: `nint`, `nuint`, `Half`, `Int128`, `UInt128`, `BigInteger`, `Complex`, `checked` arithmetic (`checked(...)` is refused; overflow wraps round, as unchecked C#).

Static members of every number type `N` (`int`, `long`, `double` ...):

| member | |
|---|---|
| `N Parse(string s)` | `FormatException` for what is no number, `OverflowException` for one that does not fit. Digits with a sign; `double`, `float` and `decimal` also with a point and an exponent. No `NumberStyles`, no culture |
| `bool TryParse(string s, out N result)` | also `out var n`, `out int n`, `out _` |
| `MinValue`, `MaxValue` | constants |
| `double.IsNaN(x)`, `IsInfinity`, `IsFinite`, `IsPositiveInfinity`, `IsNegativeInfinity` | and the same of `float` |
| `decimal.Round(d)`, `Round(d, int decimals)`, `Floor`, `Ceiling`, `Truncate`, `Abs`, `Max`, `Min` | as `Math`'s |

`char.Parse` is not there.

Instance members of every number:

| member | |
|---|---|
| `string ToString()` | as .NET writes it: a `double` with the shortest digits that give it back (`0.30000000000000004`), a `decimal` with its scale |
| `string ToString(string format)` | the format must be a constant: see below |
| `int CompareTo(N other)` | -1, 0 or 1 |
| `bool Equals(N other)` | |
| `int GetHashCode()` | |

**Formats**, in `ToString("...")`, in `$"{x:...}"` and in composite formats (`"{0,6:F2}"`):

| format | on | |
|---|---|---|
| `D`, `D4` | whole numbers | at least so many digits |
| `X`, `X4`, `x`, `x4` | whole numbers | hexadecimal, capitals or small letters; a negative number in its two's complement of the type's width |
| `F`, `F2` | all numbers | so many digits behind the point (2 if none is said) |
| `N`, `N0`, `N2` | whole numbers, `float`, `double` | the same with the thousands apart: `1,234,567.00` |
| `,6` `,-6` | anything | a width, to the right; with `-`, to the left |

**Differs:** `decimal` takes `F` alone (not `N`, `C` or `D`). There are no `E`, `G`, `C`, `P`, `R`, no custom formats (`"0.00"`, `"#,##0"`) and no formats of a culture. `lcs` refuses another format by name.

`BitConverter` has only these: `long DoubleToInt64Bits(double)`, `ulong DoubleToUInt64Bits(double)`, `double Int64BitsToDouble(long)`, `double UInt64BitsToDouble(ulong)`, `int SingleToInt32Bits(float)`, `uint SingleToUInt32Bits(float)`, `float Int32BitsToSingle(int)`, `float UInt32BitsToSingle(uint)`. Not `GetBytes`, `ToInt32` and the rest.

### `Convert`

| member | |
|---|---|
| `int ToInt32(x)`, `long ToInt64(x)`, `double ToDouble(x)`, `decimal ToDecimal(x)`, `bool ToBoolean(x)`, `byte ToByte(x)`, `char ToChar(int)` | `x`: a string (null is 0) or a number, for `ToInt32` also a `bool` and a `char`. A number with a fraction is rounded, a half to the even number; `OverflowException` for what does not fit |
| `string ToString(x)` | `int`, `double`, `bool`, `char`, `object` |
| `int ToInt32(string, int fromBase)`, `byte ToByte(string, int fromBase)`, `string ToString(int, int toBase)` | base 2, 8, 10 or 16 |
| `string ToBase64String(byte[])`, `byte[] FromBase64String(string)` | `FormatException` for what is none |
| `string ToHexString(byte[])`, `byte[] FromHexString(string)` | |

### `Math` and `MathF`

| member | |
|---|---|
| `PI`, `E` | `double` |
| `Abs(x)`, `Min(a, b)`, `Max(a, b)` | every number type; the result has the type of the arguments (`int` for the small ones) |
| `int Sign(x)` | every number type |
| `Round(double)`, `Round(double, int digits)` | halves to even, as .NET |
| `Round(decimal)`, `Round(decimal, int)`, `Floor(decimal)`, `Ceiling(decimal)`, `Truncate(decimal)` | `decimal` |
| `Floor`, `Ceiling`, `Truncate`, `Sqrt`, `Cbrt`, `Exp`, `Log`, `Log10`, `Log2`, `Sin`, `Cos`, `Tan`, `Asin`, `Acos`, `Atan` | `double` |
| `Pow(x, y)`, `Atan2(y, x)` | `double` |

`MathF` has the same for `float` (worked out in `double` and rounded). Not there: `Clamp`, `DivRem`, `BigMul`, `FusedMultiplyAdd`, `Log(x, base)`, `Sinh` and the hyperbolic ones, `MidpointRounding`.

### `char`

| member | |
|---|---|
| `static bool IsDigit(char c)`, `IsLetter`, `IsLetterOrDigit`, `IsWhiteSpace`, `IsUpper`, `IsLower` | **Differs:** for ASCII: a letter is `a` to `z` and `A` to `Z` |
| `static char ToUpper(char c)`, `ToLower`, `ToUpperInvariant`, `ToLowerInvariant` | the letters `a` to `z` |
| `MinValue`, `MaxValue` | 0 and 255 |
| `CompareTo`, `Equals`, `GetHashCode`, `ToString` | |

Not there: `IsPunctuation`, `IsAsciiDigit` and the other `IsAscii...`, `GetNumericValue`, `IsSymbol`, `Parse`.

### `string`

A string is an object of the heap: its length, its characters (bytes), a 0. It cannot be changed; `==` and `!=` compare the characters.

| member | |
|---|---|
| `int Length` | |
| `char this[int index]` | `IndexOutOfRangeException` outside it |
| `string Substring(int start)`, `Substring(int start, int length)` | `ArgumentOutOfRangeException` outside the string |
| `int IndexOf(string value)`, `IndexOf(string value, int start)`, `IndexOf(char c)`, `IndexOf(char c, int start)` | -1 if it is not there |
| `int LastIndexOf(char c)` | **Differs:** a `char` only, without a start |
| `bool Contains(string value)`, `Contains(char c)` | |
| `bool StartsWith(string value)`, `EndsWith(string value)` | a string only, ordinal |
| `string ToUpper()`, `ToLower()`, `ToUpperInvariant()`, `ToLowerInvariant()` | the letters `a` to `z` |
| `string Trim()`, `TrimStart()`, `TrimEnd()` | white space; no characters of one's own |
| `string PadLeft(int width)`, `PadLeft(int width, char c)`, `PadRight(...)` | |
| `string Replace(string old, string new)`, `Replace(char old, char new)` | |
| `string[] Split(char separator)` | **Differs:** one `char`; no string, no several separators, no count, no `StringSplitOptions` |
| `char[] ToCharArray()` | |
| `bool Equals(string other)`, `Equals(string other, StringComparison how)` | |
| `int CompareTo(string other)` | the order of the invariant culture: punctuation, digits, letters; `a` before `A` before `b`; the characters above 127 by their codes |
| `int GetHashCode()` | **Differs:** the same for the same characters in every run (.NET changes it from run to run) |
| `ToString()` | the string itself |

Static members:

| member | |
|---|---|
| `Empty` | `""` |
| `bool IsNullOrEmpty(string s)`, `IsNullOrWhiteSpace(string s)` | |
| `string Join(string separator, IEnumerable<T> values)` | an array, a list, anything to go through; the separator may be a `char` |
| `string Join(string separator, a, b, c ...)` | values written out |
| `string Concat(a, b, c ...)` | anything |
| `string Format(string format, a, b ...)` | `{0}`, `{1,5}`, `{2:X4}`, `{{` and `}}`. **Differs:** the format must be a constant written there |
| `int Compare(string a, string b)` | the order of `CompareTo` |
| `int Compare(string a, string b, bool ignoreCase)`, `Compare(a, b, StringComparison how)` | |
| `int CompareOrdinal(string a, string b)` | by the codes |
| `bool Equals(string a, string b)`, `Equals(a, b, StringComparison how)` | |
| `new string(char c, int count)`, `new string(char[] chars)` | |

`StringComparison`: `CurrentCulture`, `CurrentCultureIgnoreCase`, `InvariantCulture`, `InvariantCultureIgnoreCase`, `Ordinal`, `OrdinalIgnoreCase` (the cultures are the invariant one).

`$"..."` takes any value, `{x,6}`, `{x:F2}`, `{x,-8:X2}`; `+` joins a string with anything. `@"..."` and `"\e"` are there; so are raw strings (`"""..."""`, on one line or several, also `$"""` and `$$"""` with holes).

Not there: `Insert`, `Remove`, `IndexOfAny`, `LastIndexOf(string)`, `Split` beyond one `char`, `Trim(chars)`, `Normalize`, `Format` with a format in a variable, `AsSpan`, ranges and `^1`. (`csc` has `Insert`, `Remove` and `LastIndexOf(string)`: section 13.)

### `bool`, enums, `Nullable<T>`

`bool`: `ToString()` (`True`, `False`), `CompareTo`, `Equals`, `GetHashCode`; `bool.Parse(string)` and `bool.TryParse(string, out bool)`.

An enum: `ToString()` gives the member's name (or the number, if it has none), casts to and from its number, `CompareTo`, `Equals`, `GetHashCode`, `==`, `<` and the rest, `|` and `&` on flags. **Differs:** an enum is 16 bits, -32768 to 32767. Not there: the class `Enum` (`Enum.Parse`, `GetValues`, `GetNames`), `HasFlag`.

`int?`, `double?`, `Point?` (a number, an enum or a struct that may be missing): `bool HasValue`, `T Value` (`InvalidOperationException` "Nullable object must have a value." when it has none), `T GetValueOrDefault()`, `GetValueOrDefault(T other)`, `ToString()` (`""` for none), `?? value`, `is int n`, and the operators, which give null when a side is null. The class `Nullable` is not there.

### Tuples: `ValueTuple<T1, ..., T5>`

`(1, "two")`, `(int count, string name)`: tuples of two to five parts, a struct with the fields `Item1` ... `Item5` whatever names the program gives them.

| member | |
|---|---|
| `Item1` ... `Item5` | fields, and the names the program gave |
| `ToString()` | `(1, two)` |
| `==`, `!=` | part by part |
| `int CompareTo(ValueTuple<...> other)` | part by part, the first that differs |
| `var (a, b) = t;`, `(a, b) = (b, a);`, `foreach (var (k, v) in ...)` | taking apart |

Not there: `Tuple` and `Tuple.Create` (the old reference tuples), tuples of more than five parts, a tuple taken apart inside another.

### Delegates and interfaces

| type | |
|---|---|
| `Action`, `Action<T>` ... `Action<T1, T2, T3, T4>` | |
| `Func<TResult>`, `Func<T, TResult>` ... `Func<T1, T2, T3, T4, TResult>` | |
| `Predicate<T>` | `bool (T)` |
| `Comparison<T>` | `int (T x, T y)` |
| `Converter<TInput, TOutput>` | |
| `IDisposable` | `void Dispose()`: what `using` calls |
| `IComparable<T>` | `int CompareTo(T other)`: what `Sort`, `OrderBy`, `Min` and `Max` call on a class |
| `IEquatable<T>` | `bool Equals(T other)` |

A delegate holds one method: there is no `+=` of delegates and no events.

## 3. Exceptions

`Exception` (in `System`):

| member | |
|---|---|
| `Exception()`, `Exception(string message)`, `Exception(string message, Exception innerException)` | |
| `virtual string Message` | without a message of its own: "Exception of type 'X' was thrown." |
| `Exception InnerException` | |
| `string StackTrace` | **Differs:** always `""`; an exception nobody catches writes addresses instead (CSHARP.md, section 7) |
| `override string ToString()` | `System.FormatException: message`, its name in full and its message |
| `GetType().Name`, `GetType().FullName` | |

The classes, each with the constructors `()`, `(string message)` and, where marked, `(string message, Exception inner)`; a program's own class may extend any of them:

| class | namespace | extends | message without one of its own |
|---|---|---|---|
| `SystemException` (inner) | `System` | `Exception` | System error. |
| `ApplicationException` (inner) | `System` | `Exception` | Error in the application. |
| `InvalidOperationException` (inner) | `System` | `SystemException` | Operation is not valid due to the current state of the object. |
| `ObjectDisposedException(string objectName)`, `(string objectName, string message)` | `System` | `InvalidOperationException` | |
| `OperationCanceledException` (inner) | `System` | `SystemException` | The operation was canceled. |
| `TaskCanceledException` (inner) | `System.Threading.Tasks` | `OperationCanceledException` | A task was canceled. |
| `NotSupportedException` (inner) | `System` | `SystemException` | Specified method is not supported. |
| `NotImplementedException` (inner) | `System` | `SystemException` | The method or operation is not implemented. |
| `ArgumentException` (inner; also `(string message, string paramName)`), with `ParamName` | `System` | `SystemException` | Value does not fall within the expected range. |
| `ArgumentNullException(string paramName)`, `(string paramName, string message)` | `System` | `ArgumentException` | Value cannot be null. |
| `ArgumentOutOfRangeException(string paramName)`, `(string paramName, string message)` | `System` | `ArgumentException` | Specified argument was out of the range of valid values. |
| `FormatException` (inner) | `System` | `SystemException` | One of the identified items was in an invalid format. |
| `UriFormatException(string message)` | `System` | `FormatException` | |
| `IndexOutOfRangeException` | `System` | `SystemException` | Index was outside the bounds of the array. |
| `InvalidCastException` | `System` | `SystemException` | Specified cast is not valid. |
| `NullReferenceException` | `System` | `SystemException` | Object reference not set to an instance of an object. |
| `ArithmeticException` | `System` | `SystemException` | Overflow or underflow in the arithmetic operation. |
| `DivideByZeroException` | `System` | `ArithmeticException` | Attempted to divide by zero. |
| `OverflowException` | `System` | `ArithmeticException` | Arithmetic operation resulted in an overflow. |
| `OutOfMemoryException` | `System` | `SystemException` | Insufficient memory to continue the execution of the program. |
| `TimeoutException` (inner) | `System` | `SystemException` | The operation has timed out. |
| `UnauthorizedAccessException` | `System` | `SystemException` | Attempted to perform an unauthorized operation. |
| `KeyNotFoundException` | `System.Collections.Generic` | `SystemException` | The given key was not present in the dictionary. |
| `IOException` (inner) | `System.IO` | `SystemException` | I/O error occurred. |
| `FileNotFoundException` | `System.IO` | `IOException` | Unable to find the specified file. |
| `DirectoryNotFoundException` | `System.IO` | `IOException` | Attempted to access a path that is not on the disk. |
| `EndOfStreamException` | `System.IO` | `IOException` | Attempted to read past the end of the stream. |

`ArgumentException` and its children add ` (Parameter 'name')` to the message when they have a parameter's name, as .NET does. The libraries add `SocketException` (section 15) and `HttpRequestException` (section 15).

What the runtime throws by itself, with .NET's messages:

| | |
|---|---|
| `a[i]` outside an array, `s[i]` outside a string | `IndexOutOfRangeException` |
| `list[i]` outside a list, `Substring` outside its string | `ArgumentOutOfRangeException` |
| a member of `null` | `NullReferenceException` (left out by `--unchecked`) |
| `/` or `%` of whole numbers by 0 | `DivideByZeroException` (left out by `--unchecked`) |
| a cast to a type the object is not | `InvalidCastException` |
| `Parse` of what is no number | `FormatException` |
| a number that does not fit (`Parse`, a `decimal` too large, a `decimal` cast to an `int`) | `OverflowException` |
| `.Value` of a nullable that has none | `InvalidOperationException` |
| a `switch` expression that no arm matches | `InvalidOperationException` |
| no room on the heap after a collection | `OutOfMemoryException` |
| a recursion without end | no exception: the program ends with `Stack overflow.` |

The members of the library say in sections 4 to 11 what they throw.

## 4. `System`: the console, the system, time

### `Console`

| member | |
|---|---|
| `void Write(value)` | anything; `Write(string format, a, b ...)` with a format as `string.Format` |
| `void WriteLine()`, `WriteLine(value)`, `WriteLine(string format, a, b ...)` | the same and a new line (`\n`) |
| `string ReadLine()` | a line, without its end; `null` at the end of the input |
| `ConsoleKeyInfo ReadKey()`, `ReadKey(bool intercept)` | a key; without `intercept` it is echoed |
| `bool KeyAvailable` | a key is waiting |
| `bool TreatControlCAsInput` | `true`: CTRL+C is a key (`KeyChar` 3, `ConsoleKey.C` with `ConsoleModifiers.Control`), not the end of the program |
| `void Clear()` | the screen blank, the cursor at the top left |
| `void SetCursorPosition(int left, int top)` | from 0 |
| `bool CursorVisible` | get and set |
| `int WindowWidth`, `int WindowHeight` | the terminal's size: 80 x 24 on a console, less in a window. **Differs:** they cannot be set |
| `ConsoleColor ForegroundColor`, `BackgroundColor`; `void ResetColor()` | **Differs:** the screen has one ink and one paper. The colours are kept as they are set, and text comes out in inverse video where the background is the lighter of the two |
| `void Beep()` | the terminal's bell |
| `TextWriter Out`, `TextWriter Error` | the output and the error output: `Write(string)`, `Write(char)`, `Write(object)`, `WriteLine()`, `WriteLine(string)`, `WriteLine(object)`, `Flush()` |

From the first `KeyAvailable` or `ReadKey` on, keys are not echoed by the terminal and wait to be read, also while the program sleeps or works; `ReadLine` brings lines and their echo back (CSHARP.md, section 4, "A program that draws its own screen").

Not there: `Read()`, `In`, `Title`, `CursorLeft`, `CursorTop`, `GetCursorPosition`, `SetWindowSize`, `OpenStandardInput`, `CancelKeyPress`.

`ConsoleKeyInfo`: `char KeyChar` (Enter is `'\r'`), `ConsoleKey Key`, `ConsoleModifiers Modifiers` (`Shift` for a capital, `Control` for CTRL and a letter).

`ConsoleKey` has only these: `None`, `Backspace`, `Tab`, `Enter`, `Escape`, `Spacebar`, `LeftArrow`, `UpArrow`, `RightArrow`, `DownArrow`, `D0` to `D9`, `A` to `Z`. Another key has `ConsoleKey.None` and its character in `KeyChar`.

`ConsoleModifiers`: `None`, `Alt`, `Shift`, `Control`. `ConsoleColor`: the sixteen of .NET, `Black` to `White`.

### `Environment`

| member | |
|---|---|
| `void Exit(int exitCode)` | ends the program at once |
| `string NewLine` | `"\n"` |
| `string[] GetCommandLineArgs()` | the program's name, then its arguments (the statements at the top of a file have them as `args`, without the name) |
| `string CurrentDirectory` | get only (`Directory.SetCurrentDirectory` changes it) |
| `string MachineName` | the system's host name |
| `string UserName` | from `/etc/passwd`; the number if the user has no line there |
| `string GetEnvironmentVariable(string name)` | **Differs:** LinCPC has no environment. `"HOME"` and `"USER"` are answered from `/etc/passwd`; every other name gives `null` |
| `int TickCount`, `long TickCount64` | milliseconds since the system started, in steps of 20 |
| `int ProcessId` | |
| `int ProcessorCount` | 1 |

Not there: `CommandLine`, `ExitCode`, `OSVersion`, `Version`, `Is64BitProcess`, `SetEnvironmentVariable`, `GetEnvironmentVariables`, `SpecialFolder`.

### `GC`

| member | |
|---|---|
| `void Collect()` | a collection now, and what stays is moved together |
| `int CollectionCount(int generation)` | how many collections there were; the generation is not looked at (there is one) |
| `long GetTotalMemory(bool forceFullCollection)` | how far the heap has been used, in bytes; the argument is not looked at |

### `TimeSpan`

A length of time, to the millisecond. **Differs:** it holds an `int` of milliseconds, so 24 days at most, and it has no public constructor: it is made with the `From...` methods.

| member | |
|---|---|
| `static TimeSpan Zero` | |
| `static TimeSpan FromMilliseconds(int)`, `FromMilliseconds(double)`, `FromSeconds(int)`, `FromSeconds(double)`, `FromMinutes(int)`, `FromHours(int)` | |
| `double TotalMilliseconds`, `TotalSeconds`, `TotalMinutes` | |
| `int Milliseconds`, `Seconds`, `Minutes`, `Hours`, `Days` | the parts |
| `+`, `-`, `==`, `!=`, `<`, `>`, `<=`, `>=` | |
| `ToString()` | as .NET: `00:00:10`, `00:00:01.5000000`, `1.02:03:04` |

Not there: `FromDays`, `FromMinutes(double)`, `TotalHours`, `TotalDays`, `Ticks`, `Parse`, `ToString(format)`, `Duration`, `Negate`, `*` and `/`.

### `DateTime`

The date and time of the system's clock (the SYMBiFACE II's, where there is one).

| member | |
|---|---|
| `DateTime(int year, int month, int day)`, `DateTime(year, month, day, hour, minute, second)` | |
| `static DateTime Now`, `UtcNow`, `Today` | **Differs:** `UtcNow` is `Now`: the system knows no time zones |
| `int Year`, `Month`, `Day`, `Hour`, `Minute`, `Second` | |
| `ToString()` | `MM/dd/yyyy HH:mm:ss`, the invariant culture's |
| `ToString(string format)` | `yyyy`, `yy`, `MM`, `M`, `dd`, `d`, `HH`, `H`, `mm`, `m`, `ss`, `s`; everything else stands as it is |

**Differs:** `DateTime` is a class here, not a struct: `==` compares the objects, not the times, and there is no arithmetic. Not there: `AddDays` and the other `Add...`, `-`, `DayOfWeek`, `DayOfYear`, `Millisecond`, `Ticks`, `Parse`, `Compare`, `DateTimeOffset`, `DateOnly`, `TimeOnly`.

### `Random`

The generator of .NET (Knuth's subtractive one): `new Random(seed)` gives the numbers .NET gives for that seed.

| member | |
|---|---|
| `Random()` | seeded from the clock and the process number |
| `Random(int seed)` | |
| `static Random Shared` | |
| `int Next()` | 0 to `int.MaxValue - 1` |
| `int Next(int maxValue)` | 0 to `maxValue - 1`; the same as .NET for `maxValue` up to a million. `ArgumentOutOfRangeException` for a negative one |
| `int Next(int minValue, int maxValue)` | `ArgumentOutOfRangeException` if `minValue > maxValue` |
| `double NextDouble()` | |

Not there: `NextInt64`, `NextSingle`, `NextBytes`, `Shuffle`, `GetItems`.

### `Uri` and `UriKind`

An address of the web, `scheme://user@host:port/path?query#fragment`. It is kept as one text with the scheme and the host in small letters, the scheme's own port left out and the `.` and `..` of the path worked out.

| member | |
|---|---|
| `Uri(string uriString)` | a whole address; `UriFormatException` for what is not one, `ArgumentNullException` for `null` |
| `Uri(string uriString, UriKind kind)` | `UriKind.Absolute`, `Relative` (`"/top"`, `"page?x=1"`) or `RelativeOrAbsolute` |
| `Uri(Uri baseUri, string relative)`, `Uri(Uri baseUri, Uri relative)` | `"page"`, `"/top"`, `"../up"`, `"?q=1"`, `"#f"`, `"//host/x"`, or a whole address |
| `string Scheme`, `Host`, `Authority`, `UserInfo`, `AbsolutePath`, `Query`, `Fragment`, `PathAndQuery`, `AbsoluteUri`, `OriginalString` | |
| `int Port` | the scheme's own (80, 443, 21) if none is written; -1 for an unknown scheme |
| `bool IsDefaultPort`, `IsAbsoluteUri` | |
| `ToString()` | the whole address, or the text of a relative one |

**Differs:** nothing is escaped or unescaped. Not there: `EscapeDataString`, `UnescapeDataString`, `TryCreate`, `Segments`, `MakeRelativeUri`, `UriBuilder`.

## 5. `System`: `Array`

Arrays: `T[]` and arrays of arrays (`T[][]`), with `Length`, `a[i]` (checked: `IndexOutOfRangeException`), `foreach`, `new T[n]`, `new[] { ... }`, `{ 1, 2 }`, `[1, 2]`, and LINQ. **Differs:** no arrays of several dimensions (`T[,]`): `lcs` asks for an array of arrays.

| static member | |
|---|---|
| `int IndexOf<T>(T[] array, T value)` | -1 if it is not there |
| `void Reverse<T>(T[] array)` | |
| `void Sort<T>(T[] array)` | numbers (`int`, `uint`, `short`, `ushort`, `byte`, `char`) by a quicksort of the runtime; everything else as .NET sorts it, step for step, so equal elements end up where .NET puts them. Elements of a class need `IComparable<T>` |
| `void Sort<T>(T[] array, Comparison<T> comparison)` | |
| `void Fill<T>(T[] array, T value)`, `Fill<T>(T[] array, T value, int startIndex, int count)` | |
| `void Clear<T>(T[] array)`, `Clear<T>(T[] array, int index, int length)` | |
| `void Copy<T>(T[] source, T[] destination, int length)`, `Copy<T>(T[] source, int sourceIndex, T[] destination, int destinationIndex, int length)` | overlapping parts of one array are copied right |
| `void Resize<T>(ref T[] array, int newSize)` | |
| `T[] Empty<T>()` | |
| `bool Exists<T>(T[] array, Predicate<T> match)`, `T Find<T>(...)`, `int FindIndex<T>(...)` | |

`Fill`, `Clear` and `Copy` of `byte`, `char`, `short` and `int` arrays are a `memset` or a `memmove` of the C library after the checks; of other arrays an element at a time. They throw `ArgumentException` ("Destination array was not long enough ...") or `IndexOutOfRangeException` / `ArgumentOutOfRangeException` for places outside the array.

Not there: `BinarySearch`, `LastIndexOf`, `FindAll`, `FindLast`, `TrueForAll`, `ConvertAll`, `ForEach`, `Sort` with keys and items, `Sort` of a range, `IndexOf` with a start, `CopyTo`, `Clone`, `AsSpan`.

## 6. `System.Collections.Generic`

A generic class is compiled anew for each set of types it is used with, as a template in C++; two that come out the same are kept once.

### `List<T>`

| member | |
|---|---|
| `List<T>()`, `List<T>(int capacity)` | the room for `capacity` taken at once; it doubles when it is full (4, 8, 16 ...) |
| `new List<T> { a, b, c }`, `[a, b, c]` | |
| `int Count` | |
| `T this[int index]` | get and set; `ArgumentOutOfRangeException` outside the list |
| `void Add(T item)`, `void Insert(int index, T item)` | |
| `void AddRange(IEnumerable<T> items)`, `void InsertRange(int index, IEnumerable<T> items)` | |
| `bool Remove(T item)`, `void RemoveAt(int index)`, `int RemoveAll(Predicate<T> match)`, `void RemoveRange(int index, int count)`, `void Clear()` | |
| `bool Contains(T item)`, `int IndexOf(T item)` | `Equals` of a class, the characters of a string. **Differs:** not for `decimal` or `float` elements: `lcs` asks for a loop |
| `T Find(Predicate<T>)`, `T FindLast(...)`, `int FindIndex(...)`, `List<T> FindAll(...)`, `bool Exists(...)`, `bool TrueForAll(...)` | `default` / -1 when nothing matches |
| `void ForEach(Action<T> action)` | |
| `List<R> ConvertAll<R>(Converter<T, R> converter)` | |
| `List<T> GetRange(int index, int count)` | `ArgumentException` outside the list |
| `void Reverse()` | |
| `void Sort()`, `void Sort(Comparison<T> comparison)` | as `Array.Sort` |
| `int BinarySearch(T item)` | in a sorted list; the complement of where it belongs if it is not there |
| `T[] ToArray()` | |
| `foreach` | |

**Differs:** `GetType().Name` is ``List`1``. Not there: `new List<T>(collection)` (use `AddRange`, or `.ToList()`), `Capacity`, `LastIndexOf`, `FindLastIndex`, `Sort(IComparer<T>)`, `Reverse(index, count)`, `CopyTo`, `AsReadOnly`, `Exists` with a start.

### `Dictionary<TKey, TValue>`

The entries come in the order .NET gives them: as they were added; a removed entry's place is taken by the next one added. Keys are compared by `Equals` and `GetHashCode` (the characters of a string, the fields of a struct or a record, a class's own `override`s).

| member | |
|---|---|
| `Dictionary()`, `Dictionary(int capacity)` | **Differs:** the capacity is not looked at |
| `new Dictionary<K, V> { ["a"] = 1 }`, `{ { "a", 1 } }` | |
| `int Count` | |
| `TValue this[TKey key]` | get: `KeyNotFoundException` ("The given key 'k' was not present in the dictionary.") when it is not there; set: adds or replaces |
| `void Add(TKey key, TValue value)` | `ArgumentException` ("An item with the same key has already been added. Key: k") |
| `bool TryAdd(TKey key, TValue value)` | |
| `bool ContainsKey(TKey key)`, `bool ContainsValue(TValue value)` | |
| `bool TryGetValue(TKey key, out TValue value)` | |
| `TValue GetValueOrDefault(TKey key)`, `GetValueOrDefault(TKey key, TValue defaultValue)` | |
| `bool Remove(TKey key)`, `void Clear()` | |
| `List<TKey> Keys`, `List<TValue> Values` | **Differs:** a new list each time they are asked for, not a view |
| `foreach (var kv in d)`, `foreach (var (k, v) in d)` | `KeyValuePair<TKey, TValue>` |

Not there: `Remove(key, out value)`, a constructor with an `IEqualityComparer` or from another dictionary, `EnsureCapacity`, `TrimExcess`, `SortedDictionary`, `SortedList`, `ConcurrentDictionary`.

### `KeyValuePair<TKey, TValue>`

`KeyValuePair(TKey key, TValue value)`; `Key`, `Value`; `ToString()` as `[k, v]`; taken apart with `var (k, v) = pair`. **Differs:** a class, not a struct.

### `HashSet<T>`

| member | |
|---|---|
| `HashSet()`, `HashSet(IEnumerable<T> items)` | |
| `int Count` | |
| `bool Add(T item)`, `bool Remove(T item)`, `bool Contains(T item)`, `void Clear()` | |
| `void UnionWith(IEnumerable<T>)`, `IntersectWith(...)`, `ExceptWith(...)` | |
| `bool IsSubsetOf(IEnumerable<T>)`, `bool Overlaps(IEnumerable<T>)` | |
| `foreach` | in .NET's order |

Not there: `SymmetricExceptWith`, `IsSupersetOf`, `IsProperSubsetOf`, `SetEquals`, `RemoveWhere`, `TryGetValue`, `SortedSet`.

### `Stack<T>` and `Queue<T>`

| `Stack<T>` | |
|---|---|
| `Stack()`, `Stack(IEnumerable<T> items)` | |
| `int Count`, `void Push(T)`, `T Pop()`, `T Peek()` | `InvalidOperationException` ("Stack empty.") |
| `bool TryPop(out T)`, `bool TryPeek(out T)`, `bool Contains(T)`, `void Clear()`, `T[] ToArray()` | |
| `foreach` | from the top down |

| `Queue<T>` | |
|---|---|
| `Queue()`, `Queue(IEnumerable<T> items)` | |
| `int Count`, `void Enqueue(T)`, `T Dequeue()`, `T Peek()` | `InvalidOperationException` ("Queue empty.") |
| `bool TryDequeue(out T)`, `bool TryPeek(out T)`, `bool Contains(T)`, `void Clear()`, `T[] ToArray()` | |
| `foreach` | from the front |

Not there: `LinkedList<T>`, `PriorityQueue<T, P>`, `SortedList`, `IComparer<T>`, `IEqualityComparer<T>`, `Comparer<T>.Default`.

## 7. `System.Linq`

**Differs:** every method does its work when it is called and gives a `List<T>` (or what its name says: a number, an element, an array, a dictionary). Nothing is put off until it is gone through: a program that relies on that sees the difference, one that just goes through the result does not. Query words (`from x in ... select`) are not there.

All are extension methods of `IEnumerable<T>` (an array, a list, a string, the collections, what LINQ gave):

| method | gives |
|---|---|
| `Where(Func<T, bool>)` | `List<T>` |
| `Select(Func<T, R>)`, `Select(Func<T, int, R>)` (with the index) | `List<R>` |
| `SelectMany(Func<T, IEnumerable<R>>)` | `List<R>` |
| `OrderBy(Func<T, K>)`, `OrderByDescending(...)`, `Order()`, `OrderDescending()` | `OrderedEnumerable<T>`; stable, as in .NET |
| `ThenBy(Func<T, K>)`, `ThenByDescending(...)` | on an `OrderedEnumerable<T>` |
| `GroupBy(Func<T, K>)` | `List<Grouping<K, T>>`: each with `Key`, and its elements to go through |
| `Distinct()`, `Union(other)`, `Intersect(other)`, `Except(other)` | `List<T>` |
| `Concat(other)`, `Append(T)`, `Reverse()` | `List<T>` |
| `Take(int)`, `Skip(int)`, `TakeWhile(Func<T, bool>)`, `SkipWhile(...)` | `List<T>` |
| `Zip(other, Func<T, U, R>)` | `List<R>` |
| `First()`, `First(pred)`, `Last()`, `Last(pred)`, `Single()`, `Single(pred)` | `T`; `InvalidOperationException` ("Sequence contains no elements", "... no matching element", "... more than one element") |
| `FirstOrDefault()`, `FirstOrDefault(pred)`, `LastOrDefault()`, `LastOrDefault(pred)`, `SingleOrDefault(pred)` | `T` or `default` |
| `ElementAt(int)` | `T`; `ArgumentOutOfRangeException` |
| `Count()`, `Count(pred)` | `int` |
| `Any()`, `Any(pred)`, `All(pred)`, `Contains(T)` | `bool` |
| `Sum()`, `Sum(Func<T, R>)` | the type of the numbers |
| `Min()`, `Max()`, `Min(Func<T, R>)`, `Max(Func<T, R>)` | numbers, strings, or anything with `CompareTo`; `InvalidOperationException` when there is nothing |
| `MinBy(Func<T, K>)`, `MaxBy(...)` | `T` |
| `Average()`, `Average(Func<T, R>)` | `double` |
| `Aggregate(Func<T, T, T>)`, `Aggregate(A seed, Func<A, T, A>)` | |
| `SequenceEqual(other)` | `bool` |
| `ToList()`, `ToArray()`, `ToHashSet()` | |
| `ToDictionary(Func<T, K> key)`, `ToDictionary(key, Func<T, V> value)` | `Dictionary` |

And three static ones: `Enumerable.Range(int start, int count)` (a `List<int>`), `Enumerable.Repeat(T element, int count)`, `Enumerable.Empty<T>()`.

`OrderBy` and `ThenBy` by numbers merge in C, keeping the order of equal keys as .NET does; by anything else in C#. Not there: `SingleOrDefault()` without a predicate, `Zip` without a function (pairs), `Chunk`, `DistinctBy` and the other `...By` but `MinBy` and `MaxBy`, `Prepend`, `TakeLast`, `SkipLast`, `DefaultIfEmpty`, `OfType`, `Cast`, `ToLookup`, `Join`, `GroupJoin`, `LongCount`, `Index`, `CountBy`, `AggregateBy`, comparers.

## 8. `System.Text`

### `StringBuilder`

| member | |
|---|---|
| `StringBuilder()`, `StringBuilder(string value)`, `StringBuilder(int capacity)` | the capacity is not looked at |
| `StringBuilder Append(value)` | anything, one value |
| `StringBuilder AppendLine()`, `AppendLine(value)` | `\n` at the end |
| `StringBuilder Clear()` | |
| `int Length` | get only |
| `string ToString()` | |

It grows where it stands while the room behind it is free. Not there: the indexer `sb[i]`, `Insert`, `Remove`, `Replace`, `AppendFormat`, `Append(char, count)`, `Append` of a part of a string, `Length` set, `Capacity`. (`csc`'s has `sb[i]`: section 13.)

### `Encoding`

| member | |
|---|---|
| `static Encoding ASCII`, `Latin1`, `UTF8`, `Default` | `Default` is `UTF8` |
| `int GetByteCount(string s)` | |
| `byte[] GetBytes(string s)` | **Differs:** a character is a byte here. ASCII gives `?` for what is above 127, Latin1 the byte itself, UTF8 two bytes for the characters 128 to 255 |
| `string GetString(byte[] bytes)`, `GetString(byte[] bytes, int index, int count)` | UTF8 turns what lies beyond U+00FF into `?` |

`ArgumentNullException` for `null`, `ArgumentOutOfRangeException` for a range outside the array. Not there: `Unicode`, `UTF32`, `GetEncoding`, `GetChars`, `GetMaxByteCount`.

## 9. `System.IO`

A path is LinCPC's: `/` between names, absolute from `/`, or relative to the current directory. The M4 Board's SD card is mounted on `/mnt` (or on `/usr` and `/home`), a floppy disc on `/media/fd0` ([USAGE.md](USAGE.md), section 8). When the system refuses, the library throws what .NET throws, with the full path in the message:

| the system says | exception |
|---|---|
| no such file, and the directory is there | `FileNotFoundException`: Could not find file '/path'. |
| no such directory | `DirectoryNotFoundException`: Could not find a part of the path '/path'. |
| no permission, a directory where a file was wanted | `UnauthorizedAccessException`: Access to the path '/path' is denied. |
| anything else | `IOException`: The system refused '/path' (error n). |

### `File`

| member | |
|---|---|
| `string ReadAllText(string path)` | |
| `string[] ReadAllLines(string path)` | lines end with `\n` or `\r\n` |
| `byte[] ReadAllBytes(string path)` | |
| `void WriteAllText(string path, string contents)`, `AppendAllText(...)` | made if it is not there |
| `void WriteAllLines(string path, IEnumerable<string> lines)`, `AppendAllLines(...)` | each line with `\n` |
| `void WriteAllBytes(string path, byte[] bytes)` | |
| `bool Exists(string path)` | a file (not a directory) |
| `void Delete(string path)` | nothing happens if it is not there |
| `void Copy(string source, string dest)`, `Copy(source, dest, bool overwrite)` | `IOException` if `dest` is there and `overwrite` is not said; the content goes through `ReadAllText` and `WriteAllText` |
| `void Move(string source, string dest)` | |
| `FileStream OpenRead(string path)`, `OpenWrite(path)`, `Create(path)`, `Open(path, FileMode mode)`, `Open(path, FileMode mode, FileAccess access)` | |
| `StreamReader OpenText(string path)`, `StreamWriter CreateText(path)`, `StreamWriter AppendText(path)` | |
| `Task<string> ReadAllTextAsync(path)`, `Task<byte[]> ReadAllBytesAsync(path)`, `Task WriteAllTextAsync(path, contents)`, `Task WriteAllBytesAsync(path, bytes)` | done at once |

Not there: `ReadLines`, `GetAttributes`, `SetAttributes`, `GetLastWriteTime` and the other times, `Replace`, `Encrypt`, the `Encoding` arguments. (`LinCPC.FileStatus` gives a file's owner and permissions: section 16.)

### `FileInfo`

`FileInfo(string fileName)`; `bool Exists`; `long Length` (`FileNotFoundException` if it is not there); `string Name`; `string FullName`. Nothing more; `DirectoryInfo` is not there.

### `Directory`

| member | |
|---|---|
| `bool Exists(string path)` | a directory |
| `void CreateDirectory(string path)` | **Differs:** one level: the directory above must be there |
| `void Delete(string path)` | an empty directory; no `recursive` |
| `string[] GetFiles(string path)`, `GetDirectories(path)`, `GetFileSystemEntries(path)` | full names (`path/name`); **Differs:** no pattern, no subdirectories |
| `string GetCurrentDirectory()`, `void SetCurrentDirectory(string path)` | `DirectoryNotFoundException` |

Not there: `Move`, `EnumerateFiles` and the other `Enumerate...`, `GetParent`, `GetLogicalDrives`.

### `Path`

| member | |
|---|---|
| `string Combine(string a, string b)`, `Combine(a, b, c)` | `b` if it begins with `/` |
| `string GetFileName(string path)` | |
| `string GetExtension(string path)` | with its `.`; `""` if none |
| `string GetFileNameWithoutExtension(string path)` | |
| `string GetDirectoryName(string path)` | `""` for a plain name, `"/"` for a name under the root |
| `string GetFullPath(string path)` | |

Not there: `DirectorySeparatorChar` and the other separators, `ChangeExtension`, `GetTempPath`, `GetTempFileName`, `GetRandomFileName`, `Join`, `IsPathRooted`, `GetInvalidFileNameChars`, `Combine` of four or more.

### `FileMode`, `FileAccess`, `FileShare`, `SeekOrigin`

`FileMode`: `CreateNew`, `Create`, `Open`, `OpenOrCreate`, `Truncate`, `Append`. `FileAccess`: `Read`, `Write`, `ReadWrite`. `FileShare`: `None`, `Read`, `Write`, `ReadWrite` (**differs:** accepted and not looked at: nobody is kept out). `SeekOrigin`: `Begin`, `Current`, `End`.

### `Stream`

The abstract class of a `FileStream` and of a `NetworkStream` (section 15).

| member | |
|---|---|
| `abstract int Read(byte[] buffer, int offset, int count)` | 0 at the end |
| `abstract void Write(byte[] buffer, int offset, int count)` | |
| `int Read(byte[] buffer)`, `void Write(byte[] buffer)` | the whole array |
| `int ReadByte()` | -1 at the end |
| `void WriteByte(byte value)` | |
| `void ReadExactly(byte[] buffer, int offset, int count)`, `ReadExactly(byte[] buffer)` | `EndOfStreamException` |
| `void CopyTo(Stream destination)` | through 256 bytes of memory |
| `abstract bool CanRead`, `CanWrite`; `bool CanSeek` | |
| `long Length`, `long Position` (get and set), `long Seek(long offset, SeekOrigin origin)` | `NotSupportedException` on a stream that cannot seek, `ObjectDisposedException` on a closed one |
| `abstract void Flush()`, `abstract void Close()`, `void Dispose()` | |
| `Task<int> ReadAsync(byte[], int, int)`, `ReadAsync(byte[], int, int, CancellationToken)`, `ValueTask<int> ReadAsync(byte[])`, `ReadAsync(byte[], CancellationToken)` | done at once; the token is looked at before |
| `Task WriteAsync(byte[], int, int)`, `ValueTask WriteAsync(byte[])`, `WriteAsync(byte[], CancellationToken)` | |
| `Task FlushAsync()`, `Task CopyToAsync(Stream)`, `ValueTask DisposeAsync()` | for `await using` |

**Differs:** arrays are taken, not `Span<byte>` or `Memory<byte>`; a class of one's own may extend `Stream` as in .NET, and a `StreamReader` and a `StreamWriter` work over it. Not there: `BufferedStream`, `SetLength` of a file, `ReadTimeout` on a file, `Stream.Null`.

### `FileStream`

| member | |
|---|---|
| `FileStream(string path, FileMode mode)` | `ReadWrite`, or `Write` for `Append` |
| `FileStream(string path, FileMode mode, FileAccess access)`, `(path, mode, access, FileShare share)` | |
| `string Name` | the full path |
| and all of `Stream` | |

What `FileMode` and `FileAccess` do is .NET's, and so are the exceptions of what does not go together: `ArgumentNullException` and `ArgumentException` for no path, `ArgumentException` for `Append` with reading and for `Read` with a mode that makes or empties the file, `IOException` for `CreateNew` of a file that is there, `UnauthorizedAccessException` for a directory, `NotSupportedException` for reading a stream opened to write and the other way round, `IOException` for a seek before the start or, in `Append`, before what was there.

**Differs:** nothing is held back: what `Write` writes is in the file when it returns, `Flush` has nothing to do, and a second stream on the same file sees it. Writing beyond the end fills what lies between with zeros. Files of the RAM file system and of the SD card can be sought in (on the card beyond 64K too); those of a floppy disc go from front to back, and `CanSeek` says so.

### `MemoryStream`

A stream in memory: `MemoryStream()` and `MemoryStream(int capacity)` grow as they are written (256 bytes, then twice as much each time), `MemoryStream(byte[] buffer)`, with `(..., bool writable)` or `(..., int index, int count)`, are over an array of the program's. All of `Stream`, and `SetLength`, `Capacity`, `ToArray()`, `GetBuffer()`, `WriteTo(Stream)`. All of it lies in the program's heap: some thousand bytes.

### `BinaryWriter`, `BinaryReader`

Numbers and texts as bytes, in .NET's own format (the lowest byte of a number first; a text is its length and its UTF-8), so a file goes from the CPC to the PC and back. Over any `Stream`; `(stream)`, `(stream, encoding)`, `(stream, encoding, bool leaveOpen)`. Texts are UTF-8 whatever the encoding says.

| `BinaryWriter` | `BinaryReader` |
|---|---|
| `Write(x)` for every number, `bool`, `char`, `char[]`, `string`, `byte[]`, `(byte[], int index, int count)`; not `decimal` | `ReadByte`, `ReadSByte`, `ReadInt16`, `ReadUInt16`, `ReadInt32`, `ReadUInt32`, `ReadInt64`, `ReadUInt64`, `ReadSingle`, `ReadDouble`, `ReadBoolean`, `ReadChar`, `ReadString`: `EndOfStreamException` when it ends before |
| `Write7BitEncodedInt(int)` | `Read7BitEncodedInt()` |
| `Seek(int offset, SeekOrigin)`, `Flush()`, `BaseStream` | `ReadBytes(int count)`, `ReadChars(int count)` (fewer at the end), `Read()`, `PeekChar()` (-1 at the end), `Read(byte[], int, int)`, `BaseStream` |

### `TextWriter`, `StreamWriter`, `StreamReader`

`TextWriter` (what `Console.Out` and `Console.Error` are): `Write(string)`, `Write(char)`, `Write(object)`, `WriteLine()`, `WriteLine(string)`, `WriteLine(object)`, `Flush()`, `Close()`, `Dispose()`.

| `StreamWriter : TextWriter` | |
|---|---|
| `StreamWriter(string path)`, `StreamWriter(string path, bool append)` | the file made or emptied, or added to |
| `StreamWriter(Stream stream)` | a `FileStream` or a `NetworkStream`; `ArgumentException` if it cannot be written |
| `bool AutoFlush` | get and set; nothing is held back either way |
| `Task WriteAsync(string)`, `Task WriteLineAsync(string)`, `Task FlushAsync()` | |
| `Close()`, `Dispose()` | closing it closes the stream under it |

**Differs:** `Write` takes one value (a number goes as an `object`); `Write(format, args)` is not there.

| `StreamReader : IDisposable` | |
|---|---|
| `StreamReader(string path)`, `StreamReader(Stream stream)` | `ArgumentException` if the stream cannot be read |
| `string ReadLine()` | without its `\n` (and a `\r` before it); `null` at the end |
| `int Read()`, `int Peek()` | a character, -1 at the end |
| `string ReadToEnd()` | |
| `bool EndOfStream` | |
| `Task<string> ReadLineAsync()`, `Task<string> ReadToEndAsync()` | |
| `Close()`, `Dispose()` | closing it closes the stream under it |

It reads in pieces of 128 bytes. Over a connection it is bound by the connection's time limits (section 15). Not there: `Read(char[], ...)`, `ReadBlock`, `CurrentEncoding`, `BaseStream`, `StringReader`, `StringWriter`.

## 10. `System.Diagnostics`

### `Stopwatch`

`Stopwatch()`; `static Stopwatch StartNew()`; `Start()`, `Stop()`, `Reset()`, `Restart()`; `bool IsRunning`; `long ElapsedMilliseconds`; `TimeSpan Elapsed`. **Differs:** in steps of 20 ms. Not there: `ElapsedTicks`, `Frequency`, `GetTimestamp`.

### `Process`

| member | |
|---|---|
| `static Process Start(string fileName)`, `Start(string fileName, string arguments)` | a program by its path (`/bin/ls`), started beside this one; `InvalidOperationException` if it cannot be |
| `static Process GetCurrentProcess()` | |
| `int Id` | |
| `void WaitForExit()` | |
| `bool HasExited`, `int ExitCode` | after `WaitForExit` |
| `void Kill()` | signal 9 |

Not there: `ProcessStartInfo`, redirected input and output, `GetProcesses`, `GetProcessById`, `StartTime`, `Exited`. A pipe to a child is `static extern` work (section 12): `pipe`, `spawn`, `read`, `write`.

## 11. `System.Threading` and `System.Threading.Tasks`

There is one thread in a program. `async` methods run to their end when they are called; a `Task<T>` is the value itself and `await` takes it.

| member | |
|---|---|
| `Thread.Sleep(int milliseconds)` | **Differs:** an `int` only (not a `TimeSpan`); the only member of `Thread` |
| `Task.CompletedTask` | |
| `Task<T> Task.FromResult(T value)` | |
| `Task Task.Delay(int milliseconds)` | waits now; an `int` only |
| `Task<T> Task.Run(() => ...)` | runs the lambda now |
| `Task.WhenAll(t1, t2 ...)`, `Task.WaitAll(...)` | tasks that are done already |
| `task.Result`, `task.Wait()`, `task.IsCompleted`, `task.IsCompletedSuccessfully`, `task.GetAwaiter().GetResult()`, `task.ConfigureAwait(bool)`, `task.AsTask()` | |
| `ValueTask`, `ValueTask<T>` | other names for `Task`, `Task<T>` |
| `static async Task Main()`, `await` at the top of the file | |

Not there: `Thread` to start, `lock`, `Monitor`, `Interlocked`, `Mutex`, `SemaphoreSlim`, `Parallel`, `Task.WhenAny`, `TaskCompletionSource`, `IAsyncEnumerable` and `await foreach`, `Timer`, `ThreadLocal`.

### `Timeout`, `CancellationTokenSource`, `CancellationToken`

| member | |
|---|---|
| `Timeout.Infinite` | -1 |
| `Timeout.InfiniteTimeSpan` | |
| `CancellationTokenSource()`, `(int millisecondsDelay)`, `(TimeSpan delay)` | a source that calls itself off after that time |
| `source.Token`, `source.IsCancellationRequested` | |
| `source.Cancel()`, `source.CancelAfter(int milliseconds)`, `CancelAfter(TimeSpan)`, `source.Dispose()` | |
| `CancellationToken.None` | |
| `token.IsCancellationRequested`, `token.CanBeCanceled` | |
| `token.ThrowIfCancellationRequested()` | `OperationCanceledException` |

**Differs:** with one thread, nothing calls `Cancel()` while an operation waits. What ends a wait is the time a source was given: the network's operations take what is left of it as the longest they may wait (section 15). `Cancel()` counts where the program looks next. Not there: `Register`, `CreateLinkedTokenSource`, `WaitHandle`.

## 12. `static extern`: the system and C++ from C#

A C# program reaches the C library of LinCPC, and so every system call ([API.md](API.md), [LIBC.md](LIBC.md), [SDK.md](SDK.md) section 4), by declaring the routine:

```csharp
using System.Runtime.InteropServices;

var buf = new byte[32];
short n = Lin.read(0, buf, 32);                 // the standard input
Console.WriteLine($"{n} bytes, process {Lin.getpid()}, {Lin.uptime()} minutes up");

static class Lin
{
    [DllImport("libc")] public static extern short read(short fd, byte[] buffer, short count);
    [DllImport("libc")] public static extern short getpid();
    [DllImport("libc", EntryPoint = "uptime")] static extern ushort up(ref short seconds);
    public static int uptime() { short s = 0; return up(ref s); }
}
```

| rule | |
|---|---|
| the attribute | `[DllImport("libc")]` (also `DllImportAttribute`, `LibraryImport`). Without it, `lcs` refuses `extern` |
| `static` | an extern method is static |
| `EntryPoint = "name"` | the routine's name in C, if it is not the method's |
| `[DllImport("name.h")]` | the routine is in that header, which is included: a header of the SDK (`gfx.h`, `snd.h`, `desk.h` ...) or one beside the `.cs` file that names it (a library with a part in C++, section 14) |

How C sees the arguments (C's `int` is 16 bits here, its `long` 32):

| C# | C |
|---|---|
| `short`, `ushort` | `int`, `unsigned` |
| `int`, `uint` | `long`, `unsigned long` |
| `byte`, `sbyte`, `char`, `bool` | `char` |
| an enum | `int` |
| `string` | `char *` to its characters, which end in a 0. C must not change them |
| `T[]` | a pointer to its elements (`byte[]` is `char *`, `short[]` is `int *`) |
| `ref short`, `ref int` ... (also `out`) | `int *`, `long *` ... |
| what it gives: a number of up to 32 bits, `bool`, nothing | the same; a `bool` is "not 0" |
| what it gives: `string` | a copy of the C string that came back, on the heap (`null` for a null pointer) |

`long`, `ulong`, `double`, `decimal`, classes, lists, delegates and nullable values cannot go to C, nor can C give back an array; `lcs` says so. What C keeps of a pointer it was given is the program's risk: an array or a string may be collected once C# no longer refers to it (while C is at work with it, it stays in its place; after that the collector may move it: section 8 of CSHARP.md. So C must not keep it from one call to the next).

The library's own classes are built this way: `File`, `Directory` and `Process` over `open`, `read`, `opendir`, `spawn` and `wait`; the libraries of section 15 to 19 over `socket`, `sysinfo`, `gfx_open` and their like.

## 13. `csc`: the C# compiled in LinCPC

`csc` ([CSC.md](CSC.md)) takes a smaller C# and a much smaller library, and translates it to the C++ of `cc`. A program it compiles also compiles with `lcs` and with .NET, and writes the same, as long as its numbers stay within 16 bits; the other way round is not so.

**The language** (from `sdk/csc`):

| | `csc` | `lcs` |
|---|---|---|
| numbers | `int` and `short` (both 16 bits: −32768 to 32767), `byte`, `char`, `bool` | all of section 2, `int` 32 bits |
| types | classes (one base, up to three interfaces), interfaces (that extend none), enums, arrays and arrays of arrays, `List<T>`, `Dictionary<K, V>` with `string`, `int`, `char` or enum keys, `StringBuilder`, `Random`, `var` | and structs, records, tuples, `object`, `T?`, generics of one's own, delegates, lambdas |
| members | fields, constants, constructors (`: base`, `: this`, default values), methods (overloads, `ref`, `out`, default values, `=>`), properties (`{ get; set; }`, `{ get; private set; }`, bodies, `=>`), `virtual` / `override` / `abstract`, static classes, `override ToString()` | and indexers, operators, static constructors, extension methods, destructors |
| statements | `if`, `while`, `do`, `for`, `foreach` (arrays, strings, lists, dictionaries with `var`), `switch` on numbers, chars, enums and strings (constant cases), `break`, `continue`, `return`, `const`, `throw new SomeException("text")` | and `try` / `catch` / `finally`, `using`, patterns, `when`, `goto` excepted |
| expressions | the operators, `$"..."`, `??`, `??=`, `nameof`, `new()`, `is` and `as` with a class, object initializers, `{ a, b }`, `{ ["k"] = v }`, `{ { k, v } }` | and lambdas, `?.`, `switch` expressions, `params`, named arguments, `typeof`, `await` |
| not there | `long`, `uint`, `ulong`, `ushort`, `sbyte`, `float`, `double`, `decimal`, `object`, `struct`, `record`, `try`, `catch`, `finally`, `delegate`, `event`, `operator`, `implicit`, `explicit`, `params`, `extern`, `typeof`, `goto`, `lock`, `checked`, `unchecked`, `unsafe`, `fixed`, `stackalloc`, `sizeof`, `volatile`, `async`, `#if` | |

`csc` stops at the first thing it does not have and names it, with the file and the line.

**The library.** No libraries (`using` lines are accepted and bring nothing in), no `static extern`, no files, no network. What there is:

| type | members in `csc` |
|---|---|
| `Console` | `Write(x)`, `WriteLine()`, `WriteLine(x)`, `Write`/`WriteLine("{0} {1,5}", ...)` with a constant format, `ReadLine()`, `Clear()` |
| `Math` | `Abs`, `Max`, `Min`, `Sign`, `Clamp(x, min, max)` (16-bit numbers) |
| `int` (also `Int32`, `Int16`, `short`) | `MaxValue` (32767), `MinValue` (−32768), `Parse(s)`, `TryParse(s, out n)` |
| `char` (also `Char`) | `IsDigit`, `IsLetter`, `IsLetterOrDigit`, `IsUpper`, `IsLower`, `IsWhiteSpace`, `IsPunctuation`, `ToUpper`, `ToLower` |
| `string` (also `String`), static | `Empty`, `Format` (a constant format), `IsNullOrEmpty`, `IsNullOrWhiteSpace`, `Join(sep, array or list of strings, numbers, chars or bools)`, `Concat(a, b, ...)`, `Compare(a, b)`, `Equals(a, b)` |
| `string`, of a value | `Length`, `[i]`, `Substring(start[, length])`, `IndexOf(char or string[, start])`, `LastIndexOf(char or string)`, `Contains(char or string)`, `StartsWith`, `EndsWith` (string or char), `Replace` (two strings or two chars), `Split(char)`, `Trim()`, `TrimStart()`, `TrimEnd()`, `ToUpper()`, `ToLower()` (and `...Invariant`), `PadLeft(n[, c])`, `PadRight(n[, c])`, `Insert(i, s)`, `Remove(i[, n])`, `ToCharArray()`, `Equals(s)`, `CompareTo(s)`, `ToString()`; `new string(c, n)`, `new string(chars)` |
| `List<T>` | `new List<T>()`, `new List<T>(n)`, `new List<T>(collection)`, `{ a, b }`; `Count`, `[i]`, `Add`, `Insert`, `RemoveAt`, `Remove`, `Clear`, `Contains`, `IndexOf`, `AddRange`, `Sort()` (numbers and strings), `Reverse()`, `ToArray()` |
| `Dictionary<K, V>` | `[k]` get and set, `Add`, `TryAdd`, `ContainsKey`, `Remove`, `TryGetValue(k, out v)`, `Clear`, `Count`, `Keys`, `Values`; `foreach (var kv in d)` with `kv.Key`, `kv.Value` |
| arrays | `Length`, `[i]`; `Array.Sort(a)`, `Array.Reverse(a)`, `Array.IndexOf(a, x)`, `Array.Fill(a, x)`, `Array.Clear(a)`, `Array.Copy(a, b, n)` |
| `StringBuilder` | `new StringBuilder()`, `new StringBuilder(s)`; `Append(x)`, `AppendLine([x])`, `ToString()`, `Length`, `Clear()`, `[i]` |
| `Random` | `new Random()`, `new Random(seed)`; `Next()` (0 to 32767), `Next(max)`, `Next(min, max)`. **Differs:** other numbers than .NET's, with a seed too |
| `Convert` | `ToInt32(string)`, `ToInt32(number)`, `ToChar(number)`, `ToString(x)` |
| `Environment` | `Exit(code)`, `NewLine` |
| `Thread` | `Sleep(ms)` |
| numbers, of a value | `ToString()`, `Equals`, `CompareTo` |
| formats | `$"{x,5}"`, `{x:D3}`, `{x:X4}`, `{x:N0}`: only `D`, `X` and `N0`; no `ToString(format)` |
| exceptions | `throw new X("text")` of the exceptions of .NET (section 3): nothing catches it, and the program ends with .NET's message. The runtime throws .NET's exceptions for an index outside an array or a list, `null`, a division by zero, a missing key, a bad `int.Parse`, a failed cast |

**What `csc` has and `lcs` has not.** A few members are in `csc`'s library and not (yet) in `lcs`'s: `string.Insert`, `string.Remove`, `LastIndexOf(string)`, `StartsWith(char)` and `EndsWith(char)`, `Math.Clamp`, `char.IsPunctuation`, `new List<T>(collection)` and the indexer of `StringBuilder`. A program meant for both compilers leaves them out.

**What differs in `csc`.** An `int` has 16 bits and wraps there; there is no garbage collector (what a program makes lives as long as it does, except the strings made only to be joined or written); `null` is not checked when a field is read or written directly; `Random` gives other numbers. CSC.md, "What is different", has the whole list.

## 14. Libraries: how a `using` brings one in

A `using` line for a namespace that nothing has declared sends `lcs` to look for a library of that name: a file `Name.cs`, or a directory `Name` with `.cs` files, beside the file that asks, then in the directories of `-L`, then in the SDK's `sdk/cs/lib`. For `Name.More` it looks for `Name.More.cs` and then for `Name.cs`. A library is ordinary C#, and of it a program carries what it uses (CSHARP.md, section 5).

The SDK's libraries:

| `using` | file | sections |
|---|---|---|
| `System.Net`, `System.Net.Sockets` | `System.Net.cs` | 15 |
| none for `System.Net.Http`; `System.Net.Http.Headers` | `System.Net.Http.cs` | 15 |
| `LinCPC` | `LinCPC.cs` | 16 |
| `LinCPC.Graphics` | `LinCPC.Graphics.cs`, with `gfxcs.h` | 17 |
| `LinCPC.Audio` | `LinCPC.Audio.cs`, with `sndcs.h` | 18 |
| `LinCPC.Desktop` | `LinCPC.Desktop.cs`, with `deskcs.h` and `deskpic.h` | 19 |
| `System.Text.Json`, and with `.Nodes`, `.Serialization` | `System.Text.Json.cs`, with `jsoncs.h` | 20 |
| `System.Net.Http.Json` | `System.Net.Http.Json.cs` | 20 |

**A library with a part in C++.** `gfxcs.h`, `sndcs.h`, `deskcs.h`, `deskpic.h` and `jsoncs.h` are the C side of theirs: a few lines of C each for what C# cannot say, a place inside an array (`src + from`: a frame of a sprite sheet) or a structure of C as bytes (an event of the desktop). The C# side names them in `[DllImport("gfxcs.h")]`, and `lcs` compiles them in. A program that uses the libraries has nothing to do with them; a library of one's own is made the same way (`sdk/examples/Checksums.cs` with `checksums.h`, CSHARP.md section 5).

**On the PC.** The same program builds with .NET 10. There the network classes are .NET's own, and `LinCPC`, `LinCPC.Graphics` and `LinCPC.Audio` are written again for the PC (`sdk/cs/pc`, `tools/pccs.py`, CSHARP.md section 9a). `LinCPC.Desktop` is LinCPC's alone.

## 15. `System.Net`, `System.Net.Sockets`, `System.Net.Http`

The network is the M4 Board's: TCP and names. Without a board, or with the network down, a connection fails with a `SocketException`. A connection is a descriptor of the system, so a `StreamReader` and a `StreamWriter` work over its stream as over a file.

```csharp
using System.Net.Sockets;

using var client = new TcpClient("192.168.1.10", 80) { ReceiveTimeout = 5000 };
var stream = client.GetStream();
var w = new StreamWriter(stream);
w.Write("GET / HTTP/1.0\r\nHost: 192.168.1.10\r\n\r\n");
Console.WriteLine(new StreamReader(stream).ReadLine());     // HTTP/1.0 200 OK
```

### `System.Net`

| `IPAddress` | |
|---|---|
| `IPAddress(byte[] address)` | four bytes; `ArgumentException` for another length |
| `static IPAddress Parse(string)` | `FormatException`; `bool TryParse(string, out IPAddress)` |
| `static Any`, `Loopback`, `None` | `0.0.0.0`, `127.0.0.1`, `255.255.255.255` |
| `byte[] GetAddressBytes()`, `ToString()`, `Equals`, `GetHashCode` | |

`IPEndPoint(IPAddress address, int port)`: `Address`, `Port` (get and set), `ToString()` as `a.b.c.d:port`.

`Dns`: `IPAddress[] GetHostAddresses(string hostNameOrAddress)` (one address: a written one as it is, `localhost`, or the name server's answer; `SocketException` "No such host is known"), `string GetHostName()` (the M4 Board's name).

`HttpStatusCode`: the codes of HTTP that have a name, `Continue` (100), `OK` (200), `Created`, `Accepted`, `NoContent`, `PartialContent`, `MovedPermanently` (301), `Found`, `SeeOther`, `NotModified`, `TemporaryRedirect`, `PermanentRedirect`, `BadRequest` (400), `Unauthorized`, `Forbidden`, `NotFound`, `MethodNotAllowed`, `RequestTimeout`, `Conflict`, `Gone`, `LengthRequired`, `RequestEntityTooLarge`, `UnsupportedMediaType`, `TooManyRequests`, `InternalServerError` (500), `NotImplemented`, `BadGateway`, `ServiceUnavailable`, `GatewayTimeout`, `HttpVersionNotSupported`. Another code is the number cast to it.

### `System.Net.Sockets`

| `TcpClient : IDisposable` | |
|---|---|
| `TcpClient()`, `TcpClient(string hostname, int port)` | the second connects at once |
| `void Connect(string hostname, int port)`, `Connect(IPAddress address, int port)` | `SocketException`; `SocketException` "A connect request was made on an already connected socket." |
| `Task ConnectAsync(string host, int port)`, `ConnectAsync(IPAddress, int)` | |
| `ValueTask ConnectAsync(string host, int port, CancellationToken)`, `ConnectAsync(IPAddress, int, CancellationToken)` | waits as long as the token has: then `OperationCanceledException`. Without a token the system gives up after ten seconds, with a `SocketException` |
| `NetworkStream GetStream()` | `InvalidOperationException` before a connection |
| `bool Connected` | |
| `int Available` | bytes that have come and wait to be read |
| `int ReceiveTimeout`, `int SendTimeout` | milliseconds, 0 for ever (the start) |
| `void Close()`, `Dispose()` | |

| `NetworkStream : Stream` | |
|---|---|
| `Read`, `Write`, `ReadByte`, `WriteByte`, `ReadExactly`, `CopyTo`, `Flush` (nothing to do), `Close` | of `Stream` |
| `Task<int> ReadAsync(byte[], int, int, CancellationToken)`, `ValueTask<int> ReadAsync(byte[], CancellationToken)` | the token's time is the longest the read waits: then `OperationCanceledException` |
| `bool DataAvailable` | |
| `int ReadTimeout`, `int WriteTimeout` | milliseconds, `Timeout.Infinite` (-1) for ever; `ArgumentOutOfRangeException` for 0 |
| `bool CanTimeout` | `true` |
| `CanRead`, `CanWrite` | `CanSeek` is `false` |

A read that runs out of time throws `IOException` ("Unable to read data from the transport connection: Connection timed out.") with a `SocketException` inside whose `SocketErrorCode` is `TimedOut`; a write, the same with "write". The system keeps the limits with the connection, so a `StreamReader` over it has them too. Limits on reading go in steps of 20 ms, limits on writing in steps of a third of a second (81 seconds at most).

| `TcpListener` | |
|---|---|
| `TcpListener(IPAddress localaddr, int port)` | the address is not looked at: the board listens on its own |
| `void Start()`, `void Stop()` | |
| `bool Pending()` | does not wait; the client it finds is the next `Accept`'s |
| `TcpClient AcceptTcpClient()`, `Task<TcpClient> AcceptTcpClientAsync()` | waits for a client; `InvalidOperationException` before `Start` |
| `ValueTask<TcpClient> AcceptTcpClientAsync(CancellationToken)` | waits as long as the token has: then `OperationCanceledException`, and it listens on |

**Differs:** the M4 Board turns the socket that listened into the connection, so a new one listens behind every client accepted, and a second client that calls before the program is back in `AcceptTcpClient` is refused.

| `SocketException : SystemException` | |
|---|---|
| `SocketException(int errorCode, string message)` | |
| `int ErrorCode` | the system's error number (`sdk/include/lincpc.h`) |
| `SocketError SocketErrorCode` | as .NET numbers it |
| `Message` | what the system said: "Connection refused", "Connection timed out", "No route to host", "Network is down", "There is no network: no M4 Board", "Address already in use", "Too many open files" ... **Differs:** without the address .NET adds |

`SocketError`: `SocketError` (-1), `Success`, `TooManyOpenSockets`, `ProtocolNotSupported`, `AddressAlreadyInUse`, `NetworkDown`, `NotConnected`, `TimedOut`, `ConnectionRefused`, `HostUnreachable`, `HostNotFound`.

`UdpClient` and `UdpReceiveResult` are there so that a program that has them compiles. The board has no datagrams: `new UdpClient()`, `(int port)` and `(string hostname, int port)` throw a `SocketException`, `ProtocolNotSupported` with a board, `NetworkDown` without; so do its `Connect`, `Send`, `Receive`, `SendAsync`, `ReceiveAsync` and `Available`.

Not there: `Socket`, `SocketAsyncEventArgs`, `NetworkInterface`, `Ping`, `WebClient`, `WebRequest`, `SslStream`.

### `System.Net.Http`

`HttpClient` needs no `using` line: `System.Net.Http` is a namespace every file sees, and `lcs` fetches the library when a file names one of its classes. A program with an `HttpClient` is some 50K in four parts, and wants `--pages 40` or more (CSHARP.md, section 5).

```csharp
var client = new HttpClient { BaseAddress = new Uri("http://192.168.1.10/"), Timeout = TimeSpan.FromSeconds(15) };
try
{
    var answer = await client.GetAsync("notes.txt");
    Console.WriteLine($"{(int)answer.StatusCode} {answer.Content.Headers.ContentType}");
    using var file = File.Create("/mnt/notes.txt");
    await answer.Content.CopyToAsync(file);                 // through 256 bytes of memory
}
catch (HttpRequestException e) { Console.WriteLine(e.Message); }
catch (TaskCanceledException) { Console.WriteLine("too slow"); }
```

| `HttpClient : IDisposable` | |
|---|---|
| `HttpClient()` | |
| `Uri BaseAddress`, `TimeSpan Timeout` (100 seconds), `HttpRequestHeaders DefaultRequestHeaders` | `InvalidOperationException` when set after the first request, as in .NET |
| `Task<HttpResponseMessage> GetAsync(string uri)`, `GetAsync(Uri)`, `GetAsync(string, CancellationToken)`, `GetAsync(string, HttpCompletionOption)` | |
| `Task<string> GetStringAsync(string)`, `GetStringAsync(Uri)`, `GetStringAsync(string, CancellationToken)` | `HttpRequestException` for a status that is not 2xx |
| `Task<byte[]> GetByteArrayAsync(string)`, `GetByteArrayAsync(Uri)` | the same |
| `Task<Stream> GetStreamAsync(string)`, `GetStreamAsync(Uri)` | a stream that reads the connection: a body of any size, with nothing of it in memory |
| `Task<HttpResponseMessage> PostAsync(string, HttpContent)`, `PostAsync(Uri, HttpContent)`, `PostAsync(string, HttpContent, CancellationToken)` | |
| `PutAsync(string, HttpContent)`, `PutAsync(Uri, HttpContent)`, `DeleteAsync(string)`, `DeleteAsync(Uri)` | |
| `Task<HttpResponseMessage> SendAsync(HttpRequestMessage)`, `SendAsync(request, CancellationToken)`, `SendAsync(request, HttpCompletionOption)` | |
| `HttpResponseMessage Send(HttpRequestMessage)`, `Send(request, CancellationToken)` | |
| `Dispose()` | |

What it throws: `HttpRequestException` when there is no connection (with the system's message and the host), for `https://` ("https is not possible here: there is no TLS on this machine"), for what is not HTTP, for an answer cut short; `TaskCanceledException` when the `Timeout` or a token's time runs out; `InvalidOperationException` for a relative address without a `BaseAddress`; `NotSupportedException` for a scheme other than `http`.

**Connections.** Requests go as HTTP/1.1. The connection of one is kept for the next to the same server: one for each client, let go when it asks another server, is disposed of, or finds that the server has closed it (the request is then sent again over a new one). It is free once the body has been read to its end, whether the server gave its length or sent it in chunks. A client that waits long between its requests holds one of the M4 Board's four sockets meanwhile: `Dispose()` it, or set `DefaultRequestHeaders.ConnectionClose = true` for a connection each.

**Differs.** It follows redirections (301, 302, 303, 307, 308), ten at most. The `Timeout` is for the connection and for each wait for data, not for the request as a whole. The body stays on the connection until it is asked for; an answer whose body was not read is read into memory when its client sends the next request. An answer keeps 512 characters of headers. `HttpCompletionOption` is accepted and changes nothing (the body is fetched when it is asked for either way). Not there: a request in chunks (a body whose length nobody knows is read into memory first), more than one kept connection, cookies, proxies, `HttpClientHandler` and handlers of one's own, `PatchAsync`. JSON over it is `System.Net.Http.Json`, below.

| `HttpRequestMessage : IDisposable` | |
|---|---|
| `HttpRequestMessage()` (a `GET`), `(HttpMethod method, string uri)`, `(HttpMethod method, Uri uri)` | |
| `HttpMethod Method`, `Uri RequestUri`, `HttpContent Content` | get and set |
| `HttpRequestHeaders Headers` | sent over the client's `DefaultRequestHeaders` |
| `ToString()`, `Dispose()` | |

| `HttpResponseMessage : IDisposable` | |
|---|---|
| `HttpResponseMessage()`, `(HttpStatusCode statusCode)` | |
| `HttpStatusCode StatusCode`, `string ReasonPhrase`, `HttpContent Content`, `HttpRequestMessage RequestMessage` | get and set |
| `HttpResponseHeaders Headers` | |
| `bool IsSuccessStatusCode` | 200 to 299 |
| `HttpResponseMessage EnsureSuccessStatusCode()` | `HttpRequestException` with the `StatusCode` |
| `ToString()`, `Dispose()` | |

| `HttpContent : IDisposable` (abstract) | |
|---|---|
| `HttpContentHeaders Headers` | |
| `Task<string> ReadAsStringAsync()` | as UTF-8, or Latin-1 where the `charset` says `iso-8859-1`, `latin1` or `us-ascii`; beyond U+00FF a `?` |
| `Task<byte[]> ReadAsByteArrayAsync()` | |
| `Task<Stream> ReadAsStreamAsync()` | the connection, for an answer that has not been read; `InvalidOperationException` once it is in memory |
| `Task CopyToAsync(Stream stream)` | |
| `Dispose()` | |

What a request can carry: `StringContent(string)`, `(string, Encoding)`, `(string, Encoding, string mediaType)` (`text/plain; charset=utf-8` if nothing is said); `ByteArrayContent(byte[])`; `FormUrlEncodedContent(IEnumerable<KeyValuePair<string, string>>)` (`application/x-www-form-urlencoded`); `StreamContent(Stream)` (a stream that knows its length, a `FileStream`, goes out as it is read).

`HttpMethod`: `HttpMethod(string method)`, `Get`, `Post`, `Put`, `Delete`, `Head`, `Method`, `ToString()`, `Equals` (whatever the capitals), `==`, `!=`. `HttpCompletionOption`: `ResponseContentRead`, `ResponseHeadersRead`. `HttpRequestException : Exception`: `(string message)`, `(message, Exception inner)`, `(message, inner, HttpStatusCode? statusCode)`, `HttpStatusCode? StatusCode`.

### `System.Net.Http.Headers`

| `HttpHeaders` | |
|---|---|
| `void Add(string name, string value)` | `ArgumentException` for no name, `FormatException` for a name with `:`, a space or a new line |
| `bool TryAddWithoutValidation(string name, string value)` | |
| `bool Contains(string name)`, `bool Remove(string name)`, `void Clear()` | a name is found whatever its capitals |
| `IEnumerable<string> GetValues(string name)` | `InvalidOperationException` if it is not there |
| `bool TryGetValues(string name, out IEnumerable<string> values)` | |
| `foreach (var h in headers)` | `KeyValuePair<string, IEnumerable<string>>`, in the order they came |
| `ToString()` | the lines |

`HttpRequestHeaders : HttpHeaders`: `string Host`, `bool? ConnectionClose` (get and set). `HttpResponseHeaders : HttpHeaders`: `Uri Location` (a whole address, or `null`). `HttpContentHeaders : HttpHeaders`: `MediaTypeHeaderValue ContentType`, `long? ContentLength` (get and set). `MediaTypeHeaderValue`: `(string mediaType)`, `(string mediaType, string charSet)`, `static Parse(string)`, `MediaType`, `CharSet`, `ToString()`. **Differs:** of the typed properties of headers there are these; the rest go by name.

## 16. `LinCPC`

What this system has and .NET has no name for. Each property asks the kernel when it is read.

```csharp
using LinCPC;

Console.WriteLine($"{Machine.Name} {Machine.Release} with {Machine.MemoryK}K, {Machine.Processes} processes");
Console.WriteLine($"{User.Name} on {Terminal.Name}, {Terminal.Columns}x{Terminal.Rows}");
if (Network.IsUp) Console.WriteLine($"{Network.HostName} at {Network.Address}");
var f = new FileStatus("/etc/passwd");
Console.WriteLine($"{f} {User.NameOf(f.Owner)} {f.Size}");     // -rw-r--r-- root 312
```

| `Machine` (static) | |
|---|---|
| `string Name`, `Release`, `Version`, `Processor` | `"LinCPC"`, the release, the build, `"z80"` |
| `int MemoryK` | all RAM, in K |
| `int Banks` | RAM banks of 16K |
| `int FilePages`, `int FreeFilePages` | pages of 256 bytes for files (the RAM file system), and those free |
| `int FreeProcessPages` | pages programs may still ask for |
| `int Processes` | |
| `bool HasM4`, `HasSymbiface`, `HasMouse`, `HasClock` | the boards |
| `int UptimeSeconds` | |
| `void Sync()` | what is in memory goes to the SD card now |

| `Network` (static) | |
|---|---|
| `bool HasBoard`, `bool IsUp` | |
| `string Address`, `Netmask`, `Gateway`, `NameServer` | dotted |
| `string MacAddress` | `AA:BB:CC:DD:EE:FF` |
| `string HostName` | |

| `Terminal` (static): where the program's output goes | |
|---|---|
| `int Number` | 0 to 5 the consoles `tty1` to `tty6`, 6 to 13 `pts/0` to `pts/7` (windows, logins over the network); -1 for a file or a pipe |
| `string Name` | `"tty1"`, `"pts/0"`; `""` for none |
| `int Columns`, `int Rows` | 80 x 24 for none |
| `bool IsConsole`, `bool IsWindow`, `bool IsNetwork` | |
| `int Desktop` | which desktop (1 to 4) a window is on; 0 |

| `Consoles` (static) | |
|---|---|
| `int Current` | the console the screen shows, from 0 |
| `int FirstFree` | the first nobody uses; -1 |
| `void Show(int number)` | switches the screen to it |

| `User` (static) | |
|---|---|
| `int Id`, `int EffectiveId` | who started the program; whose rights it has (0 under `su` and `sudo`) |
| `bool IsRoot` | |
| `string Name` | |
| `static string NameOf(int id)` | from `/etc/passwd`; the number as text if it has no name |

| `FileStatus` | |
|---|---|
| `FileStatus(string path)` | `FileNotFoundException` and the others of section 9 |
| `int Mode` | the permission bits: `0b110_100_100` is `rw-r--r--` |
| `bool IsDirectory`, `int Owner`, `int Group`, `int Size`, `int Links` | |
| `ToString()` | as `ls -l`: `drwxr-xr-x` |
| `static void SetMode(string path, int mode)` | |
| `static void SetOwner(string path, int owner, int group)` | -1 leaves one as it is; root only |

## 17. `LinCPC.Graphics`

The whole screen for a game, in Mode 0 (160 x 200, 16 pens), 1 (320 x 200, 4) or 2 (640 x 200, 2): [GAMES.md](GAMES.md). A place on the screen is an offset, `Screen.At(x, y)`, with `x` in bytes (0 to 79) and `y` in lines (0 to 199); a byte holds 2 pixels in Mode 0, 4 in Mode 1, 8 in Mode 2. Sprites are byte arrays, made from a PNG by `tools/mksprite.py --cs` (`Name.Data`, `Name.W`, `Name.H`, `Name.Size`).

```csharp
using LinCPC.Graphics;

Screen.Open(0);
Screen.SetInk(1, Colour.BrightYellow);
int x = 40;
for (;;)
{
    if (Screen.Wait()) Screen.Fill(0, Screen.Pen(0), 80, 200);       // the screen came back: all of it
    Keyboard.Read();
    if (Keyboard.IsDown(Key.Esc)) break;
    if (Keyboard.IsDown(Key.Left) && x > 0) x--;
    Screen.BlitMasked(Screen.At(x, 100), Ship.Data, 0, Ship.W, Ship.H);
}
Screen.Close();
```

| `Screen` (static) | |
|---|---|
| `void Open(int mode)` | the screen blank, the default pens. `ArgumentOutOfRangeException` for another mode; `InvalidOperationException` when another program has it, or when this one is not in the foreground of the console on the screen (started with `&`, or in a window) |
| `void Close()` | the console as it was (also when the program ends without it) |
| `int Mode` | -1 while the program has no screen |
| `void SetInk(int pen, Colour colour)`, `void SetBorder(Colour colour)` | |
| `bool Wait()` | sleeps until the next frame (a 50th of a second), and while the user is on another console until they are back. `true`: the screen is blank again, draw all of it |
| `bool Check()` | the same without the sleep, for a loop that takes longer than a frame (every 16th call is a `Wait`) |
| `bool Shown` | the picture is on the screen |
| `void Scroll(int offset)` | where the picture starts, 0 to 2047, even: hardware scrolling by 2 bytes |
| `int At(int x, int y)` | the offset |
| `byte Pen(int pen)` | a byte all of whose pixels are that pen |
| `int PixelBits(int n)` | the bits of pixel `n` (0: the leftmost) of a byte, in the screen's mode |
| `void Blit(int at, byte[] data, int from, int w, int h)` | `w` bytes by `h` lines from `data[from]` |
| `void BlitMasked(int at, byte[] data, int from, int w, int h)` | through a mask: pairs of bytes, the mask (1: keep the screen's bit) and the picture |
| `void Save(int at, byte[] data, int from, int w, int h)` | the screen into `data`: what a sprite covers |
| `void Fill(int at, byte value, int w, int h)` | |
| `void Copy(int at, int from, int w, int h)` | screen to screen |
| `void Text(int at, string text, int pen, int paper)` | in the system's font: a character is 4 bytes wide in Mode 0, 2 in Mode 1, 1 in Mode 2 |
| `void Plot(int x, int y, int pen)` | one pixel, `x` in pixels: slow |

| `Scene`: a map of tiles with sprites over it, drawn where it changed, without flicker (GAMES.md, section 7a) | |
|---|---|
| `Scene(int x, int y, int columns, int rows, int tileWidth, int tileHeight, byte[] tiles, byte[] map, byte[] images, int sprites)` | where the map is (bytes, lines), its size in tiles, a tile's size (bytes, lines), the tiles' pictures, a tile number for each cell, the sprites' pictures (for each: its place in `images`, 2 bytes, its width in bytes and its height, then the pictures), how many sprites (up to 255). Pen 0 of a sprite is not drawn. `InvalidOperationException` before `Screen.Open`, `ArgumentOutOfRangeException` for a map that does not fit |
| `byte[] Map` | the tile of each cell, a row after the other: change one, then `Touch` it |
| `int Columns`, `Rows`, `TileWidth`, `TileHeight` | |
| `byte[] Sprites` | 8 bytes a sprite: x, y, image (255: none), the rest the scene's |
| `void Put(int n, int x, int y, int image)`, `void Hide(int n)` | |
| `void Touch(int column, int row)`, `void TouchAll()` | |
| `void Cover(int row, int rows)` | rows the program draws itself for a while; `Cover(0, 0)` gives them back |
| `void Flush()` | what changed, on the screen: each row of changed cells composed off the screen and written in one go |

| `Font`: glyphs one byte wide at most, in two pens | |
|---|---|
| `Font(byte[] glyphs, int height, int width)` | `height` bytes a glyph (the leftmost pixel in bit 7); `width` in pixels on the screen, whole bytes of the mode. Open the screen first |
| `int Height`, `int Width` | `Width` in bytes |
| `void SetPens(int ink, int paper)` | |
| `void Write(int x, int y, byte[] text, int from, int count)` | `count` glyph numbers from `text[from]`, cut at the right edge |
| `void Render(byte[] into, int offset, int stride, byte[] text, int from, int count)` | the same into memory, a line every `stride` bytes; `ArgumentOutOfRangeException` if it does not fit |

| `Rle` (static) | |
|---|---|
| `int UnpackLine(byte[] data, int at, byte[] line, int to)` | one line of a picture in run-length code (1 to 127: so many bytes as they are; 129 to 255: the next byte n − 128 times; 128: the end of a line; 0: the end) into `line[to]`; where the next line starts, or -1 at the end. `ArgumentException` when the line does not fit |

| `Keyboard` (static) | |
|---|---|
| `void Read()` | what is down now (the 50 Hz scan's last look) |
| `bool IsDown(Key key)` | after `Read` |
| `bool Read(byte[] keys)` | into 10 bytes, a bit a key (key k: bit `k & 7` of `keys[k >> 3]`), or 20 (the second ten: pressed since the last look); `true` if any is. `ArgumentException` for fewer than 10 |

`Colour`: the firmware's 27, `Black`, `Blue`, `BrightBlue`, `Red`, `Magenta`, `Mauve`, `BrightRed`, `Purple`, `BrightMagenta`, `Green`, `Cyan`, `SkyBlue`, `Yellow`, `White`, `PastelBlue`, `Orange`, `Pink`, `PastelMagenta`, `BrightGreen`, `SeaGreen`, `BrightCyan`, `Lime`, `PastelGreen`, `PastelCyan`, `BrightYellow`, `PastelYellow`, `BrightWhite`.

`Key`: the CPC's key numbers (line × 8 + bit of the keyboard's matrix): `Up`, `Right`, `Down`, `Left`, `Enter` (the small one), `Return`, `Copy`, `Clr`, `Del`, `Shift`, `Ctrl`, `Esc`, `Tab`, `CapsLock`, `Space`, `A` to `Z`, `D0` to `D9`, and the joystick: `JoyUp`, `JoyDown`, `JoyLeft`, `JoyRight`, `Fire1`, `Fire2`.

## 18. `LinCPC.Audio`

Sound from the AY chip: three channels (0, 1, 2 for A, B, C), each with a queue of 8 notes that the system plays in the background, 50 steps a second ([GAMES.md](GAMES.md), section 5). The sound is one program's from its first `Play` until `Close` or its end; while nobody has it, `Console.Beep()` beeps.

```csharp
using LinCPC.Audio;

Sound.Tone(0, Sound.Pitch(4, 9), 10, 12);          // A4 on channel A: 10 frames, volume 12
var tune = new byte[3 * Sound.NoteSize];
Sound.SetNote(tune, 0, Sound.Pitch(4, 0), 0, 12, 0, 10, 0);
Sound.SetNote(tune, 1, Sound.Pitch(4, 4), 0, 12, 0, 10, 0);
Sound.SetNote(tune, 2, Sound.Pitch(4, 7), 0, 12, 2, 25, 0);
Sound.Play(1, tune);
while (Sound.Busy(1) > 0) Thread.Sleep(100);
Sound.Close();
```

| `Sound` (static) | |
|---|---|
| `const int NoteSize` | 6 bytes a note |
| `const int QueueLength` | 8 notes a channel |
| `int Pitch(int octave, int semitone)` | a note's tone period: octave 0 to 8 (4: middle C), semitone 0 (C) to 11 (B) |
| `int Period(int hz)` | the period of a tone of so many Hz (16 to 62500) |
| `void SetNote(byte[] notes, int index, int period, int noise, int volume, int fade, int frames, int slide)` | note `index`: tone period (0: none), noise period (1 to 31, 0: none), volume 0 to 15, fade (0: none; n: a step quieter every n frames), length in frames (1 to 255), slide added to the period every frame (−128 to 127) |
| `int Play(int channel, byte[] notes)`, `Play(int channel, byte[] notes, int from, int count)` | queues as many as fit and says how many; `ArgumentOutOfRangeException` for another channel, `InvalidOperationException` when another program has the sound |
| `int Tone(int channel, int period, int frames, int volume)` | one tone, queued |
| `int Noise(int channel, int noise, int frames, int volume)` | a noise that fades |
| `int Busy(int channel)` | the notes the channel still has, the one it plays counted |
| `void Stop()`, `void Stop(int channels)` | silence: all, or the channels of the bits (1: A, 2: B, 4: C) |
| `void Close()` | silence, and the sound is free for others |

## 19. `LinCPC.Desktop`

Windows on the desktop of `startx`, for 1MB machines ([DESKTOP.md](DESKTOP.md)). The program does not draw: it says what its windows hold, and the desktop draws them and sends back what happened. Places and widths are in columns of 4 pixels across and in lines down; a window's controls are placed from under its title bar (and its menu bar). A control is known by the number its method gives. There is no `LinCPC.Desktop` on the PC.

```csharp
using LinCPC.Desktop;

if (!Desk.Open()) return;                           // no desktop runs
var w = new Window("Hello", 20, 30, 34, 50);        // title, x, y, width, height
int name = w.Field(2, 6, 28, "");
int ok = w.Button(18, 24, 12, "OK");
w.KeysTo(name);
w.Show();
for (;;)
{
    Event e = Desk.Wait();
    if (e.Kind == EventKind.Quit || e.Kind == EventKind.Close) break;
    if (e.Kind == EventKind.Enter) w.SetText(ok, "Hi " + e.Text);
    if (e.Kind == EventKind.Click && e.Control == ok) break;
}
w.Close();
Desk.Close();
```

| `Desk` (static) | |
|---|---|
| `bool Open()`, `bool Open(int pages)` | joins the desktop; `false` when none runs. `pages`: the mailbox, 4 messages a page (1 to 4); a program that gets many keys wants 2 |
| `void Close()` | |
| `Event Wait()` | the next event, however long it takes |
| `Event Wait(int ticks)` | waiting so many 50ths of a second at most (0: not at all); `EventKind.None` if nothing came |
| `void Reload()` | the desktop reads `~/.deskrc` again |
| `void Busy(bool on)` | the pointer is an hourglass until `Busy(false)` |
| `void Run(string command)` | the desktop starts a program (61 characters): it has room for large ones that a program's own child has not |
| `char IconChar(Icon icon)` | in the text of a grid or a list line, the character that is that icon (in a grid two cells wide: a space after it; in a list, first in the line) |

| `Window` | |
|---|---|
| `Window(string title, int x, int y, int width, int height)` | not shown yet; the height is under the title bar. `InvalidOperationException` when the desktop has no room for another |
| `int Id` | what `Event.Window` says |
| `string Title` | 25 characters; it can be changed at any time (desk 2.17) |
| `void Show()`, `void Close()` | |
| `void Menu(string menu)` | a menu on the menu bar (4 at most, before `Show`): `"File|Open|Save|Quit"`, 59 characters in all |
| `void KeysTo(int control)` | what is typed goes to that field; 0: to the program (`EventKind.Key`) |
| `int Label(int x, int y, string text)` | |
| `int Button(int x, int y, int width, string text)` | `EventKind.Click` |
| `int Field(int x, int y, int width, string text)` | a line to type in (32 characters); RETURN gives `EventKind.Enter` |
| `int List(int x, int y, int width, int rows)` | lines to choose from (24 at most): `EventKind.Select` |
| `int Grid(int x, int y, int cols, int rows)` | cells of text, 80 x 25 at most, 4 x 7 pixels each: `EventKind.Grid` |
| `int IconAt(int x, int y, Icon icon)` | 2 columns by 7 lines: `EventKind.Click` |
| `int ScrollBar(int x, int y, int height)` | 2 columns wide, 24 lines or more: `EventKind.Scroll` |
| `void SetText(int control, string text)` | of a label, a button or a field |
| `void ListAdd(int control, string text)`, `void ListClear(int control)` | |
| `void GridPut(int control, int row, int col, string text)` | 56 characters at most a call |
| `void GridCursor(int control, int row, int col)` | row -1: none |
| `void GridMark(int control, int row)` | a row shown chosen; -1: none |
| `void GridScroll(int control, int n)` | up by `n` rows, blank ones below |
| `void GridClear(int control)` | |
| `int StyledGrid(int x, int y, int cols, int rows)` | a grid whose cells have styles; its text is UTF-8, Greek letters too. The desktop holds six grids, and this one counts for two |
| `void GridStyle(int control, int row, int col, int count, Style style)` | `count` cells from there on look like that: `Style.Plain`, `Strong` (blue), `Em` (orange), `Code` (black on orange), `Head` (yellow on blue), each also `\| Style.Line`, underlined. `GridPut` writes plain cells |
| `void Drags()` | (desk 2.31) from now on a click on a grid that is held gives `EventKind.Drag` for every cell the pointer comes to |
| `void SetScroll(int control, int top, int total, int shown)` | `shown` of `total` lines seen from `top`: the thumb |
| `void Place(int control, int x, int y, int width, int height)` | (desk 2.23) the control at another place and of another size, for a window whose size the user changed (`EventKind.Size`): a grid `width` columns by `height` rows (empty then: its text is put again), a list `width` wide with `height` rows, a scroll bar `height` lines, a button or a field `width` wide; a label or an icon only moves |
| `void Adapt()` | (desk 2.27) says that the program lays this window out for its size (`EventKind.Size`, `Place`): the desktop then makes it as wide as a desktop of fewer columns (Mode 0: 40), and as wide as it was on one with room |

| `Event` | |
|---|---|
| `EventKind Kind` | |
| `int Window`, `int Control` | |
| `int Key` | the key (`Key`), the line (`Select`), the item (`Menu`, 0: the first), the row (`Grid`), what a scroll bar asks (`Scroll`) |
| `int Column` | of a `Grid` event |
| `string Text` | of `Key` (all that was typed) and `Enter` (the field's text); `""` |
| `bool Shift` | of `Key`: SHIFT was down |

| `Picture`: a picture in a window that the program draws | |
|---|---|
| `Picture(Window window, int x, int y, int width, int height)` | `width` columns of 4 pixels, `height` lines (80 and 200 at most); it takes `width * height` bytes of the program's heap. It shows on a desktop in Mode 1, elsewhere a box does; a desktop holds two |
| `int Width`, `int Height`, `int Control` | in pixels; its number |
| `void Clear(int pen)`, `void Dot(int x, int y, int pen)`, `void Line(int x, int y, int x2, int y2, int pen)`, `void Box(int x, int y, int width, int height, int pen)` (filled), `void Frame(...)` (its edge) | in the desktop's pens: 0 yellow, 1 black, 2 orange, 3 blue, unless `~/.deskrc` says otherwise. What lies outside is left out |
| `int Pen(int x, int y)` | the pen a pixel has |
| `void Update()` | the lines that changed go to the desktop. Nothing is seen before |

| `Dialog` (static): a window that asks, in the middle of the desktop | the program waits for the answer; what happens in its other windows meanwhile is passed over |
|---|---|
| `int Show(string title, string text, params string[] buttons)` | the text (`\n` for several lines of 31 characters) and the buttons (OK if none is named): which was pressed, 0 the first, also for RETURN; -1 when the window was closed, with its box or with ESC |
| `string Input(string title, string text, string value = "")` | a line to type in: what it holds at RETURN; `null` after Cancel or when it was closed |

`EventKind`: `None`, `Click`, `Close` (the window's x: the program decides), `Key`, `Quit` (the desktop ends: the program should end), `Enter`, `Select`, `Menu`, `Grid`, `Scroll`, `Size` (desk 2.23: the user gave the window another size, `Control` columns wide and `Key` lines under its title and menus; the program may lay it out with `Place`, and one that does nothing keeps what it made), `Drag` (after `Window.Drags`: `Key` the row, `Column` the column), `Right` (desk 2.34: the right button on a grid, as `Grid`). `Scrolling`: the constants `Up` (1), `Down` (2), `PageUp` (3), `PageDown` (4), what `EventKind.Scroll` asks in `Key`; the program moves and says so with `SetScroll`.

`Icon`: `Up`, `Down`, `Left`, `Right`, `Close`, `Folder`, `File`, `Terminal`, `Notepad`, `Settings`, `Tasks`, `Info`, `Hello`, `Ok`, `Warn`, `Disk`, `Home`, `Leave`, `Window`, `Play`, `Sheet`, `Doc`, `Mail`, `Web`, `Paint`, `Music`, `Cards`, `Mine`, `Slides`, `Calendar`, `Chess`, `Zip` (8 x 7 pixels, `tools/mkicons.py`; those from `Paint` on in desk 2.34).

`sdk/desk/hellocs.cs` (`deskhellocs`) and `sdk/desk/plotcs.cs` (pictures, styles, dialogs, dragging) use all of it.

## 20. `System.Text.Json`

JSON as in .NET; the same program gives the same text there. Three ways, from the smallest program to the largest:

```csharp
using System.Text.Json;

// look something up in a text
using var doc = JsonDocument.Parse("""{ "name": "CPC", "banks": [4, 8, 32] }""");
string name = doc.RootElement.GetProperty("name").GetString();
int largest = doc.RootElement.GetProperty("banks")[2].GetInt32();

// a class of one's own, there and back
string json = JsonSerializer.Serialize(new Score { Player = "Ana", Points = 120 });
Score s = JsonSerializer.Deserialize<Score>(json);

// put together, or change
using System.Text.Json.Nodes;
JsonNode node = JsonNode.Parse(json);
node["Points"] = (int)node["Points"] + 10;
Console.WriteLine(node.ToJsonString());
```

**What it costs.** The first of the three makes a program of 23K, the second one of 27K for a class of two properties. A text that was parsed stays a text: a `JsonElement` is the text and a place in it, and each question goes through the text again, so what is wanted twice is worth a variable. 800 bytes are parsed in 0.3 s, read into twenty objects in 1.5 s and written from them in 0.9 s. A `JsonNode` is an object for every value.

| `JsonSerializer` (static) | |
|---|---|
| `string Serialize(value, options)` | also to a `Stream` (`Serialize(stream, value, options)`, `SerializeAsync`) or a `Utf8JsonWriter`; `SerializeToUtf8Bytes`, `SerializeToElement`, `SerializeToNode`. `options` can be left out everywhere |
| `T Deserialize<T>(string, options)` | also from a `Stream`, `DeserializeAsync<T>`; `JsonElement` and `JsonNode` have a `Deserialize<T>(options)` of their own. `JsonException` for a text that is no JSON or does not fit the type |

`T` is a number, a `bool`, a `char`, a `string`, an enum (a number in JSON), a `DateTime` (`"2026-12-25T18:30:00"`), a nullable one of these, `object` (written: a string, a number, a `bool`; read: a `JsonElement`), a `JsonElement`, a `JsonNode`; `byte[]` (base 64); an array, a `List`, a `HashSet`, a `Dictionary` with strings or numbers for keys; and a class, a struct or a record. Of these the public properties are written, those of the class first and then those of the class it extends, computed ones too; read are the ones with a public `set`. An object is made with the constructor that has no parameters, or with the only one there is, whose parameters are named like properties (a record's). `lcs` looks at the type and writes the code when it compiles, so the type is the one the program names: a `List<Animal>` with a `Dog` in it is written as animals, as in .NET. `[JsonPropertyName("...")]` and `[JsonIgnore]` (`using System.Text.Json.Serialization;`) are looked at.

`JsonSerializerOptions`: `WriteIndented`, `PropertyNamingPolicy` (null or `JsonNamingPolicy.CamelCase`), `PropertyNameCaseInsensitive`, `IncludeFields`; `JsonSerializerOptions.Web` has the second and the third on.

| `JsonDocument`, `JsonElement` | |
|---|---|
| `static JsonDocument Parse(string)`, `Parse(Stream)` | the whole text is looked at: `JsonException` with `LineNumber` and `BytePositionInLine` |
| `JsonElement RootElement` | |
| `JsonValueKind ValueKind` | `Object`, `Array`, `String`, `Number`, `True`, `False`, `Null`, `Undefined` |
| `JsonElement GetProperty(string)`, `bool TryGetProperty(string, out JsonElement)` | of an object: `KeyNotFoundException`. Of two members with one name the first is found (.NET takes the last) |
| `JsonElement this[int]`, `int GetArrayLength()`, `int GetPropertyCount()` | |
| `EnumerateArray()`, `EnumerateObject()` | for `foreach` and LINQ; the second gives `JsonProperty` with `Name` and `Value` |
| `GetString()`, `GetBoolean()`, `GetInt32()` and the other numbers, each also `TryGetInt32(out int)` | `InvalidOperationException` for another kind of value, `FormatException` for a number that does not fit |
| `GetRawText()`, `ToString()`, `ValueEquals(string)`, `WriteTo(Utf8JsonWriter)`, `Clone()` | |

| `JsonNode` (`JsonObject`, `JsonArray`, `JsonValue`) | |
|---|---|
| `static JsonNode Parse(string)` | null for the JSON `null` |
| `node["name"]`, `node[2]` | to read (null if there is no such member) and to set; strings, numbers and `bool` become nodes by themselves |
| `(int)node`, `(string)node` ..., `T GetValue<T>()` | the value |
| `AsObject()`, `AsArray()`, `AsValue()`, `GetValueKind()`, `DeepClone()`, `Deserialize<T>()` | |
| `ToJsonString(options)`, `ToString()` | the second on several lines, and a string without its quotes |
| `JsonObject`: `Add`, `Remove`, `ContainsKey`, `TryGetPropertyValue`, `Count`, `Clear`, `foreach` | `new JsonObject { ["a"] = 1, ["b"] = new JsonArray(1, 2) }` |
| `JsonArray`: `Add`, `Insert`, `RemoveAt`, `Count`, `Clear`, `foreach` | |
| `JsonValue`: `static Create(value)`, `bool TryGetValue<T>(out T)` | |

`Utf8JsonWriter(stream)`, `(stream, new JsonWriterOptions { Indented = true })`: `WriteStartObject`, `WriteEndObject`, `WriteStartArray`, `WriteEndArray`, `WritePropertyName`, `WriteString`, `WriteNumber`, `WriteBoolean`, `WriteNull` (each with a name) and `WriteStringValue`, `WriteNumberValue`, `WriteBooleanValue`, `WriteNullValue`, `WriteRawValue`, `Flush`, `Dispose`. It needs little memory for a large document, since what is ready goes out. It does not check that names and brackets stand where they belong (.NET does).

**Differs.** A character is a byte: `"\u00e9"` is one of the 256, others are read as `?`. The words of a `JsonException` are not .NET's, the place it names is.

### `System.Net.Http.Json`

`client.GetFromJsonAsync<T>(uri)`, `client.PostAsJsonAsync(uri, value)`, `client.PutAsJsonAsync(uri, value)`, `response.Content.ReadFromJsonAsync<T>()`, `JsonContent.Create(value)`, each with options at the end if wanted; without them `JsonSerializerOptions.Web` holds, as in .NET.
