//@ rt_core
// csrt.c - the runtime of C# programs that csc compiles: C that cc compiles.
//
// Every value is an int: a number, or the address of a string (bytes and a
// 0), an array (its words, with the length in the word before them), a
// list, a dictionary, a StringBuilder or an object (words, the first of
// which is the number of its class). csc copies into each program only the
// sections of this file it uses; a section begins with a line //@ name and
// the names of the sections it needs.
//
// Memory: rt_new takes from malloc and keeps what rt_free gives back for
// the next rt_new (malloc itself never gets anything back on LinCPC).
// Nothing collects garbage: an object lives as long as the program.
int rt_free_list;
char rt_ob[128];
int rt_on;

int rt_flush()
{
    if (rt_on)
        write(1, rt_ob, rt_on);
    rt_on = 0;
    return 0;
}

int rt_put(int s, int n)                /* bytes to the output */
{
    char *p = (char *)s;
    while (n > 0) {
        if (rt_on == 128)
            rt_flush();
        rt_ob[rt_on++] = *p++;
        n--;
    }
    return 0;
}

int rt_slen0(int s)
{
    char *p = (char *)s;
    int n = 0;
    while (p[n])
        n++;
    return n;
}

int rt_throw(int name, int msg)         /* an exception nobody catches: what .NET says, and the end */
{
    rt_flush();
    write(2, "Unhandled exception. ", 21);
    write(2, (char *)name, rt_slen0(name));
    if (msg) {
        write(2, ": ", 2);
        write(2, (char *)msg, rt_slen0(msg));
    }
    write(2, "\n", 1);
    stacktrace();                       /* "   at 0:01A3 ...": where, for where and the editor */
    exit(1);
    return 0;
}

int rt_new(int n)                       /* n bytes, zeroed: the address. A word before it says how many */
{
    int *p;
    int *q;
    int prev;
    int i;
    n = (n + 1) & 0xFFFE;
    if (n < 2)
        n = 2;
    prev = 0;
    p = (int *)rt_free_list;
    while (p) {
        if (p[-1] >= n && p[-1] <= n + 16) {
            if (prev)
                ((int *)prev)[0] = p[0];
            else
                rt_free_list = p[0];
            n = p[-1];
            break;
        }
        prev = (int)p;
        p = (int *)p[0];
    }
    if (!p) {
        q = (int *)malloc(n + 2);
        if (!q)
            rt_throw((int)"System.OutOfMemoryException", (int)"Insufficient memory to continue the execution of the program.");
        q[0] = n;
        p = q + 1;
    }
    for (i = 0; i < n / 2; i++)
        p[i] = 0;
    return (int)p;
}

int rt_free(int a)
{
    int *p = (int *)a;
    if (p) {
        p[0] = rt_free_list;
        rt_free_list = a;
    }
    return 0;
}

int rt_end(int status)                  /* the program ends */
{
    rt_flush();
    return status;
}

int rt_exit(int status)
{
    rt_flush();
    exit(status);
    return 0;
}

int rt_obj(int id, int words)           /* a new object */
{
    int o = rt_new(words * 2);
    ((int *)o)[0] = id;
    return o;
}

int rt_null()
{
    return rt_throw((int)"System.NullReferenceException", (int)"Object reference not set to an instance of an object.");
}

//@ rt_nn rt_core
int rt_nn(int o)
{
    if (!o)
        rt_null();
    return o;
}

//@ rt_newa rt_core
int rt_newa(int n)                      /* an array of n words */
{
    int a;
    if (n < 0)
        rt_throw((int)"System.OverflowException", (int)"Arithmetic operation resulted in an overflow.");
    a = rt_new(n * 2 + 2);
    ((int *)a)[0] = n;
    return a + 2;
}

//@ rt_alen rt_core
int rt_alen(int a)
{
    if (!a)
        rt_null();
    return ((int *)a)[-1];
}

//@ rt_ix rt_core
int rt_ix(int a, int i)                 /* i, if it is an index of the array */
{
    if (!a)
        rt_null();
    if (i < 0 || i >= ((int *)a)[-1])
        rt_throw((int)"System.IndexOutOfRangeException", (int)"Index was outside the bounds of the array.");
    return i;
}

//@ rt_div rt_core
int rt_div(int a, int b)
{
    if (!b)
        rt_throw((int)"System.DivideByZeroException", (int)"Attempted to divide by zero.");
    return a / b;
}

//@ rt_mod rt_core
int rt_mod(int a, int b)
{
    if (!b)
        rt_throw((int)"System.DivideByZeroException", (int)"Attempted to divide by zero.");
    return a % b;
}

//@ rt_its rt_core
int rt_its(int v)                       /* a number as a new string */
{
    char d[8];
    int n = 0;
    int s;
    unsigned u;
    char *p;
    u = v < 0 ? -v : v;                 /* (-32768 too: its unsigned negation is 32768) */
    do {
        d[n++] = '0' + u % 10;
        u = u / 10;
    } while (u);
    if (v < 0)
        d[n++] = '-';
    s = rt_new(n + 1);
    p = (char *)s;
    while (n)
        *p++ = d[--n];
    return s;
}

//@ rt_chs rt_core
int rt_chs(int c)                       /* a character as a new string */
{
    int s = rt_new(2);
    ((char *)s)[0] = c;
    return s;
}

//@ rt_bstr
int rt_bstr(int b)
{
    return b ? (int)"True" : (int)"False";
}

//@ rt_cat rt_core
int rt_cat(int a, int b, int f)         /* a + b, a new string; f: 1 free a, 2 free b afterwards */
{
    int na, nb, s;
    na = a ? rt_slen0(a) : 0;
    nb = b ? rt_slen0(b) : 0;
    s = rt_new(na + nb + 1);
    if (na)
        memcpy((char *)s, (char *)a, na);
    if (nb)
        memcpy((char *)s + na, (char *)b, nb);
    if (f & 1)
        rt_free(a);
    if (f & 2)
        rt_free(b);
    return s;
}

//@ rt_seq
int rt_seq(int a, int b)                /* string == string */
{
    char *p = (char *)a;
    char *q = (char *)b;
    if (a == b)
        return 1;
    if (!a || !b)
        return 0;
    while (*p && *p == *q) {
        p++;
        q++;
    }
    return *p == *q;
}

//@ rt_scmp
int rt_skey(int c)                      /* what a character counts as in an order of words: letters without case first */
{
    if (c >= 'A' && c <= 'Z')
        return (c + 32) * 2 + 1;
    if (c >= 'a' && c <= 'z')
        return c * 2;
    return c * 2;
}

int rt_scmp(int a, int b)               /* string.Compare, as .NET does it for plain text: a before A, A before b */
{
    char *p = (char *)a;
    char *q = (char *)b;
    int i, x, y, tie;
    if (a == b)
        return 0;
    if (!a)
        return -1;
    if (!b)
        return 1;
    tie = 0;
    for (i = 0; p[i] || q[i]; i++) {
        x = rt_skey(p[i]);
        y = rt_skey(q[i]);
        if ((x | 1) != (y | 1))
            return (x | 1) < (y | 1) ? -1 : 1;
        if (x != y && !tie)
            tie = x < y ? -1 : 1;
    }
    return tie;
}

//@ rt_slen rt_core
int rt_slen(int s)
{
    if (!s)
        rt_null();
    return rt_slen0(s);
}

//@ rt_sch rt_core
int rt_sch(int s, int i)                /* s[i] */
{
    if (!s)
        rt_null();
    if (i < 0 || i >= rt_slen0(s))
        rt_throw((int)"System.IndexOutOfRangeException", (int)"Index was outside the bounds of the array.");
    return ((char *)s)[i];
}

//@ rt_wi rt_core rt_its
int rt_wi(int v)
{
    int s = rt_its(v);
    rt_put(s, rt_slen0(s));
    rt_free(s);
    return 0;
}

//@ rt_wc rt_core
int rt_wc(int c)
{
    char b[1];
    b[0] = c;
    rt_put((int)b, 1);
    if (c == 10)
        rt_flush();
    return 0;
}

//@ rt_wb rt_core
int rt_wb(int b)
{
    if (b)
        rt_put((int)"True", 4);
    else
        rt_put((int)"False", 5);
    return 0;
}

//@ rt_ws rt_core
int rt_ws(int s, int f)                 /* a string out; f: free it then */
{
    if (s) {
        rt_put(s, rt_slen0(s));
        if (f)
            rt_free(s);
    }
    return 0;
}

//@ rt_nl rt_core
int rt_nl()
{
    rt_put((int)"\n", 1);
    rt_flush();
    return 0;
}

//@ rt_rl rt_core
int rt_rl()                             /* Console.ReadLine: a line, or null at the end */
{
    char b[256];
    char c[1];
    int n = 0;
    int got = 0;
    int s;
    rt_flush();
    while (read(0, c, 1) > 0) {
        got = 1;
        if (c[0] == 10)
            break;
        if (c[0] != 13 && n < 255)
            b[n++] = c[0];
    }
    if (!got)
        return 0;
    s = rt_new(n + 1);
    memcpy((char *)s, b, n);
    return s;
}

//@ rt_sub rt_core
int rt_sub(int s, int i, int n)         /* s.Substring(i, n); n -1: to the end */
{
    int len, r;
    if (!s)
        rt_null();
    len = rt_slen0(s);
    if (n < 0)
        n = len - i;
    if (i < 0 || n < 0 || i + n > len)
        rt_throw((int)"System.ArgumentOutOfRangeException", (int)"Index and length must refer to a location within the string. (Parameter 'length')");
    r = rt_new(n + 1);
    memcpy((char *)r, (char *)s + i, n);
    return r;
}

//@ rt_idxc rt_core
int rt_idxc(int s, int c, int from)     /* s.IndexOf(c, from) */
{
    char *p = (char *)s;
    int i;
    if (!s)
        rt_null();
    for (i = from; p[i]; i++)
        if (p[i] == c)
            return i;
    return -1;
}

//@ rt_idxs rt_core
int rt_idxs(int s, int t, int from)     /* s.IndexOf(t, from) */
{
    char *p = (char *)s;
    char *q = (char *)t;
    int i, k;
    if (!s || !t)
        rt_null();
    for (i = from; p[i] || !q[0]; i++) {
        for (k = 0; q[k] && p[i + k] == q[k]; k++)
            ;
        if (!q[k])
            return i;
        if (!p[i])
            break;
    }
    return -1;
}

//@ rt_lidxc rt_core
int rt_lidxc(int s, int c, int x)
{
    char *p = (char *)s;
    int i;
    if (!s)
        rt_null();
    for (i = rt_slen0(s) - 1; i >= 0; i--)
        if (p[i] == c)
            return i;
    return -1;
}

//@ rt_lidxs rt_core rt_idxs
int rt_lidxs(int s, int t, int x)
{
    int i = -1;
    int k = 0;
    while ((k = rt_idxs(s, t, k)) >= 0) {
        i = k;
        k++;
    }
    return i;
}

//@ rt_swew rt_core
int rt_swew(int s, int t, int end)      /* StartsWith, EndsWith */
{
    int n, m;
    if (!s || !t)
        rt_null();
    n = rt_slen0(s);
    m = rt_slen0(t);
    if (m > n)
        return 0;
    return !memcmp((char *)s + (end ? n - m : 0), (char *)t, m);
}

//@ rt_case rt_core
int rt_case(int s, int up)              /* ToUpper, ToLower */
{
    int n, r, i, c;
    char *p;
    if (!s)
        rt_null();
    n = rt_slen0(s);
    r = rt_new(n + 1);
    p = (char *)r;
    for (i = 0; i < n; i++) {
        c = ((char *)s)[i];
        if (up && c >= 'a' && c <= 'z')
            c -= 32;
        if (!up && c >= 'A' && c <= 'Z')
            c += 32;
        p[i] = c;
    }
    return r;
}

//@ rt_trim rt_core rt_sub
int rt_trim(int s, int how)             /* 1 the start, 2 the end, 3 both */
{
    char *p = (char *)s;
    int a = 0;
    int b;
    if (!s)
        rt_null();
    b = rt_slen0(s);
    if (how & 1)
        while (a < b && (p[a] == ' ' || p[a] == 9 || p[a] == 10 || p[a] == 13))
            a++;
    if (how & 2)
        while (b > a && (p[b - 1] == ' ' || p[b - 1] == 9 || p[b - 1] == 10 || p[b - 1] == 13))
            b--;
    return rt_sub(s, a, b - a);
}

//@ rt_repl rt_core rt_idxs rt_sb
int rt_repl(int s, int a, int b)        /* s.Replace(a, b) */
{
    int sb, i, k, n;
    if (!s || !a)
        rt_null();
    n = rt_slen0(a);
    if (!n)
        rt_throw((int)"System.ArgumentException", (int)"String cannot be of zero length. (Parameter 'oldValue')");
    sb = rt_sbnew();
    i = 0;
    while ((k = rt_idxs(s, a, i)) >= 0) {
        rt_sbput(sb, s + i, k - i);
        if (b)
            rt_sbput(sb, b, rt_slen0(b));
        i = k + n;
    }
    rt_sbput(sb, s + i, rt_slen0(s + i));
    return rt_sbdone(sb);
}

//@ rt_replc rt_core
int rt_replc(int s, int a, int b)
{
    int n, r, i;
    char *p;
    if (!s)
        rt_null();
    n = rt_slen0(s);
    r = rt_new(n + 1);
    p = (char *)r;
    memcpy(p, (char *)s, n);
    for (i = 0; i < n; i++)
        if (p[i] == a)
            p[i] = b;
    return r;
}

//@ rt_split rt_core rt_sub rt_newa
int rt_split(int s, int c)              /* s.Split(c): an array of strings */
{
    char *p = (char *)s;
    int n = 1;
    int i, k, a, start;
    if (!s)
        rt_null();
    for (i = 0; p[i]; i++)
        if (p[i] == c)
            n++;
    a = rt_newa(n);
    start = 0;
    k = 0;
    for (i = 0;; i++)
        if (p[i] == c || !p[i]) {
            ((int *)a)[k++] = rt_sub(s, start, i - start);
            start = i + 1;
            if (!p[i])
                break;
        }
    return a;
}

//@ rt_pad rt_core
int rt_pad(int s, int w, int c)         /* PadRight(w, c); a negative w: PadLeft */
{
    int n, r, left;
    if (!s)
        rt_null();
    n = rt_slen0(s);
    left = w < 0;
    if (left)
        w = -w;
    if (w < n)
        w = n;
    r = rt_new(w + 1);
    memset((char *)r, c, w);
    memcpy((char *)r + (left ? w - n : 0), (char *)s, n);
    return r;
}

//@ rt_align rt_core rt_pad
int rt_align(int s, int w, int f)       /* {x,5}: right; {x,-5}: left */
{
    int r = rt_pad(s ? s : (int)"", -w, ' ');
    if (f)
        rt_free(s);
    return r;
}

//@ rt_tochars rt_core rt_newa
int rt_tochars(int s)
{
    int n, a, i;
    if (!s)
        rt_null();
    n = rt_slen0(s);
    a = rt_newa(n);
    for (i = 0; i < n; i++)
        ((int *)a)[i] = ((char *)s)[i];
    return a;
}

//@ rt_fromchars rt_core
int rt_fromchars(int a)
{
    int n, s, i;
    if (!a)
        rt_null();
    n = ((int *)a)[-1];
    s = rt_new(n + 1);
    for (i = 0; i < n; i++)
        ((char *)s)[i] = ((int *)a)[i];
    return s;
}

//@ rt_strn rt_core
int rt_strn(int c, int n)               /* new string(c, n) */
{
    int s;
    if (n < 0)
        n = 0;
    s = rt_new(n + 1);
    memset((char *)s, c, n);
    return s;
}

//@ rt_sins rt_core
int rt_sins(int s, int i, int t)        /* s.Insert(i, t) */
{
    int n, m, r;
    if (!s || !t)
        rt_null();
    n = rt_slen0(s);
    m = rt_slen0(t);
    if (i < 0 || i > n)
        rt_throw((int)"System.ArgumentOutOfRangeException", (int)"Index was out of range. (Parameter 'startIndex')");
    r = rt_new(n + m + 1);
    memcpy((char *)r, (char *)s, i);
    memcpy((char *)r + i, (char *)t, m);
    memcpy((char *)r + i + m, (char *)s + i, n - i);
    return r;
}

//@ rt_srem rt_core
int rt_srem(int s, int i, int k)        /* s.Remove(i, k); k -1: to the end */
{
    int n, r;
    if (!s)
        rt_null();
    n = rt_slen0(s);
    if (k < 0)
        k = n - i;
    if (i < 0 || k < 0 || i + k > n)
        rt_throw((int)"System.ArgumentOutOfRangeException", (int)"Index and count must refer to a location within the string. (Parameter 'count')");
    r = rt_new(n - k + 1);
    memcpy((char *)r, (char *)s, i);
    memcpy((char *)r + i, (char *)s + i + k, n - i - k);
    return r;
}

//@ rt_isne
int rt_isne(int s, int white)           /* string.IsNullOrEmpty, IsNullOrWhiteSpace */
{
    char *p = (char *)s;
    if (!s || !p[0])
        return 1;
    if (!white)
        return 0;
    while (*p == ' ' || *p == 9 || *p == 10 || *p == 13)
        p++;
    return !*p;
}

//@ rt_join rt_core rt_sb rt_its
int rt_join(int sep, int a, int how)    /* string.Join; how: 1 a list, + 2 * (0 strings, 1 numbers, 2 chars, 3 bools) */
{
    int sb, n, i, v, items, t;
    if (!a)
        rt_null();
    if (how & 1) {
        n = ((int *)a)[0];
        items = ((int *)a)[2];
    } else {
        n = ((int *)a)[-1];
        items = a;
    }
    sb = rt_sbnew();
    t = how >> 1;
    for (i = 0; i < n; i++) {
        if (i && sep)
            rt_sbput(sb, sep, rt_slen0(sep));
        v = ((int *)items)[i];
        if (t == 0) {
            if (v)
                rt_sbput(sb, v, rt_slen0(v));
        } else if (t == 2)
            rt_sbaddc(sb, v);
        else if (t == 3) {
            if (v)
                rt_sbput(sb, (int)"True", 4);
            else
                rt_sbput(sb, (int)"False", 5);
        } else {
            v = rt_its(v);
            rt_sbput(sb, v, rt_slen0(v));
            rt_free(v);
        }
    }
    return rt_sbdone(sb);
}

//@ rt_tryp
int rt_tryp_big;

int rt_tryp(int s, int out)             /* int.TryParse: 1 and the number, or 0 */
{
    char *p = (char *)s;
    unsigned v = 0;
    int neg = 0;
    int any = 0;
    rt_tryp_big = 0;
    *(int *)out = 0;
    if (!s)
        return 0;
    while (*p == ' ' || *p == 9)
        p++;
    if (*p == '-' || *p == '+') {
        neg = *p == '-';
        p++;
    }
    while (*p >= '0' && *p <= '9') {
        if (v > 3276 || (v == 3276 && *p - '0' > 7 + neg))
            rt_tryp_big = 1;
        else
            v = v * 10 + *p - '0';
        p++;
        any = 1;
    }
    while (*p == ' ' || *p == 9)
        p++;
    if (!any || *p || rt_tryp_big)
        return 0;
    *(int *)out = neg ? -v : v;
    return 1;
}

//@ rt_parse rt_core rt_tryp rt_cat
int rt_parse(int s)                     /* int.Parse */
{
    int v;
    int r;
    if (!s)
        rt_throw((int)"System.ArgumentNullException", (int)"Value cannot be null. (Parameter 's')");
    r = rt_tryp(s, (int)&v);
    if (r)
        return v;
    if (rt_tryp_big)
        rt_throw((int)"System.OverflowException", (int)"Value was either too large or too small for an Int32.");
    rt_throw((int)"System.FormatException", rt_cat(rt_cat((int)"The input string '", s, 0), (int)"' was not in a correct format.", 1));
    return 0;
}

//@ rt_dpad rt_core rt_its rt_pad
int rt_dpad(int v, int digits)          /* {v:D3} */
{
    int s, r, neg = v < 0;
    if (neg) {
        s = rt_its(v);
        r = rt_pad(s + 1, -digits, '0');
        rt_free(s);
        s = rt_new(rt_slen0(r) + 2);
        ((char *)s)[0] = '-';
        memcpy((char *)s + 1, (char *)r, rt_slen0(r));
        rt_free(r);
        return s;
    }
    s = rt_its(v);
    r = rt_pad(s, -digits, '0');
    rt_free(s);
    return r;
}

//@ rt_hex rt_core
int rt_hex(int v, int digits, int up)   /* {v:X4} */
{
    char d[5];
    int n = 0;
    int s;
    unsigned u = v;
    do {
        d[n] = (u & 15) + '0';
        if (d[n] > '9')
            d[n] += up ? 7 : 39;
        n++;
        u = u >> 4;
    } while (u);
    if (digits < n)
        digits = n;
    s = rt_new(digits + 1);
    memset((char *)s, '0', digits - n);
    while (n) {
        ((char *)s)[digits - n] = d[n - 1];
        n--;
    }
    return s;
}

//@ rt_n0 rt_core rt_its
int rt_n0(int v)                        /* {v:N0}: 12,345 */
{
    int s = rt_its(v);
    int n = rt_slen0(s);
    int r, i, k, dig;
    char *p = (char *)s;
    dig = n - (v < 0);
    r = rt_new(n + dig / 3 + 1);
    k = 0;
    for (i = 0; i < n; i++) {
        ((char *)r)[k++] = p[i];
        if (p[i] != '-' && (n - 1 - i) % 3 == 0 && i < n - 1)
            ((char *)r)[k++] = ',';
    }
    rt_free(s);
    return r;
}

//@ rt_cis
int rt_cis(int c, int what)             /* char.IsDigit 1, IsLetter 2, IsLetterOrDigit 3, IsUpper 4, IsLower 5, IsWhiteSpace 6, IsPunctuation 7 */
{
    int d = c >= '0' && c <= '9';
    int u = c >= 'A' && c <= 'Z';
    int l = c >= 'a' && c <= 'z';
    if (what == 1)
        return d;
    if (what == 2)
        return u || l;
    if (what == 3)
        return u || l || d;
    if (what == 4)
        return u;
    if (what == 5)
        return l;
    if (what == 6)
        return c == ' ' || (c >= 9 && c <= 13);
    return c == '!' || c == '"' || c == '#' || c == '%' || c == '&' || c == 39 || c == '(' || c == ')' || c == '*' ||
           c == ',' || c == '-' || c == '.' || c == '/' || c == ':' || c == ';' || c == '?' || c == '@' || c == '[' ||
           c == 92 || c == ']' || c == '_' || c == '{' || c == '}';
}

//@ rt_cup
int rt_cup(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

//@ rt_clow
int rt_clow(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

//@ rt_abs rt_core
int rt_abs(int v)
{
    if (v == -32767 - 1)
        rt_throw((int)"System.OverflowException", (int)"Negating the minimum value of a twos complement number is invalid.");
    return v < 0 ? -v : v;
}

//@ rt_max
int rt_max(int a, int b)
{
    return a > b ? a : b;
}

//@ rt_min
int rt_min(int a, int b)
{
    return a < b ? a : b;
}

//@ rt_sb rt_core
int rt_sbnew()                          /* a StringBuilder: [length, room, the bytes] */
{
    int b = rt_new(6);
    ((int *)b)[1] = 16;
    ((int *)b)[2] = rt_new(17);
    return b;
}

int rt_sbput(int b, int s, int n)       /* n bytes in */
{
    int *h = (int *)b;
    int room, nb;
    if (!b)
        rt_null();
    if (h[0] + n > h[1]) {
        room = h[1] * 2;
        if (room < h[0] + n)
            room = h[0] + n;
        nb = rt_new(room + 1);
        memcpy((char *)nb, (char *)h[2], h[0]);
        rt_free(h[2]);
        h[2] = nb;
        h[1] = room;
    }
    memcpy((char *)h[2] + h[0], (char *)s, n);
    h[0] += n;
    ((char *)h[2])[h[0]] = 0;
    return b;
}

int rt_sbaddc(int b, int c)
{
    char x[1];
    x[0] = c;
    return rt_sbput(b, (int)x, 1);
}

int rt_sbdone(int b)                    /* the text, as a string; the builder goes */
{
    int s = ((int *)b)[2];
    ((char *)s)[((int *)b)[0]] = 0;
    rt_free(b);
    return s;
}

//@ rt_sbnew rt_sb
//@ rt_sbaddc rt_sb
//@ rt_sbadd rt_sb
int rt_sbadd(int b, int s, int f)       /* Append(s); f: free s then */
{
    if (s)
        rt_sbput(b, s, rt_slen0(s));
    if (f)
        rt_free(s);
    return b;
}

//@ rt_sbstr rt_sb
int rt_sbstr(int b)                     /* ToString: a copy */
{
    int s;
    if (!b)
        rt_null();
    s = rt_new(((int *)b)[0] + 1);
    memcpy((char *)s, (char *)((int *)b)[2], ((int *)b)[0]);
    return s;
}

//@ rt_sblen rt_sb
int rt_sblen(int b)
{
    if (!b)
        rt_null();
    return ((int *)b)[0];
}

//@ rt_sbch rt_sb
int rt_sbch(int b, int i)
{
    if (!b)
        rt_null();
    if (i < 0 || i >= ((int *)b)[0])
        rt_throw((int)"System.IndexOutOfRangeException", (int)"Index was outside the bounds of the array.");
    return ((char *)((int *)b)[2])[i];
}

//@ rt_list rt_core
int rt_lnew()                           /* a list: [count, room, the words] */
{
    int l = rt_new(6);
    ((int *)l)[1] = 4;
    ((int *)l)[2] = rt_new(8);
    return l;
}

int rt_lroom(int l, int n)              /* room for n more */
{
    int *h = (int *)l;
    int room, items;
    if (!l)
        rt_null();
    if (h[0] + n > h[1]) {
        room = h[1] * 2;
        if (room < h[0] + n)
            room = h[0] + n;
        items = rt_new(room * 2);
        memcpy((char *)items, (char *)h[2], h[0] * 2);
        rt_free(h[2]);
        h[2] = items;
        h[1] = room;
    }
    return l;
}

int rt_lcheck(int l, int i, int end)    /* i is an index of the list (end: or its end) */
{
    if (!l)
        rt_null();
    if (i < 0 || i > ((int *)l)[0] - !end)
        rt_throw((int)"System.ArgumentOutOfRangeException",
                 (int)"Index was out of range. Must be non-negative and less than the size of the collection. (Parameter 'index')");
    return i;
}

//@ rt_lnew rt_list
//@ rt_ladd rt_list
int rt_ladd(int l, int v)
{
    int *h;
    rt_lroom(l, 1);
    h = (int *)l;
    ((int *)h[2])[h[0]++] = v;
    return 0;
}

//@ rt_lget rt_list
int rt_lget(int l, int i)
{
    rt_lcheck(l, i, 0);
    return ((int *)((int *)l)[2])[i];
}

//@ rt_lset rt_list
int rt_lset(int l, int i, int v)
{
    rt_lcheck(l, i, 0);
    ((int *)((int *)l)[2])[i] = v;
    return v;
}

//@ rt_lcount rt_core
int rt_lcount(int l)
{
    if (!l)
        rt_null();
    return ((int *)l)[0];
}

//@ rt_lins rt_list
int rt_lins(int l, int i, int v)
{
    int *h;
    int *p;
    int k;
    rt_lcheck(l, i, 1);
    rt_lroom(l, 1);
    h = (int *)l;
    p = (int *)h[2];
    for (k = h[0]; k > i; k--)
        p[k] = p[k - 1];
    p[i] = v;
    h[0]++;
    return 0;
}

//@ rt_ldel rt_list
int rt_ldel(int l, int i)               /* RemoveAt */
{
    int *h;
    int *p;
    int k;
    rt_lcheck(l, i, 0);
    h = (int *)l;
    p = (int *)h[2];
    for (k = i; k < h[0] - 1; k++)
        p[k] = p[k + 1];
    h[0]--;
    return 0;
}

//@ rt_lclear rt_core
int rt_lclear(int l)
{
    if (!l)
        rt_null();
    ((int *)l)[0] = 0;
    return l;
}

//@ rt_lidx rt_list rt_seq
int rt_lidx(int l, int v, int str)      /* IndexOf */
{
    int *h;
    int *p;
    int i;
    if (!l)
        rt_null();
    h = (int *)l;
    p = (int *)h[2];
    for (i = 0; i < h[0]; i++)
        if (str ? rt_seq(p[i], v) : p[i] == v)
            return i;
    return -1;
}

//@ rt_lremove rt_lidx rt_ldel
int rt_lremove(int l, int v, int str)
{
    int i = rt_lidx(l, v, str);
    if (i < 0)
        return 0;
    rt_ldel(l, i);
    return 1;
}

//@ rt_sortw rt_scmp
int rt_sortw(int a, int n, int str)     /* n words from a, in order: numbers, or strings as string.Compare has them */
{
    int *p = (int *)a;
    int gap, i, k, v;
    for (gap = n / 2; gap > 0; gap = gap / 2)
        for (i = gap; i < n; i++) {
            v = p[i];
            for (k = i; k >= gap && (str ? rt_scmp(p[k - gap], v) > 0 : p[k - gap] > v); k -= gap)
                p[k] = p[k - gap];
            p[k] = v;
        }
    return 0;
}

//@ rt_lsort rt_list rt_sortw
int rt_lsort(int l, int str)
{
    if (!l)
        rt_null();
    return rt_sortw(((int *)l)[2], ((int *)l)[0], str);
}

//@ rt_revw
int rt_revw(int a, int n)
{
    int *p = (int *)a;
    int i, v;
    for (i = 0; i < n / 2; i++) {
        v = p[i];
        p[i] = p[n - 1 - i];
        p[n - 1 - i] = v;
    }
    return 0;
}

//@ rt_lrev rt_list rt_revw
int rt_lrev(int l)
{
    if (!l)
        rt_null();
    return rt_revw(((int *)l)[2], ((int *)l)[0]);
}

//@ rt_ltoarr rt_list rt_newa
int rt_ltoarr(int l)
{
    int a;
    if (!l)
        rt_null();
    a = rt_newa(((int *)l)[0]);
    memcpy((char *)a, (char *)((int *)l)[2], ((int *)l)[0] * 2);
    return a;
}

//@ rt_laddr rt_list rt_ladd
int rt_laddr(int l, int from, int list) /* AddRange of an array or a list */
{
    int n, i, items;
    if (!from)
        rt_null();
    if (list) {
        n = ((int *)from)[0];
        items = ((int *)from)[2];
    } else {
        n = ((int *)from)[-1];
        items = from;
    }
    for (i = 0; i < n; i++)
        rt_ladd(l, ((int *)items)[i]);
    return 0;
}

//@ rt_asort rt_alen rt_sortw
int rt_asort(int a, int str)
{
    return rt_sortw(a, rt_alen(a), str);
}

//@ rt_arev rt_alen rt_revw
int rt_arev(int a)
{
    return rt_revw(a, rt_alen(a));
}

//@ rt_aidx rt_alen rt_seq
int rt_aidx(int a, int v, int str)
{
    int n = rt_alen(a);
    int i;
    for (i = 0; i < n; i++)
        if (str ? rt_seq(((int *)a)[i], v) : ((int *)a)[i] == v)
            return i;
    return -1;
}

//@ rt_afill rt_alen
int rt_afill(int a, int v)
{
    int n = rt_alen(a);
    int i;
    for (i = 0; i < n; i++)
        ((int *)a)[i] = v;
    return 0;
}

//@ rt_acopy rt_alen rt_core
int rt_acopy(int a, int b, int n)
{
    if (n < 0 || n > rt_alen(a) || n > rt_alen(b))
        rt_throw((int)"System.ArgumentException", (int)"Source array was not long enough. Check the source index, length, and the array's lower bounds. (Parameter 'sourceArray')");
    memmove((char *)b, (char *)a, n * 2);
    return 0;
}

//@ rt_dict rt_core rt_seq rt_its
int rt_dnew(int str)                    /* a dictionary: [count, room, keys, values, string keys] */
{
    int d = rt_new(10);
    ((int *)d)[1] = 4;
    ((int *)d)[2] = rt_new(8);
    ((int *)d)[3] = rt_new(8);
    ((int *)d)[4] = str;
    return d;
}

int rt_dfind(int d, int k)              /* where the key is, or -1 */
{
    int *h;
    int *p;
    int i;
    if (!d)
        rt_null();
    h = (int *)d;
    p = (int *)h[2];
    if (h[4] && !k)
        rt_throw((int)"System.ArgumentNullException", (int)"Value cannot be null. (Parameter 'key')");
    for (i = 0; i < h[0]; i++)
        if (h[4] ? rt_seq(p[i], k) : p[i] == k)
            return i;
    return -1;
}

int rt_dkeytext(int d, int k)           /* the key as text, for a message */
{
    if (((int *)d)[4])
        return k;
    return rt_its(k);
}

int rt_dput(int d, int k, int v)        /* a new key */
{
    int *h = (int *)d;
    int room, a, b;
    if (h[0] == h[1]) {
        room = h[1] * 2;
        a = rt_new(room * 2);
        b = rt_new(room * 2);
        memcpy((char *)a, (char *)h[2], h[0] * 2);
        memcpy((char *)b, (char *)h[3], h[0] * 2);
        rt_free(h[2]);
        rt_free(h[3]);
        h[2] = a;
        h[3] = b;
        h[1] = room;
    }
    ((int *)h[2])[h[0]] = k;
    ((int *)h[3])[h[0]] = v;
    h[0]++;
    return v;
}

//@ rt_dnew rt_dict
//@ rt_dfind rt_dict
//@ rt_dget rt_dict rt_its rt_cat
int rt_dget(int d, int k)
{
    int i = rt_dfind(d, k);
    if (i < 0)
        rt_throw((int)"System.Collections.Generic.KeyNotFoundException",
                 rt_cat(rt_cat((int)"The given key '", rt_dkeytext(d, k), 0), (int)"' was not present in the dictionary.", 1));
    return ((int *)((int *)d)[3])[i];
}

//@ rt_dset rt_dict
int rt_dset(int d, int k, int v)
{
    int i = rt_dfind(d, k);
    if (i < 0)
        return rt_dput(d, k, v);
    ((int *)((int *)d)[3])[i] = v;
    return v;
}

//@ rt_dadd rt_dict rt_its rt_cat
int rt_dadd(int d, int k, int v)
{
    if (rt_dfind(d, k) >= 0)
        rt_throw((int)"System.ArgumentException",
                 rt_cat((int)"An item with the same key has already been added. Key: ", rt_dkeytext(d, k), 0));
    rt_dput(d, k, v);
    return 0;
}

//@ rt_dtryadd rt_dict
int rt_dtryadd(int d, int k, int v)
{
    if (rt_dfind(d, k) >= 0)
        return 0;
    rt_dput(d, k, v);
    return 1;
}

//@ rt_ddel rt_dict
int rt_ddel(int d, int k)
{
    int i = rt_dfind(d, k);
    int *h = (int *)d;
    int n;
    if (i < 0)
        return 0;
    n = h[0] - i - 1;
    memmove((char *)h[2] + i * 2, (char *)h[2] + i * 2 + 2, n * 2);
    memmove((char *)h[3] + i * 2, (char *)h[3] + i * 2 + 2, n * 2);
    h[0]--;
    return 1;
}

//@ rt_dtry rt_dict
int rt_dtry(int d, int k, int out)      /* TryGetValue */
{
    int i = rt_dfind(d, k);
    if (i < 0) {
        *(int *)out = 0;
        return 0;
    }
    *(int *)out = ((int *)((int *)d)[3])[i];
    return 1;
}

//@ rt_dlist rt_dict rt_list
int rt_dlist(int d, int keys)           /* Keys, Values: a list of them */
{
    int l = rt_lnew();
    int n;
    if (!d)
        rt_null();
    n = ((int *)d)[0];
    rt_lroom(l, n);
    memcpy((char *)((int *)l)[2], (char *)((int *)d)[keys ? 2 : 3], n * 2);
    ((int *)l)[0] = n;
    return l;
}

//@ rt_rnew rt_core
int rt_seed;

int rt_rnew(int seed)                   /* new Random(): from the clock; new Random(seed): always the same numbers */
{
    int r = rt_new(4);
    if (seed < 0)
        seed = jiffies() + (rt_seed += 12345);
    ((int *)r)[0] = seed | 1;
    ((int *)r)[1] = seed ^ 0x5A5A;
    return r;
}

int rt_rbits(int r)                     /* 15 random bits: xorshift of 32 bits in two words */
{
    unsigned a = ((int *)r)[0];
    unsigned b = ((int *)r)[1];
    unsigned t = a ^ (a << 5);
    a = b;
    b = (b ^ (b >> 1)) ^ (t ^ (t >> 3));
    ((int *)r)[0] = a;
    ((int *)r)[1] = b;
    return b & 0x7FFF;
}

//@ rt_rnext rt_rnew
int rt_rnext(int r, int lo, int hi)     /* Next(lo, hi): lo to hi - 1 */
{
    unsigned span = hi - lo;
    if (hi < lo)
        rt_throw((int)"System.ArgumentOutOfRangeException", (int)"'minValue' cannot be greater than maxValue. (Parameter 'minValue')");
    if (!span)
        return lo;
    return lo + rt_rbits(r) % span;
}

//@ rt_is
int rt_is(int o, int id)                /* o is that class, or extends it */
{
    int t;
    if (!o)
        return 0;
    t = ((int *)o)[0];
    while (t) {
        if (t == id)
            return 1;
        t = cs_base[t];
    }
    return 0;
}

//@ rt_as rt_is
int rt_as(int o, int id)
{
    return rt_is(o, id) ? o : 0;
}

//@ rt_cast rt_is rt_cat
int rt_cast(int o, int id)              /* (Class)o */
{
    if (o && !rt_is(o, id))
        rt_throw((int)"System.InvalidCastException",
                 rt_cat(rt_cat(rt_cat(rt_cat((int)"Unable to cast object of type '", cs_cname(((int *)o)[0]), 0),
                                      (int)"' to type '", 1), cs_cname(id), 1), (int)"'.", 1));
    return o;
}

//@ rt_args rt_core rt_newa
int rt_args(int argc, int argv)         /* the arguments of the program as a string[] */
{
    int a = rt_newa(argc - 1);
    int i;
    for (i = 1; i < argc; i++)
        ((int *)a)[i - 1] = ((int *)argv)[i];
    return a;
}
