// prelude.cs - the classes of .NET's library that are written in C# themselves
//
// tools/lcs.py reads this file with every program. A class of it is compiled
// into the program only when the program names it, and of its methods only
// the ones that are called (and the virtual ones), so what stands here costs
// a program nothing until it is used. A class of the program's own with the
// same name takes the place of the one here.

namespace System
{
    public interface IDisposable
    {
        void Dispose();
    }

    public class Exception
    {
        internal string cs_m;
        Exception cs_inner;

        public Exception() { }
        public Exception(string message) { cs_m = message; }
        public Exception(string message, Exception innerException) { cs_m = message; cs_inner = innerException; }

        public virtual string Message => cs_m ?? "Exception of type '" + GetType().FullName + "' was thrown.";
        public Exception InnerException => cs_inner;
        public string StackTrace => "";

        public override string ToString()
        {
            string m = Message;
            return m.Length == 0 ? GetType().FullName : GetType().FullName + ": " + m;
        }
    }

    public class SystemException : Exception
    {
        public SystemException() : base("System error.") { }
        public SystemException(string message) : base(message) { }
        public SystemException(string message, Exception innerException) : base(message, innerException) { }
    }

    public class ApplicationException : Exception
    {
        public ApplicationException() : base("Error in the application.") { }
        public ApplicationException(string message) : base(message) { }
        public ApplicationException(string message, Exception innerException) : base(message, innerException) { }
    }

    public class InvalidOperationException : SystemException
    {
        public InvalidOperationException() : base("Operation is not valid due to the current state of the object.") { }
        public InvalidOperationException(string message) : base(message) { }
        public InvalidOperationException(string message, Exception innerException) : base(message, innerException) { }
    }

    public class ObjectDisposedException : InvalidOperationException
    {
        public ObjectDisposedException(string objectName)
            : base("Cannot access a disposed object.\nObject name: '" + objectName + "'.") { }
        public ObjectDisposedException(string objectName, string message)
            : base(objectName == null ? message : message + "\nObject name: '" + objectName + "'.") { }
    }

    public class OperationCanceledException : SystemException
    {
        public OperationCanceledException() : base("The operation was canceled.") { }
        public OperationCanceledException(string message) : base(message) { }
        public OperationCanceledException(string message, Exception innerException) : base(message, innerException) { }
    }

    public class NotSupportedException : SystemException
    {
        public NotSupportedException() : base("Specified method is not supported.") { }
        public NotSupportedException(string message) : base(message) { }
        public NotSupportedException(string message, Exception innerException) : base(message, innerException) { }
    }

    public class NotImplementedException : SystemException
    {
        public NotImplementedException() : base("The method or operation is not implemented.") { }
        public NotImplementedException(string message) : base(message) { }
        public NotImplementedException(string message, Exception innerException) : base(message, innerException) { }
    }

    public class ArgumentException : SystemException
    {
        string cs_p;

        public ArgumentException() : base("Value does not fall within the expected range.") { }
        public ArgumentException(string message) : base(message) { }
        public ArgumentException(string message, string paramName) : base(message) { cs_p = paramName; }
        public ArgumentException(string message, Exception innerException) : base(message, innerException) { }

        public virtual string ParamName => cs_p;
        public override string Message => cs_p == null ? base.Message : base.Message + " (Parameter '" + cs_p + "')";
    }

    public class ArgumentNullException : ArgumentException
    {
        public ArgumentNullException() : base("Value cannot be null.") { }
        public ArgumentNullException(string paramName) : base("Value cannot be null.", paramName) { }
        public ArgumentNullException(string paramName, string message) : base(message, paramName) { }
    }

    public class ArgumentOutOfRangeException : ArgumentException
    {
        public ArgumentOutOfRangeException() : base("Specified argument was out of the range of valid values.") { }
        public ArgumentOutOfRangeException(string paramName)
            : base("Specified argument was out of the range of valid values.", paramName) { }
        public ArgumentOutOfRangeException(string paramName, string message) : base(message, paramName) { }
    }

    public class FormatException : SystemException
    {
        public FormatException() : base("One of the identified items was in an invalid format.") { }
        public FormatException(string message) : base(message) { }
        public FormatException(string message, Exception innerException) : base(message, innerException) { }
    }

    public class IndexOutOfRangeException : SystemException
    {
        public IndexOutOfRangeException() : base("Index was outside the bounds of the array.") { }
        public IndexOutOfRangeException(string message) : base(message) { }
    }

    public class InvalidCastException : SystemException
    {
        public InvalidCastException() : base("Specified cast is not valid.") { }
        public InvalidCastException(string message) : base(message) { }
    }

    public class NullReferenceException : SystemException
    {
        public NullReferenceException() : base("Object reference not set to an instance of an object.") { }
        public NullReferenceException(string message) : base(message) { }
    }

    public class ArithmeticException : SystemException
    {
        public ArithmeticException() : base("Overflow or underflow in the arithmetic operation.") { }
        public ArithmeticException(string message) : base(message) { }
    }

    public class DivideByZeroException : ArithmeticException
    {
        public DivideByZeroException() : base("Attempted to divide by zero.") { }
        public DivideByZeroException(string message) : base(message) { }
    }

    public class OverflowException : ArithmeticException
    {
        public OverflowException() : base("Arithmetic operation resulted in an overflow.") { }
        public OverflowException(string message) : base(message) { }
    }

    public class OutOfMemoryException : SystemException
    {
        public OutOfMemoryException() : base("Insufficient memory to continue the execution of the program.") { }
        public OutOfMemoryException(string message) : base(message) { }
    }

    public class TimeoutException : SystemException
    {
        public TimeoutException() : base("The operation has timed out.") { }
        public TimeoutException(string message) : base(message) { }
        public TimeoutException(string message, Exception innerException) : base(message, innerException) { }
    }

    public class UnauthorizedAccessException : SystemException
    {
        public UnauthorizedAccessException() : base("Attempted to perform an unauthorized operation.") { }
        public UnauthorizedAccessException(string message) : base(message) { }
    }

    public class UriFormatException : FormatException
    {
        public UriFormatException(string message) : base(message) { }
    }
}

namespace System.Threading.Tasks
{
    public class TaskCanceledException : OperationCanceledException
    {
        public TaskCanceledException() : base("A task was canceled.") { }
        public TaskCanceledException(string message) : base(message) { }
        public TaskCanceledException(string message, Exception innerException) : base(message, innerException) { }
    }
}

namespace System.Collections.Generic
{
    public class KeyNotFoundException : SystemException
    {
        public KeyNotFoundException() : base("The given key was not present in the dictionary.") { }
        public KeyNotFoundException(string message) : base(message) { }
    }
}

namespace System.IO
{
    public class IOException : SystemException
    {
        public IOException() : base("I/O error occurred.") { }
        public IOException(string message) : base(message) { }
        public IOException(string message, Exception innerException) : base(message, innerException) { }
    }

    public class FileNotFoundException : IOException
    {
        public FileNotFoundException() : base("Unable to find the specified file.") { }
        public FileNotFoundException(string message) : base(message) { }
    }

    public class DirectoryNotFoundException : IOException
    {
        public DirectoryNotFoundException() : base("Attempted to access a path that is not on the disk.") { }
        public DirectoryNotFoundException(string message) : base(message) { }
    }

    public class EndOfStreamException : IOException
    {
        public EndOfStreamException() : base("Attempted to read past the end of the stream.") { }
        public EndOfStreamException(string message) : base(message) { }
    }
}

// ---- delegates and the interfaces that generic code asks for ----
namespace System
{
    public delegate void Action();
    public delegate void Action<T>(T arg);
    public delegate void Action<T1, T2>(T1 arg1, T2 arg2);
    public delegate void Action<T1, T2, T3>(T1 arg1, T2 arg2, T3 arg3);
    public delegate void Action<T1, T2, T3, T4>(T1 arg1, T2 arg2, T3 arg3, T4 arg4);
    public delegate TResult Func<TResult>();
    public delegate TResult Func<T, TResult>(T arg);
    public delegate TResult Func<T1, T2, TResult>(T1 arg1, T2 arg2);
    public delegate TResult Func<T1, T2, T3, TResult>(T1 arg1, T2 arg2, T3 arg3);
    public delegate TResult Func<T1, T2, T3, T4, TResult>(T1 arg1, T2 arg2, T3 arg3, T4 arg4);
    public delegate bool Predicate<T>(T obj);
    public delegate int Comparison<T>(T x, T y);
    public delegate TOutput Converter<TInput, TOutput>(TInput input);

    public interface IComparable<T>
    {
        int CompareTo(T other);
    }

    public interface IEquatable<T>
    {
        bool Equals(T other);
    }

    // A number, a character, a bool, an enum or a string where an object is asked for (object o = 5)
    // lives in one of these. An int? is a reference to one, or null.
    public class cs_Box<T>
    {
        public T v;
        public override string ToString() => v.ToString();
        public override bool Equals(object o) => o is cs_Box<T> b && b.v.Equals(v);
        public override int GetHashCode() => v.GetHashCode();
    }

    // (1, "two"): a tuple. Its parts are Item1, Item2, ... whatever names a program gives them.
    public struct ValueTuple<T1, T2>
    {
        public T1 Item1;
        public T2 Item2;
        public override string ToString() => "(" + Item1 + ", " + Item2 + ")";
        public static bool operator ==(ValueTuple<T1, T2> a, ValueTuple<T1, T2> b) => a.Item1 == b.Item1 && a.Item2 == b.Item2;
        public static bool operator !=(ValueTuple<T1, T2> a, ValueTuple<T1, T2> b) => !(a == b);
        public int CompareTo(ValueTuple<T1, T2> other)
        {
            int c;
            c = Item1.CompareTo(other.Item1);
            if (c != 0)
                return c;
            return Item2.CompareTo(other.Item2);
        }
    }

    public struct ValueTuple<T1, T2, T3>
    {
        public T1 Item1;
        public T2 Item2;
        public T3 Item3;
        public override string ToString() => "(" + Item1 + ", " + Item2 + ", " + Item3 + ")";
        public static bool operator ==(ValueTuple<T1, T2, T3> a, ValueTuple<T1, T2, T3> b) => a.Item1 == b.Item1 && a.Item2 == b.Item2 && a.Item3 == b.Item3;
        public static bool operator !=(ValueTuple<T1, T2, T3> a, ValueTuple<T1, T2, T3> b) => !(a == b);
        public int CompareTo(ValueTuple<T1, T2, T3> other)
        {
            int c;
            c = Item1.CompareTo(other.Item1);
            if (c != 0)
                return c;
            c = Item2.CompareTo(other.Item2);
            if (c != 0)
                return c;
            return Item3.CompareTo(other.Item3);
        }
    }

    public struct ValueTuple<T1, T2, T3, T4>
    {
        public T1 Item1;
        public T2 Item2;
        public T3 Item3;
        public T4 Item4;
        public override string ToString() => "(" + Item1 + ", " + Item2 + ", " + Item3 + ", " + Item4 + ")";
        public static bool operator ==(ValueTuple<T1, T2, T3, T4> a, ValueTuple<T1, T2, T3, T4> b) => a.Item1 == b.Item1 && a.Item2 == b.Item2 && a.Item3 == b.Item3 && a.Item4 == b.Item4;
        public static bool operator !=(ValueTuple<T1, T2, T3, T4> a, ValueTuple<T1, T2, T3, T4> b) => !(a == b);
        public int CompareTo(ValueTuple<T1, T2, T3, T4> other)
        {
            int c;
            c = Item1.CompareTo(other.Item1);
            if (c != 0)
                return c;
            c = Item2.CompareTo(other.Item2);
            if (c != 0)
                return c;
            c = Item3.CompareTo(other.Item3);
            if (c != 0)
                return c;
            return Item4.CompareTo(other.Item4);
        }
    }

    public struct ValueTuple<T1, T2, T3, T4, T5>
    {
        public T1 Item1;
        public T2 Item2;
        public T3 Item3;
        public T4 Item4;
        public T5 Item5;
        public override string ToString() => "(" + Item1 + ", " + Item2 + ", " + Item3 + ", " + Item4 + ", " + Item5 + ")";
        public static bool operator ==(ValueTuple<T1, T2, T3, T4, T5> a, ValueTuple<T1, T2, T3, T4, T5> b) => a.Item1 == b.Item1 && a.Item2 == b.Item2 && a.Item3 == b.Item3 && a.Item4 == b.Item4 && a.Item5 == b.Item5;
        public static bool operator !=(ValueTuple<T1, T2, T3, T4, T5> a, ValueTuple<T1, T2, T3, T4, T5> b) => !(a == b);
        public int CompareTo(ValueTuple<T1, T2, T3, T4, T5> other)
        {
            int c;
            c = Item1.CompareTo(other.Item1);
            if (c != 0)
                return c;
            c = Item2.CompareTo(other.Item2);
            if (c != 0)
                return c;
            c = Item3.CompareTo(other.Item3);
            if (c != 0)
                return c;
            c = Item4.CompareTo(other.Item4);
            if (c != 0)
                return c;
            return Item5.CompareTo(other.Item5);
        }
    }

    public enum StringComparison
    {
        CurrentCulture, CurrentCultureIgnoreCase, InvariantCulture, InvariantCultureIgnoreCase, Ordinal, OrdinalIgnoreCase
    }
}

// ---- collections: written in C#, compiled anew for the types each program uses them with ----
namespace System.Collections.Generic
{
    public class KeyValuePair<TKey, TValue>
    {
        public TKey Key { get; }
        public TValue Value { get; }
        public KeyValuePair(TKey key, TValue value) { Key = key; Value = value; }
        public override string ToString() => "[" + Key + ", " + Value + "]";
    }

    // What Dictionary and HashSet do with their chains: where a key is (or -1), an entry into its chain, all
    // entries into new buckets. For int and string keys in C with 16-bit numbers (csrt.cpp: cs_hfindi ...),
    // where C# works with 32-bit ones; lcs picks the Find for the type of the keys and compiles only that one.
    static class cs_Hash
    {
        [DllImport("libc")] static extern int cs_hfindi(short[] buckets, short[] hashes, short[] nexts, int[] keys, int key);
        [DllImport("libc")] static extern int cs_hfinds(short[] buckets, short[] hashes, short[] nexts, string[] keys, string key, short h);
        [DllImport("libc")] public static extern void cs_hlink(short[] buckets, short[] hashes, short[] nexts, short i, short h);
        [DllImport("libc")] public static extern void cs_hrehash(short[] buckets, short[] hashes, short[] nexts, short count);
        public static int Find<K>(short[] buckets, short[] hashes, short[] nexts, K[] keys, K key)
        {
            short h = (short)key.GetHashCode();
            int i = buckets[h & (buckets.Length - 1)] - 1;
            while (i >= 0)
            {
                if (hashes[i] == h && keys[i].Equals(key))
                    return i;
                i = nexts[i];
            }
            return -1;
        }
        public static int Find(short[] buckets, short[] hashes, short[] nexts, int[] keys, int key) =>
            cs_hfindi(buckets, hashes, nexts, keys, key);
        public static int Find(short[] buckets, short[] hashes, short[] nexts, string[] keys, string key) =>
            cs_hfinds(buckets, hashes, nexts, keys, key, (short)key.GetHashCode());
    }

    // A dictionary as .NET builds it: the entries stand in the order they were added, a removed entry's
    // place is taken by the next one added (the last freed first), and that is the order foreach sees.
    public class Dictionary<TKey, TValue>
    {
        short[] buckets;                  // per bucket: the index of its first entry + 1 (0: none)
        short[] hashes;
        short[] nexts;                    // the next entry of the chain, -1 at its end; of a free entry: -3 - the next free one
        TKey[] keys;
        TValue[] vals;
        int count;                      // entries in use or freed
        int freeList = -1;
        int freeCount;

        public Dictionary() { }
        public Dictionary(int capacity) { }

        public int Count => count - freeCount;

        int Find(TKey key) => buckets == null ? -1 : cs_Hash.Find(buckets, hashes, nexts, keys, key);

        void Grow()
        {
            int n = keys == null ? 4 : keys.Length * 2;
            var nk = new TKey[n];
            var nv = new TValue[n];
            var nh = new short[n];
            var nn = new short[n];
            for (int i = 0; i < count; i++)
            {
                nk[i] = keys[i];
                nv[i] = vals[i];
                nh[i] = hashes[i];
            }
            keys = nk;
            vals = nv;
            hashes = nh;
            nexts = nn;
            buckets = new short[n];
            cs_Hash.cs_hrehash(buckets, nh, nn, (short)count);
        }

        void Put(TKey key, TValue value, bool add)
        {
            int i = Find(key);
            if (i >= 0)
            {
                if (add)
                    throw new ArgumentException("An item with the same key has already been added. Key: " + key);
                vals[i] = value;
                return;
            }
            if (freeCount > 0)
            {
                i = freeList;
                freeList = -3 - nexts[i];
                freeCount--;
            }
            else
            {
                if (keys == null || count == keys.Length)
                    Grow();
                i = count++;
            }
            keys[i] = key;
            vals[i] = value;
            cs_Hash.cs_hlink(buckets, hashes, nexts, (short)i, (short)key.GetHashCode());
        }

        public void Add(TKey key, TValue value) { Put(key, value, true); }

        public bool TryAdd(TKey key, TValue value)
        {
            if (Find(key) >= 0)
                return false;
            Put(key, value, false);
            return true;
        }

        public TValue this[TKey key]
        {
            get
            {
                int i = Find(key);
                if (i < 0)
                    throw new KeyNotFoundException("The given key '" + key + "' was not present in the dictionary.");
                return vals[i];
            }
            set { Put(key, value, false); }
        }

        public bool ContainsKey(TKey key) => Find(key) >= 0;

        public bool TryGetValue(TKey key, out TValue value)
        {
            int i = Find(key);
            if (i < 0)
            {
                value = default(TValue);
                return false;
            }
            value = vals[i];
            return true;
        }

        public TValue GetValueOrDefault(TKey key)
        {
            int i = Find(key);
            return i < 0 ? default(TValue) : vals[i];
        }

        public TValue GetValueOrDefault(TKey key, TValue defaultValue)
        {
            int i = Find(key);
            return i < 0 ? defaultValue : vals[i];
        }

        public bool Remove(TKey key)
        {
            if (buckets == null)
                return false;
            short h = (short)key.GetHashCode();
            int b = h & (buckets.Length - 1);
            int last = -1;
            int i = buckets[b] - 1;
            while (i >= 0)
            {
                if (hashes[i] == h && keys[i].Equals(key))
                {
                    if (last < 0)
                        buckets[b] = (short)(nexts[i] + 1);
                    else
                        nexts[last] = nexts[i];
                    nexts[i] = (short)(-3 - freeList);
                    keys[i] = default(TKey);
                    vals[i] = default(TValue);
                    freeList = i;
                    freeCount++;
                    return true;
                }
                last = i;
                i = nexts[i];
            }
            return false;
        }

        public void Clear()
        {
            buckets = null;
            keys = null;
            vals = null;
            hashes = null;
            nexts = null;
            count = 0;
            freeList = -1;
            freeCount = 0;
        }

        public bool ContainsValue(TValue value)
        {
            for (int i = cs_next(-1); i >= 0; i = cs_next(i))
                if (vals[i] == value)
                    return true;
            return false;
        }

        public List<TKey> Keys
        {
            get
            {
                var l = new List<TKey>();
                for (int i = cs_next(-1); i >= 0; i = cs_next(i))
                    l.Add(keys[i]);
                return l;
            }
        }

        public List<TValue> Values
        {
            get
            {
                var l = new List<TValue>();
                for (int i = cs_next(-1); i >= 0; i = cs_next(i))
                    l.Add(vals[i]);
                return l;
            }
        }

        // what foreach asks: the entry after entry i (-1: the first), and entry i itself
        public int cs_next(int i)
        {
            i++;
            while (i < count && nexts[i] < -1)
                i++;
            return i < count ? i : -1;
        }

        public KeyValuePair<TKey, TValue> cs_item(int i) => new KeyValuePair<TKey, TValue>(keys[i], vals[i]);
    }

    public class HashSet<T>
    {
        short[] buckets;
        short[] hashes;
        short[] nexts;
        T[] keys;
        int count;
        int freeList = -1;
        int freeCount;

        public HashSet() { }

        public HashSet(IEnumerable<T> items)
        {
            foreach (var x in items)
                Add(x);
        }

        public int Count => count - freeCount;

        int Find(T key) => buckets == null ? -1 : cs_Hash.Find(buckets, hashes, nexts, keys, key);

        void Grow()
        {
            int n = keys == null ? 4 : keys.Length * 2;
            var nk = new T[n];
            var nh = new short[n];
            var nn = new short[n];
            for (int i = 0; i < count; i++)
            {
                nk[i] = keys[i];
                nh[i] = hashes[i];
            }
            keys = nk;
            hashes = nh;
            nexts = nn;
            buckets = new short[n];
            cs_Hash.cs_hrehash(buckets, nh, nn, (short)count);
        }

        public bool Add(T key)
        {
            int i = Find(key);
            if (i >= 0)
                return false;
            if (freeCount > 0)
            {
                i = freeList;
                freeList = -3 - nexts[i];
                freeCount--;
            }
            else
            {
                if (keys == null || count == keys.Length)
                    Grow();
                i = count++;
            }
            keys[i] = key;
            cs_Hash.cs_hlink(buckets, hashes, nexts, (short)i, (short)key.GetHashCode());
            return true;
        }

        public bool Contains(T key) => Find(key) >= 0;

        public bool Remove(T key)
        {
            if (buckets == null)
                return false;
            short h = (short)key.GetHashCode();
            int b = h & (buckets.Length - 1);
            int last = -1;
            int i = buckets[b] - 1;
            while (i >= 0)
            {
                if (hashes[i] == h && keys[i].Equals(key))
                {
                    if (last < 0)
                        buckets[b] = (short)(nexts[i] + 1);
                    else
                        nexts[last] = nexts[i];
                    nexts[i] = (short)(-3 - freeList);
                    keys[i] = default(T);
                    freeList = i;
                    freeCount++;
                    return true;
                }
                last = i;
                i = nexts[i];
            }
            return false;
        }

        public void Clear()
        {
            buckets = null;
            keys = null;
            hashes = null;
            nexts = null;
            count = 0;
            freeList = -1;
            freeCount = 0;
        }

        public void UnionWith(IEnumerable<T> other)
        {
            foreach (var x in other)
                Add(x);
        }

        public void ExceptWith(IEnumerable<T> other)
        {
            foreach (var x in other)
                Remove(x);
        }

        public void IntersectWith(IEnumerable<T> other)
        {
            var keep = new HashSet<T>();
            foreach (var x in other)
                if (Contains(x))
                    keep.Add(x);
            for (int i = cs_next(-1); i >= 0; i = cs_next(i))
                if (!keep.Contains(keys[i]))
                    Remove(keys[i]);
        }

        public bool IsSubsetOf(IEnumerable<T> other)
        {
            var all = new HashSet<T>();
            foreach (var x in other)
                all.Add(x);
            for (int i = cs_next(-1); i >= 0; i = cs_next(i))
                if (!all.Contains(keys[i]))
                    return false;
            return true;
        }

        public bool Overlaps(IEnumerable<T> other)
        {
            foreach (var x in other)
                if (Contains(x))
                    return true;
            return false;
        }

        public int cs_next(int i)
        {
            i++;
            while (i < count && nexts[i] < -1)
                i++;
            return i < count ? i : -1;
        }

        public T cs_item(int i) => keys[i];
    }

    public class Stack<T>
    {
        T[] items = new T[4];
        int n;

        public Stack() { }
        public Stack(IEnumerable<T> first)
        {
            foreach (var x in first)
                Push(x);
        }

        public int Count => n;

        public void Push(T item)
        {
            if (n == items.Length)
            {
                var bigger = new T[n * 2];
                for (int i = 0; i < n; i++)
                    bigger[i] = items[i];
                items = bigger;
            }
            items[n++] = item;
        }

        public T Pop()
        {
            if (n == 0)
                throw new InvalidOperationException("Stack empty.");
            T item = items[--n];
            items[n] = default(T);
            return item;
        }

        public T Peek()
        {
            if (n == 0)
                throw new InvalidOperationException("Stack empty.");
            return items[n - 1];
        }

        public bool TryPop(out T item)
        {
            if (n == 0)
            {
                item = default(T);
                return false;
            }
            item = items[--n];
            items[n] = default(T);
            return true;
        }

        public bool TryPeek(out T item)
        {
            if (n == 0)
            {
                item = default(T);
                return false;
            }
            item = items[n - 1];
            return true;
        }

        public bool Contains(T item)
        {
            for (int i = 0; i < n; i++)
                if (items[i] == item)
                    return true;
            return false;
        }

        public void Clear()
        {
            items = new T[4];
            n = 0;
        }

        public T[] ToArray()
        {
            var a = new T[n];
            for (int i = 0; i < n; i++)
                a[i] = items[n - 1 - i];
            return a;
        }

        // foreach goes from the top down
        public int cs_next(int i) => i + 1 < n ? i + 1 : -1;
        public T cs_item(int i) => items[n - 1 - i];
    }

    public class Queue<T>
    {
        T[] items = new T[4];
        int head;
        int n;

        public Queue() { }
        public Queue(IEnumerable<T> first)
        {
            foreach (var x in first)
                Enqueue(x);
        }

        public int Count => n;

        public void Enqueue(T item)
        {
            if (n == items.Length)
            {
                var bigger = new T[n * 2];
                for (int i = 0; i < n; i++)
                    bigger[i] = items[(head + i) & (n - 1)];
                items = bigger;
                head = 0;
            }
            items[(head + n) & (items.Length - 1)] = item;
            n++;
        }

        public T Dequeue()
        {
            if (n == 0)
                throw new InvalidOperationException("Queue empty.");
            T item = items[head];
            items[head] = default(T);
            head = (head + 1) & (items.Length - 1);
            n--;
            return item;
        }

        public T Peek()
        {
            if (n == 0)
                throw new InvalidOperationException("Queue empty.");
            return items[head];
        }

        public bool TryDequeue(out T item)
        {
            if (n == 0)
            {
                item = default(T);
                return false;
            }
            item = Dequeue();
            return true;
        }

        public bool TryPeek(out T item)
        {
            if (n == 0)
            {
                item = default(T);
                return false;
            }
            item = items[head];
            return true;
        }

        public bool Contains(T item)
        {
            for (int i = 0; i < n; i++)
                if (items[(head + i) & (items.Length - 1)] == item)
                    return true;
            return false;
        }

        public void Clear()
        {
            items = new T[4];
            head = 0;
            n = 0;
        }

        public T[] ToArray()
        {
            var a = new T[n];
            for (int i = 0; i < n; i++)
                a[i] = items[(head + i) & (items.Length - 1)];
            return a;
        }

        public int cs_next(int i) => i + 1 < n ? i + 1 : -1;
        public T cs_item(int i) => items[(head + i) & (items.Length - 1)];
    }

    // what List<T> can do beyond the runtime's own routines
    public static class ListMore
    {
        public static void AddRange<T>(this List<T> list, IEnumerable<T> items)
        {
            foreach (var x in items)
                list.Add(x);
        }

        public static void InsertRange<T>(this List<T> list, int index, IEnumerable<T> items)
        {
            foreach (var x in items)
                list.Insert(index++, x);
        }

        public static void ForEach<T>(this List<T> list, Action<T> action)
        {
            for (int i = 0; i < list.Count; i++)
                action(list[i]);
        }

        public static T Find<T>(this List<T> list, Predicate<T> match)
        {
            for (int i = 0; i < list.Count; i++)
                if (match(list[i]))
                    return list[i];
            return default(T);
        }

        public static T FindLast<T>(this List<T> list, Predicate<T> match)
        {
            for (int i = list.Count - 1; i >= 0; i--)
                if (match(list[i]))
                    return list[i];
            return default(T);
        }

        public static int FindIndex<T>(this List<T> list, Predicate<T> match)
        {
            for (int i = 0; i < list.Count; i++)
                if (match(list[i]))
                    return i;
            return -1;
        }

        public static List<T> FindAll<T>(this List<T> list, Predicate<T> match)
        {
            var r = new List<T>();
            for (int i = 0; i < list.Count; i++)
                if (match(list[i]))
                    r.Add(list[i]);
            return r;
        }

        public static bool Exists<T>(this List<T> list, Predicate<T> match)
        {
            for (int i = 0; i < list.Count; i++)
                if (match(list[i]))
                    return true;
            return false;
        }

        public static bool TrueForAll<T>(this List<T> list, Predicate<T> match)
        {
            for (int i = 0; i < list.Count; i++)
                if (!match(list[i]))
                    return false;
            return true;
        }

        public static int RemoveAll<T>(this List<T> list, Predicate<T> match)
        {
            int kept = 0, n = list.Count;
            for (int i = 0; i < n; i++)
                if (!match(list[i]))
                    list[kept++] = list[i];
            for (int i = n - 1; i >= kept; i--)
                list.RemoveAt(i);
            return n - kept;
        }

        public static List<T> GetRange<T>(this List<T> list, int index, int count)
        {
            if (index < 0 || count < 0 || index + count > list.Count)
                throw new ArgumentException("Offset and length were out of bounds for the array or count is greater than the number of elements from index to the end of the source collection.");
            var r = new List<T>();
            for (int i = 0; i < count; i++)
                r.Add(list[index + i]);
            return r;
        }

        public static void RemoveRange<T>(this List<T> list, int index, int count)
        {
            if (index < 0 || count < 0 || index + count > list.Count)
                throw new ArgumentException("Offset and length were out of bounds for the array or count is greater than the number of elements from index to the end of the source collection.");
            for (int i = 0; i < count; i++)
                list.RemoveAt(index);
        }

        public static List<R> ConvertAll<T, R>(this List<T> list, Converter<T, R> converter)
        {
            var r = new List<R>();
            for (int i = 0; i < list.Count; i++)
                r.Add(converter(list[i]));
            return r;
        }

        public static void Reverse<T>(this List<T> list)
        {
            for (int i = 0, j = list.Count - 1; i < j; i++, j--)
            {
                T t = list[i];
                list[i] = list[j];
                list[j] = t;
            }
        }

        public static void Sort<T>(this List<T> list)
        {
            var a = list.ToArray();
            Array.Sort(a);
            for (int i = 0; i < a.Length; i++)
                list[i] = a[i];
        }

        public static void Sort<T>(this List<T> list, Comparison<T> comparison)
        {
            var a = list.ToArray();
            Array.Sort(a, comparison);
            for (int i = 0; i < a.Length; i++)
                list[i] = a[i];
        }

        public static int BinarySearch<T>(this List<T> list, T item)
        {
            int lo = 0, hi = list.Count - 1;
            while (lo <= hi)
            {
                int mid = lo + ((hi - lo) >> 1);
                int c = list[mid].CompareTo(item);
                if (c == 0)
                    return mid;
                if (c < 0)
                    lo = mid + 1;
                else
                    hi = mid - 1;
            }
            return ~lo;
        }
    }
}

namespace System
{
    public static class Array
    {
        public static int IndexOf<T>(T[] array, T value)
        {
            for (int i = 0; i < array.Length; i++)
                if (array[i] == value)
                    return i;
            return -1;
        }

        public static void Reverse<T>(T[] array)
        {
            for (int i = 0, j = array.Length - 1; i < j; i++, j--)
            {
                T t = array[i];
                array[i] = array[j];
                array[j] = t;
            }
        }

        public static void Fill<T>(T[] array, T value)
        {
            for (int i = 0; i < array.Length; i++)
                array[i] = value;
        }

        public static void Fill<T>(T[] array, T value, int startIndex, int count)
        {
            if (startIndex < 0 || count < 0 || startIndex + count > array.Length)
                throw new ArgumentOutOfRangeException("startIndex");
            for (int i = startIndex; i < startIndex + count; i++)
                array[i] = value;
        }

        public static void Clear<T>(T[] array)
        {
            for (int i = 0; i < array.Length; i++)
                array[i] = default;
        }

        public static void Clear<T>(T[] array, int index, int length)
        {
            if (index < 0 || length < 0 || index + length > array.Length)
                throw new IndexOutOfRangeException();
            for (int i = index; i < index + length; i++)
                array[i] = default;
        }

        // The same for arrays of bytes, chars, shorts and ints: checked as above, then a memmove or a memset of
        // the C library (csrt.cpp: cs_amove, cs_aset) instead of an element at a time (0.15 ms each).
        [DllImport("libc")] static extern void cs_amove(byte[] s, int si, byte[] d, int di, int n);
        [DllImport("libc")] static extern void cs_amove(char[] s, int si, char[] d, int di, int n);
        [DllImport("libc")] static extern void cs_amove(short[] s, int si, short[] d, int di, int n);
        [DllImport("libc")] static extern void cs_amove(int[] s, int si, int[] d, int di, int n);
        [DllImport("libc")] static extern void cs_aset(byte[] a, int i, int n, byte v);
        [DllImport("libc")] static extern void cs_aset(char[] a, int i, int n, char v);
        [DllImport("libc")] static extern void cs_aset(short[] a, int i, int n, short v);
        [DllImport("libc")] static extern void cs_aset(int[] a, int i, int n, int v);

        static void CopyCheck(int sl, int si, int dl, int di, int length)
        {
            if (length < 0 || si < 0 || di < 0 || si + length > sl || di + length > dl)
                throw new ArgumentException("Destination array was not long enough. Check the destination index, length, and the array's lower bounds.");
        }

        static void RangeCheck(int al, int index, int length)
        {
            if (index < 0 || length < 0 || index + length > al)
                throw new IndexOutOfRangeException();
        }

        public static void Copy(byte[] source, int sourceIndex, byte[] destination, int destinationIndex, int length)
        {
            CopyCheck(source.Length, sourceIndex, destination.Length, destinationIndex, length);
            cs_amove(source, sourceIndex, destination, destinationIndex, length);
        }

        public static void Copy(char[] source, int sourceIndex, char[] destination, int destinationIndex, int length)
        {
            CopyCheck(source.Length, sourceIndex, destination.Length, destinationIndex, length);
            cs_amove(source, sourceIndex, destination, destinationIndex, length);
        }

        public static void Copy(short[] source, int sourceIndex, short[] destination, int destinationIndex, int length)
        {
            CopyCheck(source.Length, sourceIndex, destination.Length, destinationIndex, length);
            cs_amove(source, sourceIndex, destination, destinationIndex, length);
        }

        public static void Copy(int[] source, int sourceIndex, int[] destination, int destinationIndex, int length)
        {
            CopyCheck(source.Length, sourceIndex, destination.Length, destinationIndex, length);
            cs_amove(source, sourceIndex, destination, destinationIndex, length);
        }

        public static void Copy(byte[] source, byte[] destination, int length) { Copy(source, 0, destination, 0, length); }
        public static void Copy(char[] source, char[] destination, int length) { Copy(source, 0, destination, 0, length); }
        public static void Copy(short[] source, short[] destination, int length) { Copy(source, 0, destination, 0, length); }
        public static void Copy(int[] source, int[] destination, int length) { Copy(source, 0, destination, 0, length); }

        public static void Fill(byte[] array, byte value) { cs_aset(array, 0, array.Length, value); }
        public static void Fill(char[] array, char value) { cs_aset(array, 0, array.Length, value); }
        public static void Fill(short[] array, short value) { cs_aset(array, 0, array.Length, value); }
        public static void Fill(int[] array, int value) { cs_aset(array, 0, array.Length, value); }

        public static void Fill(byte[] array, byte value, int startIndex, int count)
        {
            if (startIndex < 0 || count < 0 || startIndex + count > array.Length)
                throw new ArgumentOutOfRangeException("startIndex");
            cs_aset(array, startIndex, count, value);
        }

        public static void Clear(byte[] array) { cs_aset(array, 0, array.Length, (byte)0); }
        public static void Clear(char[] array) { cs_aset(array, 0, array.Length, (char)0); }
        public static void Clear(short[] array) { cs_aset(array, 0, array.Length, (short)0); }
        public static void Clear(int[] array) { cs_aset(array, 0, array.Length, 0); }

        public static void Clear(byte[] array, int index, int length)
        {
            RangeCheck(array.Length, index, length);
            cs_aset(array, index, length, (byte)0);
        }

        public static void Clear(char[] array, int index, int length)
        {
            RangeCheck(array.Length, index, length);
            cs_aset(array, index, length, (char)0);
        }

        public static void Clear(short[] array, int index, int length)
        {
            RangeCheck(array.Length, index, length);
            cs_aset(array, index, length, (short)0);
        }

        public static void Clear(int[] array, int index, int length)
        {
            RangeCheck(array.Length, index, length);
            cs_aset(array, index, length, 0);
        }

        public static void Copy<T>(T[] source, T[] destination, int length)
        {
            if (length < 0 || length > source.Length || length > destination.Length)
                throw new ArgumentException("Destination array was not long enough. Check the destination index, length, and the array's lower bounds.");
            for (int i = 0; i < length; i++)
                destination[i] = source[i];
        }

        public static void Copy<T>(T[] source, int sourceIndex, T[] destination, int destinationIndex, int length)
        {
            if (length < 0 || sourceIndex < 0 || destinationIndex < 0 || sourceIndex + length > source.Length
                || destinationIndex + length > destination.Length)
                throw new ArgumentException("Destination array was not long enough. Check the destination index, length, and the array's lower bounds.");
            if (sourceIndex < destinationIndex)
                for (int i = length - 1; i >= 0; i--)
                    destination[destinationIndex + i] = source[sourceIndex + i];
            else
                for (int i = 0; i < length; i++)
                    destination[destinationIndex + i] = source[sourceIndex + i];
        }

        public static void Resize<T>(ref T[] array, int newSize)
        {
            var bigger = new T[newSize];
            if (array != null)
                for (int i = 0; i < array.Length && i < newSize; i++)
                    bigger[i] = array[i];
            array = bigger;
        }

        public static T[] Empty<T>() => new T[0];

        public static bool Exists<T>(T[] array, Predicate<T> match)
        {
            for (int i = 0; i < array.Length; i++)
                if (match(array[i]))
                    return true;
            return false;
        }

        public static T Find<T>(T[] array, Predicate<T> match)
        {
            for (int i = 0; i < array.Length; i++)
                if (match(array[i]))
                    return array[i];
            return default(T);
        }

        public static int FindIndex<T>(T[] array, Predicate<T> match)
        {
            for (int i = 0; i < array.Length; i++)
                if (match(array[i]))
                    return i;
            return -1;
        }

        public static void Sort<T>(T[] keys)
        {
            cs_sortn(keys);
        }

        // An array of numbers is sorted by the runtime (csrt.cpp: cs_sortq), many times faster; any other
        // as .NET does it. lcs picks the method for the type of the array when it makes Sort<T> for it (the
        // one for T[] for all the others), and compiles only that one.
        [DllImport("libc")] static extern void cs_sorti(int[] keys, short n);
        [DllImport("libc")] static extern void cs_sortu(uint[] keys, short n);
        [DllImport("libc")] static extern void cs_sorts(short[] keys, short n);
        [DllImport("libc")] static extern void cs_sortw(ushort[] keys, short n);
        [DllImport("libc")] static extern void cs_sortb(byte[] keys, short n);
        [DllImport("libc")] static extern void cs_sortb(char[] keys, short n);
        static void cs_sortn<T>(T[] keys) { cs_intro(keys, 0, keys.Length, (a, b) => a.CompareTo(b)); }
        static void cs_sortn(int[] keys) { cs_sorti(keys, (short)keys.Length); }
        static void cs_sortn(uint[] keys) { cs_sortu(keys, (short)keys.Length); }
        static void cs_sortn(short[] keys) { cs_sorts(keys, (short)keys.Length); }
        static void cs_sortn(ushort[] keys) { cs_sortw(keys, (short)keys.Length); }
        static void cs_sortn(byte[] keys) { cs_sortb(keys, (short)keys.Length); }
        static void cs_sortn(char[] keys) { cs_sortb(keys, (short)keys.Length); }

        public static void Sort<T>(T[] keys, Comparison<T> comparison)
        {
            cs_intro(keys, 0, keys.Length, comparison);
        }

        // The sort of .NET itself (introsort: quicksort with the median of three, insertion sort for
        // 16 and fewer, heapsort when it goes too deep), step for step, so that elements that
        // compare equal end up where .NET puts them.
        static void cs_intro<T>(T[] keys, int lo, int n, Comparison<T> cmp)
        {
            if (n < 2)
                return;
            int depth = 0;
            for (int k = n; k > 1; k >>= 1)
                depth++;
            cs_introsort(keys, lo, n, 2 * (depth + 1), cmp);
        }

        static void cs_swapif<T>(T[] keys, int i, int j, Comparison<T> cmp)
        {
            if (cmp(keys[i], keys[j]) > 0)
            {
                T t = keys[i];
                keys[i] = keys[j];
                keys[j] = t;
            }
        }

        static void cs_introsort<T>(T[] keys, int lo, int n, int depth, Comparison<T> cmp)
        {
            while (n > 1)
            {
                if (n <= 16)
                {
                    if (n == 2)
                    {
                        cs_swapif(keys, lo, lo + 1, cmp);
                        return;
                    }
                    if (n == 3)
                    {
                        cs_swapif(keys, lo, lo + 1, cmp);
                        cs_swapif(keys, lo, lo + 2, cmp);
                        cs_swapif(keys, lo + 1, lo + 2, cmp);
                        return;
                    }
                    for (int i = 0; i < n - 1; i++)
                    {
                        T t = keys[lo + i + 1];
                        int j = i;
                        while (j >= 0 && cmp(t, keys[lo + j]) < 0)
                        {
                            keys[lo + j + 1] = keys[lo + j];
                            j--;
                        }
                        keys[lo + j + 1] = t;
                    }
                    return;
                }
                if (depth == 0)
                {
                    cs_heapsort(keys, lo, n, cmp);
                    return;
                }
                depth--;
                int hi = n - 1;
                int middle = hi >> 1;
                cs_swapif(keys, lo, lo + middle, cmp);
                cs_swapif(keys, lo, lo + hi, cmp);
                cs_swapif(keys, lo + middle, lo + hi, cmp);
                T pivot = keys[lo + middle];
                keys[lo + middle] = keys[lo + hi - 1];
                keys[lo + hi - 1] = pivot;
                int left = 0, right = hi - 1;
                while (left < right)
                {
                    while (cmp(keys[lo + ++left], pivot) < 0)
                        ;
                    while (cmp(pivot, keys[lo + --right]) < 0)
                        ;
                    if (left >= right)
                        break;
                    T t = keys[lo + left];
                    keys[lo + left] = keys[lo + right];
                    keys[lo + right] = t;
                }
                if (left != hi - 1)
                {
                    T t = keys[lo + left];
                    keys[lo + left] = keys[lo + hi - 1];
                    keys[lo + hi - 1] = t;
                }
                cs_introsort(keys, lo + left + 1, n - (left + 1), depth, cmp);
                n = left;
            }
        }

        static void cs_downheap<T>(T[] keys, int lo, int i, int n, Comparison<T> cmp)
        {
            T d = keys[lo + i - 1];
            while (i <= n >> 1)
            {
                int child = 2 * i;
                if (child < n && cmp(keys[lo + child - 1], keys[lo + child]) < 0)
                    child++;
                if (!(cmp(d, keys[lo + child - 1]) < 0))
                    break;
                keys[lo + i - 1] = keys[lo + child - 1];
                i = child;
            }
            keys[lo + i - 1] = d;
        }

        static void cs_heapsort<T>(T[] keys, int lo, int n, Comparison<T> cmp)
        {
            for (int i = n >> 1; i >= 1; i--)
                cs_downheap(keys, lo, i, n, cmp);
            for (int i = n; i > 1; i--)
            {
                T t = keys[lo];
                keys[lo] = keys[lo + i - 1];
                keys[lo + i - 1] = t;
                cs_downheap(keys, lo, 1, i - 1, cmp);
            }
        }
    }
}

// ---- LINQ: every method does its work at once and gives a List (or what the name says) ----
namespace System.Linq
{
    // what OrderBy gives: the elements, the order they are in, and which of them are still equal
    // by all the keys so far (for ThenBy)
    public class OrderedEnumerable<T>
    {
        internal T[] items;
        internal int[] idx;
        internal int[] grp;
        internal int n;

        public int cs_next(int i) => i + 1 < n ? i + 1 : -1;
        public T cs_item(int i) => items[idx[i]];
    }

    public class Grouping<TKey, T>
    {
        public TKey Key { get; }
        internal List<T> items = new List<T>();
        public Grouping(TKey key) { Key = key; }

        public int cs_next(int i) => i + 1 < items.Count ? i + 1 : -1;
        public T cs_item(int i) => items[i];
    }

    public static class Enumerable
    {
        public static List<T> ToList<T>(this IEnumerable<T> source)
        {
            var r = new List<T>();
            foreach (var x in source)
                r.Add(x);
            return r;
        }

        public static T[] ToArray<T>(this IEnumerable<T> source)
        {
            var r = new List<T>();
            foreach (var x in source)
                r.Add(x);
            return r.ToArray();
        }

        public static List<T> Where<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            var r = new List<T>();
            foreach (var x in source)
                if (predicate(x))
                    r.Add(x);
            return r;
        }

        public static List<R> Select<T, R>(this IEnumerable<T> source, Func<T, R> selector)
        {
            var r = new List<R>();
            foreach (var x in source)
                r.Add(selector(x));
            return r;
        }

        public static List<R> Select<T, R>(this IEnumerable<T> source, Func<T, int, R> selector)
        {
            var r = new List<R>();
            int i = 0;
            foreach (var x in source)
                r.Add(selector(x, i++));
            return r;
        }

        public static List<R> SelectMany<T, R>(this IEnumerable<T> source, Func<T, IEnumerable<R>> selector)
        {
            var r = new List<R>();
            foreach (var x in source)
                foreach (var y in selector(x))
                    r.Add(y);
            return r;
        }

        public static int Count<T>(this IEnumerable<T> source)
        {
            int n = 0;
            foreach (var x in source)
                n++;
            return n;
        }

        public static int Count<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            int n = 0;
            foreach (var x in source)
                if (predicate(x))
                    n++;
            return n;
        }

        public static bool Any<T>(this IEnumerable<T> source)
        {
            foreach (var x in source)
                return true;
            return false;
        }

        public static bool Any<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            foreach (var x in source)
                if (predicate(x))
                    return true;
            return false;
        }

        public static bool All<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            foreach (var x in source)
                if (!predicate(x))
                    return false;
            return true;
        }

        public static bool Contains<T>(this IEnumerable<T> source, T value)
        {
            foreach (var x in source)
                if (x == value)
                    return true;
            return false;
        }

        public static T First<T>(this IEnumerable<T> source)
        {
            foreach (var x in source)
                return x;
            throw new InvalidOperationException("Sequence contains no elements");
        }

        public static T First<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            foreach (var x in source)
                if (predicate(x))
                    return x;
            throw new InvalidOperationException("Sequence contains no matching element");
        }

        public static T FirstOrDefault<T>(this IEnumerable<T> source)
        {
            foreach (var x in source)
                return x;
            return default(T);
        }

        public static T FirstOrDefault<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            foreach (var x in source)
                if (predicate(x))
                    return x;
            return default(T);
        }

        public static T Last<T>(this IEnumerable<T> source)
        {
            T last = default(T);
            bool any = false;
            foreach (var x in source)
            {
                last = x;
                any = true;
            }
            if (!any)
                throw new InvalidOperationException("Sequence contains no elements");
            return last;
        }

        public static T Last<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            T last = default(T);
            bool any = false;
            foreach (var x in source)
                if (predicate(x))
                {
                    last = x;
                    any = true;
                }
            if (!any)
                throw new InvalidOperationException("Sequence contains no matching element");
            return last;
        }

        public static T LastOrDefault<T>(this IEnumerable<T> source)
        {
            T last = default(T);
            foreach (var x in source)
                last = x;
            return last;
        }

        public static T LastOrDefault<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            T last = default(T);
            foreach (var x in source)
                if (predicate(x))
                    last = x;
            return last;
        }

        public static T Single<T>(this IEnumerable<T> source)
        {
            T one = default(T);
            int n = 0;
            foreach (var x in source)
            {
                one = x;
                n++;
            }
            if (n == 0)
                throw new InvalidOperationException("Sequence contains no elements");
            if (n > 1)
                throw new InvalidOperationException("Sequence contains more than one element");
            return one;
        }

        public static T Single<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            T one = default(T);
            int n = 0;
            foreach (var x in source)
                if (predicate(x))
                {
                    one = x;
                    n++;
                }
            if (n == 0)
                throw new InvalidOperationException("Sequence contains no matching element");
            if (n > 1)
                throw new InvalidOperationException("Sequence contains more than one matching element");
            return one;
        }

        public static T SingleOrDefault<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            T one = default(T);
            int n = 0;
            foreach (var x in source)
                if (predicate(x))
                {
                    one = x;
                    n++;
                }
            if (n > 1)
                throw new InvalidOperationException("Sequence contains more than one matching element");
            return one;
        }

        public static T ElementAt<T>(this IEnumerable<T> source, int index)
        {
            int i = 0;
            foreach (var x in source)
                if (i++ == index)
                    return x;
            throw new ArgumentOutOfRangeException("index");
        }

        public static T Sum<T>(this IEnumerable<T> source)
        {
            T sum = default(T);
            foreach (var x in source)
                sum += x;
            return sum;
        }

        public static R Sum<T, R>(this IEnumerable<T> source, Func<T, R> selector)
        {
            R sum = default(R);
            foreach (var x in source)
                sum += selector(x);
            return sum;
        }

        public static T Min<T>(this IEnumerable<T> source)
        {
            T best = default(T);
            bool any = false;
            foreach (var x in source)
                if (!any || x.CompareTo(best) < 0)
                {
                    best = x;
                    any = true;
                }
            if (!any)
                throw new InvalidOperationException("Sequence contains no elements");
            return best;
        }

        public static R Min<T, R>(this IEnumerable<T> source, Func<T, R> selector)
        {
            R best = default(R);
            bool any = false;
            foreach (var x in source)
            {
                R v = selector(x);
                if (!any || v.CompareTo(best) < 0)
                {
                    best = v;
                    any = true;
                }
            }
            if (!any)
                throw new InvalidOperationException("Sequence contains no elements");
            return best;
        }

        public static T Max<T>(this IEnumerable<T> source)
        {
            T best = default(T);
            bool any = false;
            foreach (var x in source)
                if (!any || x.CompareTo(best) > 0)
                {
                    best = x;
                    any = true;
                }
            if (!any)
                throw new InvalidOperationException("Sequence contains no elements");
            return best;
        }

        public static R Max<T, R>(this IEnumerable<T> source, Func<T, R> selector)
        {
            R best = default(R);
            bool any = false;
            foreach (var x in source)
            {
                R v = selector(x);
                if (!any || v.CompareTo(best) > 0)
                {
                    best = v;
                    any = true;
                }
            }
            if (!any)
                throw new InvalidOperationException("Sequence contains no elements");
            return best;
        }

        public static T MinBy<T, K>(this IEnumerable<T> source, Func<T, K> key)
        {
            T best = default(T);
            K least = default(K);
            bool any = false;
            foreach (var x in source)
            {
                K v = key(x);
                if (!any || v.CompareTo(least) < 0)
                {
                    best = x;
                    least = v;
                    any = true;
                }
            }
            if (!any)
                throw new InvalidOperationException("Sequence contains no elements");
            return best;
        }

        public static T MaxBy<T, K>(this IEnumerable<T> source, Func<T, K> key)
        {
            T best = default(T);
            K most = default(K);
            bool any = false;
            foreach (var x in source)
            {
                K v = key(x);
                if (!any || v.CompareTo(most) > 0)
                {
                    best = x;
                    most = v;
                    any = true;
                }
            }
            if (!any)
                throw new InvalidOperationException("Sequence contains no elements");
            return best;
        }

        public static double Average<T>(this IEnumerable<T> source)
        {
            double sum = 0;
            int n = 0;
            foreach (var x in source)
            {
                sum += (double)x;
                n++;
            }
            if (n == 0)
                throw new InvalidOperationException("Sequence contains no elements");
            return sum / n;
        }

        public static double Average<T, R>(this IEnumerable<T> source, Func<T, R> selector)
        {
            double sum = 0;
            int n = 0;
            foreach (var x in source)
            {
                sum += (double)selector(x);
                n++;
            }
            if (n == 0)
                throw new InvalidOperationException("Sequence contains no elements");
            return sum / n;
        }

        public static T Aggregate<T>(this IEnumerable<T> source, Func<T, T, T> func)
        {
            T acc = default(T);
            bool any = false;
            foreach (var x in source)
            {
                acc = any ? func(acc, x) : x;
                any = true;
            }
            if (!any)
                throw new InvalidOperationException("Sequence contains no elements");
            return acc;
        }

        public static A Aggregate<T, A>(this IEnumerable<T> source, A seed, Func<A, T, A> func)
        {
            A acc = seed;
            foreach (var x in source)
                acc = func(acc, x);
            return acc;
        }

        public static List<T> Take<T>(this IEnumerable<T> source, int count)
        {
            var r = new List<T>();
            if (count <= 0)
                return r;
            foreach (var x in source)
            {
                r.Add(x);
                if (--count == 0)
                    break;
            }
            return r;
        }

        public static List<T> Skip<T>(this IEnumerable<T> source, int count)
        {
            var r = new List<T>();
            foreach (var x in source)
                if (count > 0)
                    count--;
                else
                    r.Add(x);
            return r;
        }

        public static List<T> TakeWhile<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            var r = new List<T>();
            foreach (var x in source)
            {
                if (!predicate(x))
                    break;
                r.Add(x);
            }
            return r;
        }

        public static List<T> SkipWhile<T>(this IEnumerable<T> source, Func<T, bool> predicate)
        {
            var r = new List<T>();
            bool on = false;
            foreach (var x in source)
            {
                if (!on && !predicate(x))
                    on = true;
                if (on)
                    r.Add(x);
            }
            return r;
        }

        public static List<T> Reverse<T>(this IEnumerable<T> source)
        {
            var r = new List<T>();
            foreach (var x in source)
                r.Add(x);
            for (int i = 0, j = r.Count - 1; i < j; i++, j--)
            {
                T t = r[i];
                r[i] = r[j];
                r[j] = t;
            }
            return r;
        }

        public static List<T> Concat<T>(this IEnumerable<T> first, IEnumerable<T> second)
        {
            var r = new List<T>();
            foreach (var x in first)
                r.Add(x);
            foreach (var x in second)
                r.Add(x);
            return r;
        }

        public static List<T> Append<T>(this IEnumerable<T> source, T element)
        {
            var r = new List<T>();
            foreach (var x in source)
                r.Add(x);
            r.Add(element);
            return r;
        }

        public static List<T> Distinct<T>(this IEnumerable<T> source)
        {
            var seen = new HashSet<T>();
            var r = new List<T>();
            foreach (var x in source)
                if (seen.Add(x))
                    r.Add(x);
            return r;
        }

        public static List<T> Union<T>(this IEnumerable<T> first, IEnumerable<T> second)
        {
            var seen = new HashSet<T>();
            var r = new List<T>();
            foreach (var x in first)
                if (seen.Add(x))
                    r.Add(x);
            foreach (var x in second)
                if (seen.Add(x))
                    r.Add(x);
            return r;
        }

        public static List<T> Intersect<T>(this IEnumerable<T> first, IEnumerable<T> second)
        {
            var other = new HashSet<T>();
            foreach (var x in second)
                other.Add(x);
            var r = new List<T>();
            foreach (var x in first)
                if (other.Remove(x))
                    r.Add(x);
            return r;
        }

        public static List<T> Except<T>(this IEnumerable<T> first, IEnumerable<T> second)
        {
            var other = new HashSet<T>();
            foreach (var x in second)
                other.Add(x);
            var r = new List<T>();
            foreach (var x in first)
                if (other.Add(x))
                    r.Add(x);
            return r;
        }

        public static bool SequenceEqual<T>(this IEnumerable<T> first, IEnumerable<T> second)
        {
            var a = first.ToList();
            var b = second.ToList();
            if (a.Count != b.Count)
                return false;
            for (int i = 0; i < a.Count; i++)
                if (!(a[i] == b[i]))
                    return false;
            return true;
        }

        public static List<R> Zip<T, U, R>(this IEnumerable<T> first, IEnumerable<U> second, Func<T, U, R> func)
        {
            var b = second.ToList();
            var r = new List<R>();
            int i = 0;
            foreach (var x in first)
            {
                if (i == b.Count)
                    break;
                r.Add(func(x, b[i++]));
            }
            return r;
        }

        public static Dictionary<K, T> ToDictionary<T, K>(this IEnumerable<T> source, Func<T, K> key)
        {
            var d = new Dictionary<K, T>();
            foreach (var x in source)
                d.Add(key(x), x);
            return d;
        }

        public static Dictionary<K, V> ToDictionary<T, K, V>(this IEnumerable<T> source, Func<T, K> key, Func<T, V> value)
        {
            var d = new Dictionary<K, V>();
            foreach (var x in source)
                d.Add(key(x), value(x));
            return d;
        }

        public static HashSet<T> ToHashSet<T>(this IEnumerable<T> source)
        {
            var s = new HashSet<T>();
            foreach (var x in source)
                s.Add(x);
            return s;
        }

        public static List<Grouping<K, T>> GroupBy<T, K>(this IEnumerable<T> source, Func<T, K> key)
        {
            var where = new Dictionary<K, int>();
            var r = new List<Grouping<K, T>>();
            foreach (var x in source)
            {
                K k = key(x);
                int at;
                if (!where.TryGetValue(k, out at))
                {
                    at = r.Count;
                    where.Add(k, at);
                    r.Add(new Grouping<K, T>(k));
                }
                r[at].items.Add(x);
            }
            return r;
        }

        public static List<int> Range(int start, int count)
        {
            var r = new List<int>();
            for (int i = 0; i < count; i++)
                r.Add(start + i);
            return r;
        }

        public static List<T> Repeat<T>(T element, int count)
        {
            var r = new List<T>();
            for (int i = 0; i < count; i++)
                r.Add(element);
            return r;
        }

        public static List<T> Empty<T>() => new List<T>();

        public static OrderedEnumerable<T> OrderBy<T, K>(this IEnumerable<T> source, Func<T, K> key)
            => cs_order(source, key, false);

        public static OrderedEnumerable<T> OrderByDescending<T, K>(this IEnumerable<T> source, Func<T, K> key)
            => cs_order(source, key, true);

        public static OrderedEnumerable<T> Order<T>(this IEnumerable<T> source) => cs_order(source, x => x, false);

        public static OrderedEnumerable<T> OrderDescending<T>(this IEnumerable<T> source) => cs_order(source, x => x, true);

        public static OrderedEnumerable<T> ThenBy<T, K>(this OrderedEnumerable<T> source, Func<T, K> key)
        {
            cs_then(source, key, false);
            return source;
        }

        public static OrderedEnumerable<T> ThenByDescending<T, K>(this OrderedEnumerable<T> source, Func<T, K> key)
        {
            cs_then(source, key, true);
            return source;
        }

        static OrderedEnumerable<T> cs_order<T, K>(IEnumerable<T> source, Func<T, K> key, bool descending)
        {
            var o = new OrderedEnumerable<T>();
            o.items = source.ToArray();
            o.n = o.items.Length;
            o.idx = new int[o.n];
            o.grp = new int[o.n];
            for (int i = 0; i < o.n; i++)
                o.idx[i] = i;
            cs_then(o, key, descending);
            return o;
        }

        // Order by one more key: a merge sort, which leaves equal elements as they stood. The elements
        // that the keys before this one told apart stay apart (grp: the number of their group).
        static void cs_then<T, K>(OrderedEnumerable<T> o, Func<T, K> key, bool descending)
        {
            int n = o.n;
            var keys = new K[n];
            var p = new int[n];
            var q = new int[n];
            for (int i = 0; i < n; i++)
            {
                keys[i] = key(o.items[o.idx[i]]);
                p[i] = i;
            }
            int[] grp = o.grp;
            cs_merge(keys, grp, p, q, n, descending);
            var idx = new int[n];
            var g = new int[n];
            int group = 0;
            for (int i = 0; i < n; i++)
            {
                idx[i] = o.idx[p[i]];
                if (i > 0 && (grp[p[i]] != grp[p[i - 1]] || keys[p[i]].CompareTo(keys[p[i - 1]]) != 0))
                    group++;
                g[i] = group;
            }
            o.idx = idx;
            o.grp = g;
        }

        // The merges of OrderBy and ThenBy: p (an order of the elements) sorted, using q. Those of different
        // groups (grp) keep their order, those of one group go by key, the earlier first where keys are equal.
        // Keys that are numbers: in C (csrt.cpp: cs_mergeq); lcs compiles only the method for the type of keys.
        static void cs_merge<K>(K[] keys, int[] grp, int[] p, int[] q, int n, bool descending)
        {
            int[] p0 = p;
            for (int width = 1; width < n; width *= 2)
            {
                for (int lo = 0; lo < n; lo += 2 * width)
                {
                    int mid = lo + width < n ? lo + width : n;
                    int hi = lo + 2 * width < n ? lo + 2 * width : n;
                    int a = lo, b = mid, k = lo;
                    while (a < mid && b < hi)
                    {
                        int c = grp[p[b]] - grp[p[a]];
                        if (c == 0)
                        {
                            c = keys[p[b]].CompareTo(keys[p[a]]);
                            if (descending)
                                c = -c;
                        }
                        if (c < 0)
                            q[k++] = p[b++];
                        else
                            q[k++] = p[a++];
                    }
                    while (a < mid)
                        q[k++] = p[a++];
                    while (b < hi)
                        q[k++] = p[b++];
                }
                int[] t = p;
                p = q;
                q = t;
            }
            if (p != p0)
                for (int i = 0; i < n; i++)
                    p0[i] = p[i];
        }
        [DllImport("libc")] static extern void cs_mergei(int[] keys, int[] grp, int[] p, int[] q, short n, bool descending);
        [DllImport("libc")] static extern void cs_mergeu(uint[] keys, int[] grp, int[] p, int[] q, short n, bool descending);
        [DllImport("libc")] static extern void cs_merges(short[] keys, int[] grp, int[] p, int[] q, short n, bool descending);
        [DllImport("libc")] static extern void cs_mergew(ushort[] keys, int[] grp, int[] p, int[] q, short n, bool descending);
        [DllImport("libc")] static extern void cs_mergeb(byte[] keys, int[] grp, int[] p, int[] q, short n, bool descending);
        [DllImport("libc")] static extern void cs_mergeb(char[] keys, int[] grp, int[] p, int[] q, short n, bool descending);
        static void cs_merge(int[] keys, int[] grp, int[] p, int[] q, int n, bool descending) =>
            cs_mergei(keys, grp, p, q, (short)n, descending);
        static void cs_merge(uint[] keys, int[] grp, int[] p, int[] q, int n, bool descending) =>
            cs_mergeu(keys, grp, p, q, (short)n, descending);
        static void cs_merge(short[] keys, int[] grp, int[] p, int[] q, int n, bool descending) =>
            cs_merges(keys, grp, p, q, (short)n, descending);
        static void cs_merge(ushort[] keys, int[] grp, int[] p, int[] q, int n, bool descending) =>
            cs_mergew(keys, grp, p, q, (short)n, descending);
        static void cs_merge(byte[] keys, int[] grp, int[] p, int[] q, int n, bool descending) =>
            cs_mergeb(keys, grp, p, q, (short)n, descending);
        static void cs_merge(char[] keys, int[] grp, int[] p, int[] q, int n, bool descending) =>
            cs_mergeb(keys, grp, p, q, (short)n, descending);

        public static string cs_join<T>(string separator, IEnumerable<T> values)
        {
            var sb = new System.Text.StringBuilder();
            bool first = true;
            foreach (var x in values)
            {
                if (!first)
                    sb.Append(separator);
                first = false;
                sb.Append(x);
            }
            return sb.ToString();
        }
    }
}

// ---- the system: files, the console, the clock, processes ----
namespace System
{
    // The C library of LinCPC as C# sees it. In an extern method a short is C's int, an int is C's
    // long, a string or an array is a pointer, and "ref short" is an int *.
    public static class cs_C
    {
        [DllImport("libc")] public static extern short open(string path, short flags, short mode);
        [DllImport("libc")] public static extern short close(short fd);
        [DllImport("libc")] public static extern short read(short fd, char[] buffer, short count);
        [DllImport("libc")] public static extern short lseekl(short fd, int position);
        [DllImport("libc")] public static extern short cs_readat(short fd, byte[] buffer, ushort at, ushort count);
        [DllImport("libc")] public static extern short cs_writeat(short fd, byte[] buffer, ushort at, ushort count);
        [DllImport("libc")] public static extern short unlink(string path);
        [DllImport("libc")] public static extern short rename(string from, string to);
        [DllImport("libc")] public static extern short mkdir(string path, short mode);
        [DllImport("libc")] public static extern short rmdir(string path);
        [DllImport("libc")] public static extern short chdir(string path);
        [DllImport("libc")] public static extern short opendir(string path);
        [DllImport("libc")] public static extern short getpid();
        [DllImport("libc")] public static extern short spawn(string path, string args);
        [DllImport("libc")] public static extern short wait(ref short status);
        [DllImport("libc")] public static extern short kill(short pid, short signal);
        [DllImport("libc")] public static extern short gettime(byte[] time);
        [DllImport("libc")] public static extern short cs_errno();
        [DllImport("libc")] public static extern string cs_fread(string path);
        [DllImport("libc")] public static extern string cs_fullpath(string path);
        [DllImport("libc")] public static extern short cs_isdir(string path);
        [DllImport("libc")] public static extern int cs_fsize(string path);
        [DllImport("libc")] public static extern string cs_readdir(short fd);
        [DllImport("libc")] public static extern string cs_cwd();
        [DllImport("libc")] public static extern string cs_hostname();
        [DllImport("libc")] public static extern int cs_ticks();
        [DllImport("libc")] public static extern short getuid();
        [DllImport("libc")] public static extern short cs_readkey(byte mode);
        [DllImport("libc")] public static extern void cs_gotoxy(short left, short top);
        [DllImport("libc")] public static extern short cs_termsize(bool rows);
        [DllImport("libc")] public static extern string cs_pwfield(byte field);
        [DllImport("libc")] public static extern void cs_write2(short fd, string text);
        [DllImport("libc")] public static extern byte[] cs_sbytes(string s, byte most);
        [DllImport("libc")] public static extern string cs_bstr(byte[] b, ushort at, ushort n, byte most);
        [DllImport("libc")] public static extern void cs_bcopy(byte[] from, ushort at, byte[] to, ushort where, ushort n);
        [DllImport("libc")] public static extern byte[] cs_chbytes(char[] a);
        [DllImport("libc")] public static extern byte[] cs_regrow(byte[] a, ushort n);
        [DllImport("libc")] public static extern int cs_getn(byte[] b, ushort at, short n);
        [DllImport("libc")] public static extern void cs_putn(byte[] b, ushort at, int v);

        // the system said no: the exception .NET has for that
        public static void Fail(string path)
        {
            short e = cs_errno();
            string full = cs_fullpath(path);
            if (e == 2)
            {
                int cut = full.LastIndexOf('/');        // (.NET tells a missing directory from a missing file)
                if (cut > 0 && cs_isdir(full.Substring(0, cut)) != 1)
                    throw new System.IO.DirectoryNotFoundException("Could not find a part of the path '" + full + "'.");
                throw new System.IO.FileNotFoundException("Could not find file '" + full + "'.");
            }
            if (e == 13 || e == 1 || e == 21)
                throw new UnauthorizedAccessException("Access to the path '" + full + "' is denied.");
            throw new System.IO.IOException("The system refused '" + full + "' (error " + e + ").");
        }
    }

    public enum ConsoleKey
    {
        None = 0, Backspace = 8, Tab = 9, Enter = 13, Escape = 27, Spacebar = 32,
        LeftArrow = 37, UpArrow = 38, RightArrow = 39, DownArrow = 40,
        D0 = 48, D1, D2, D3, D4, D5, D6, D7, D8, D9,
        A = 65, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z
    }

    public enum ConsoleModifiers { None = 0, Alt = 1, Shift = 2, Control = 4 }

    public enum ConsoleColor
    {
        Black, DarkBlue, DarkGreen, DarkCyan, DarkRed, DarkMagenta, DarkYellow, Gray,
        DarkGray, Blue, Green, Cyan, Red, Magenta, Yellow, White
    }

    public class ConsoleKeyInfo
    {
        public char KeyChar { get; }
        public ConsoleKey Key { get; }
        public ConsoleModifiers Modifiers { get; }

        public ConsoleKeyInfo(short code)
        {
            if (code >= 256)            // a cursor key: ESC [ A, B, C, D
            {
                int k = code - 256;
                Key = k == 'A' ? ConsoleKey.UpArrow : k == 'B' ? ConsoleKey.DownArrow : k == 'C' ? ConsoleKey.RightArrow
                    : k == 'D' ? ConsoleKey.LeftArrow : ConsoleKey.None;
                return;
            }
            char c = code < 0 ? '\0' : (char)code;
            KeyChar = c == '\n' ? '\r' : c;
            if (c >= 'a' && c <= 'z')
                Key = (ConsoleKey)(c - 32);
            else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == 27 || c == 9)
                Key = (ConsoleKey)c;
            else if (c == '\n' || c == '\r')
                Key = ConsoleKey.Enter;
            else if (c == 8 || c == 127)
                Key = ConsoleKey.Backspace;
            else if (c >= 1 && c <= 26)         // CTRL and a letter (with Console.TreatControlCAsInput, CTRL+C too)
            {
                Key = (ConsoleKey)(c + 64);
                Modifiers = ConsoleModifiers.Control;
            }
            if (c >= 'A' && c <= 'Z')
                Modifiers = ConsoleModifiers.Shift;
        }
    }

    // Console's members beyond Write, WriteLine and ReadLine
    public static class cs_Console
    {
        static System.IO.TextWriter err, std;

        public static System.IO.TextWriter Error => err ??= new System.IO.TextWriter(2);
        public static System.IO.TextWriter Out => std ??= new System.IO.TextWriter(1);

        public static ConsoleKeyInfo ReadKey() => ReadKey(false);

        public static ConsoleKeyInfo ReadKey(bool intercept)
        {
            short k = cs_C.cs_readkey((byte)(ctrlc ? 3 : 1));
            if (!intercept && k >= 32 && k < 256)
                Console.Write((char)k);
            return new ConsoleKeyInfo(k);
        }

        // From the first of these two on, keys are not echoed and wait to be read, also while the program
        // sleeps or works: what a game needs. Console.ReadLine brings the lines and the echo back.
        public static bool KeyAvailable => cs_C.cs_readkey((byte)(ctrlc ? 2 : 0)) >= 0;

        static bool ctrlc;
        public static bool TreatControlCAsInput { get => ctrlc; set => ctrlc = value; }

        public static void Clear() { Console.Write("\e[2J\e[H"); }
        public static void SetCursorPosition(int left, int top) { cs_C.cs_gotoxy((short)left, (short)top); }
        public static void Beep() { Console.Write('\a'); }
        public static int WindowWidth => cs_C.cs_termsize(false);
        public static int WindowHeight => cs_C.cs_termsize(true);

        static bool shown = true;
        public static bool CursorVisible
        {
            get => shown;
            set { shown = value; Console.Write(value ? "\e[?25h" : "\e[?25l"); }
        }

        // The screen has one ink and one paper. Colours are kept as they are set, and what is written
        // comes out in inverse video where the background is the lighter of the two (black on white,
        // say): Console.BackgroundColor = ConsoleColor.White; Console.ForegroundColor = ConsoleColor.Black;
        static ConsoleColor fore = ConsoleColor.Gray, back = ConsoleColor.Black;
        static bool inverse;
        public static ConsoleColor ForegroundColor { get => fore; set { fore = value; Paint(); } }
        public static ConsoleColor BackgroundColor { get => back; set { back = value; Paint(); } }

        public static void ResetColor()
        {
            fore = ConsoleColor.Gray;
            back = ConsoleColor.Black;
            Paint();
        }

        static void Paint()
        {
            bool now = back > fore;
            if (now != inverse)
                Console.Write(now ? "\e[7m" : "\e[0m");
            inverse = now;
        }
    }

    // Environment's members beyond Exit and NewLine
    public static class cs_Environment
    {
        public static string CurrentDirectory => cs_C.cs_cwd();
        public static string MachineName => cs_C.cs_hostname();
        public static string UserName => cs_C.cs_pwfield(0) ?? cs_C.getuid().ToString();

        // LinCPC has no environment. Two of the names a program asks for can be answered all the same,
        // from the user's line in /etc/passwd: HOME and USER. For the rest: null.
        public static string GetEnvironmentVariable(string variable)
        {
            if (variable == "HOME")
                return cs_C.cs_pwfield(5);
            if (variable == "USER")
                return cs_C.cs_pwfield(0);
            return null;
        }
        public static int TickCount => cs_C.cs_ticks();
        public static long TickCount64 => cs_C.cs_ticks();
        public static int ProcessId => cs_C.getpid();
        public static int ProcessorCount => 1;
    }

    // A length of time, to the millisecond (24 days at the most).
    public struct TimeSpan
    {
        int ms;

        TimeSpan(int milliseconds) { ms = milliseconds; }

        public static TimeSpan Zero => new TimeSpan(0);
        public static TimeSpan FromMilliseconds(int value) => new TimeSpan(value);
        public static TimeSpan FromMilliseconds(double value) => new TimeSpan((int)value);
        public static TimeSpan FromSeconds(int value) => new TimeSpan(value * 1000);
        public static TimeSpan FromSeconds(double value) => new TimeSpan((int)(value * 1000));
        public static TimeSpan FromMinutes(int value) => new TimeSpan(value * 60000);
        public static TimeSpan FromHours(int value) => new TimeSpan(value * 3600000);

        public double TotalMilliseconds => ms;
        public double TotalSeconds => ms / 1000.0;
        public double TotalMinutes => ms / 60000.0;
        public int Milliseconds => ms % 1000;
        public int Seconds => ms / 1000 % 60;
        public int Minutes => ms / 60000 % 60;
        public int Hours => ms / 3600000 % 24;
        public int Days => ms / 86400000;
        public int cs_ms() { return ms; }               // (for the library: the whole of it, without a double)

        public static TimeSpan operator +(TimeSpan a, TimeSpan b) => new TimeSpan(a.ms + b.ms);
        public static TimeSpan operator -(TimeSpan a, TimeSpan b) => new TimeSpan(a.ms - b.ms);
        public static bool operator ==(TimeSpan a, TimeSpan b) => a.ms == b.ms;
        public static bool operator !=(TimeSpan a, TimeSpan b) => a.ms != b.ms;
        public static bool operator <(TimeSpan a, TimeSpan b) => a.ms < b.ms;
        public static bool operator >(TimeSpan a, TimeSpan b) => a.ms > b.ms;
        public static bool operator <=(TimeSpan a, TimeSpan b) => a.ms <= b.ms;
        public static bool operator >=(TimeSpan a, TimeSpan b) => a.ms >= b.ms;

        // as .NET writes it: 00:00:10, 00:00:01.5000000, 1.02:03:04
        public override string ToString()
        {
            int t = ms < 0 ? -ms : ms;
            string s = ms < 0 ? "-" : "";
            if (t >= 86400000)
                s += t / 86400000 + ".";
            s += (t / 3600000 % 24).ToString("D2") + ":" + (t / 60000 % 60).ToString("D2") + ":" + (t / 1000 % 60).ToString("D2");
            if (t % 1000 != 0)
                s += "." + (t % 1000).ToString("D3") + "0000";
            return s;
        }
    }

    public enum UriKind { RelativeOrAbsolute, Absolute, Relative }

    // An address of the web: http://host:port/path?query#fragment. It is kept as one text, with the
    // scheme and the host in small letters, the scheme's own port left out and the "." and ".." of
    // the path worked out, and its parts are cut from that when they are asked for. A path is taken as
    // it is written (nothing is escaped or unescaped). One that is not whole ("/top", "page?x=1":
    // UriKind.Relative) has its text and nothing else, and becomes whole behind another:
    // new Uri(baseUri, relative).
    public class Uri
    {
        string text;                    // the whole address; null: one that is not whole
        string original;
        short hostAt, hostEnd, pathAt, queryAt, fragAt;         // where its parts begin in the text
        int port;

        public Uri(string uriString) : this(uriString, UriKind.Absolute) { }

        public Uri(string uriString, UriKind uriKind)
        {
            if (uriString == null)
                throw new ArgumentNullException("uriString");
            original = uriString;
            if (uriKind == UriKind.Absolute || (uriKind == UriKind.RelativeOrAbsolute && uriString.Contains("://")))
                Take(uriString);
            else if (uriString.Contains("://"))
                throw new UriFormatException("A relative URI cannot be created because the 'uriString' parameter represents an absolute URI.");
        }

        public Uri(Uri baseUri, Uri relativeUri) : this(baseUri, relativeUri == null ? null : relativeUri.original) { }

        // an address written beside another one: "/top", "page", "../up", "?q=1", or one that is whole
        public Uri(Uri baseUri, string relativeUri)
        {
            if (baseUri == null)
                throw new ArgumentNullException("baseUri");
            if (relativeUri == null)
                throw new ArgumentNullException("relativeUri");
            if (baseUri.text == null)
                throw new ArgumentOutOfRangeException("baseUri", "A relative URI cannot be created because the 'uriString' parameter represents an absolute URI.");
            original = relativeUri;
            string front = baseUri.text.Substring(0, baseUri.pathAt);
            if (relativeUri.Contains("://"))
                Take(relativeUri);
            else if (relativeUri.StartsWith("//"))
                Take(baseUri.Scheme + ":" + relativeUri);
            else if (relativeUri.StartsWith("/"))
                Take(front + relativeUri);
            else if (relativeUri.Length == 0 || relativeUri[0] == '?' || relativeUri[0] == '#')
                Take(front + baseUri.AbsolutePath + (relativeUri.Length == 0 || relativeUri[0] == '#' ? baseUri.Query : "") + relativeUri);
            else
            {
                string path = baseUri.AbsolutePath;
                Take(front + path.Substring(0, path.LastIndexOf('/') + 1) + relativeUri);
            }
        }

        static int Standard(string scheme) => scheme == "http" ? 80 : scheme == "https" ? 443 : scheme == "ftp" ? 21 : -1;

        void Take(string s)
        {
            int at = s.IndexOf("://");
            if (at <= 0)
                throw new UriFormatException("Invalid URI: The format of the URI could not be determined.");
            string scheme = s.Substring(0, at).ToLower();
            at += 3;
            int end = at;
            while (end < s.Length && s[end] != '/' && s[end] != '?' && s[end] != '#')
                end++;
            string host = s.Substring(at, end - at);
            int who = host.LastIndexOf('@');
            string user = host.Substring(0, who + 1);           // (with its @, or nothing)
            host = host.Substring(who + 1);
            port = Standard(scheme);
            int colon = host.LastIndexOf(':');
            if (colon >= 0)
            {
                if (!int.TryParse(host.Substring(colon + 1), out port) || port < 0 || port > 65535)
                    throw new UriFormatException("Invalid URI: Invalid port specified.");
                host = host.Substring(0, colon);
            }
            if (host.Length == 0)
                throw new UriFormatException("Invalid URI: The hostname could not be parsed.");
            host = host.ToLower();
            at = end;
            while (end < s.Length && s[end] != '?' && s[end] != '#')
                end++;
            string path = Level(s.Substring(at, end - at));
            string front = scheme + "://" + user;
            string whole = front + host + (port == Standard(scheme) ? "" : ":" + port) + path + s.Substring(end);
            text = whole == s ? s : whole;                      // (as it was written, most of the time: one text, not two)
            hostAt = (short)front.Length;
            hostEnd = (short)(hostAt + host.Length);
            pathAt = (short)text.IndexOf('/', hostEnd);
            fragAt = (short)text.IndexOf('#', pathAt);
            if (fragAt < 0)
                fragAt = (short)text.Length;
            queryAt = (short)text.IndexOf('?', pathAt);
            if (queryAt < 0 || queryAt > fragAt)
                queryAt = fragAt;
        }

        // a path without its "." and ".." parts
        static string Level(string path)
        {
            if (path.Length == 0)
                return "/";
            if (!path.Contains("/."))
                return path;
            var parts = new List<string>();
            string[] all = path.Split('/');
            for (int i = 1; i < all.Length; i++)
            {
                bool last = i == all.Length - 1;
                if (all[i] == "..")
                {
                    if (parts.Count > 0)
                        parts.RemoveAt(parts.Count - 1);
                    if (last)
                        parts.Add("");
                }
                else if (all[i] == ".")
                {
                    if (last)
                        parts.Add("");
                }
                else
                    parts.Add(all[i]);
            }
            return "/" + string.Join("/", parts);
        }

        public string OriginalString => original;
        public bool IsAbsoluteUri => text != null;
        public string Scheme => text.Substring(0, text.IndexOf(':'));
        public string UserInfo => hostAt > text.IndexOf(':') + 3 ? text.Substring(text.IndexOf(':') + 3, hostAt - text.IndexOf(':') - 4) : "";
        public string Host => text.Substring(hostAt, hostEnd - hostAt);
        public int Port => port;
        public bool IsDefaultPort => port == Standard(Scheme);
        public string Authority => text.Substring(hostAt, pathAt - hostAt);
        public string AbsolutePath => text.Substring(pathAt, queryAt - pathAt);
        public string Query => text.Substring(queryAt, fragAt - queryAt);
        public string Fragment => text.Substring(fragAt);
        public string PathAndQuery => text.Substring(pathAt, fragAt - pathAt);
        public string AbsoluteUri => text;
        public override string ToString() => text ?? original;
    }

    public static class cs_bool         // bool.Parse and bool.TryParse
    {
        public static bool TryParse(string value, out bool result)
        {
            string s = value == null ? "" : value.Trim().ToLower();
            result = s == "true";
            return result || s == "false";
        }

        public static bool Parse(string value)
        {
            if (value == null)
                throw new ArgumentNullException("value");
            if (!TryParse(value, out bool result))
                throw new FormatException("String '" + value + "' was not recognized as a valid Boolean.");
            return result;
        }
    }

    // from one type to another, and bytes and numbers as text of another base
    public static class Convert
    {
        public static int ToInt32(string value) => value == null ? 0 : int.Parse(value);
        static void Out(string type) { throw new OverflowException("Value was either too large or too small for " + type + "."); }

        public static int ToInt32(double value)
        {
            if (!(value >= -2147483648.5 && value < 2147483647.5))
                Out("an Int32");
            return (int)Math.Round(value);
        }

        public static int ToInt32(bool value) => value ? 1 : 0;
        public static int ToInt32(char value) => value;
        public static int ToInt32(int value) => value;

        public static int ToInt32(long value)
        {
            if (value != (int)value)
                Out("an Int32");
            return (int)value;
        }

        public static long ToInt64(string value) => value == null ? 0 : long.Parse(value);

        public static long ToInt64(double value)
        {
            if (!(value >= -9223372036854775808.0 && value < 9223372036854775808.0))
                Out("an Int64");
            return (long)Math.Round(value);
        }

        public static long ToInt64(int value) => value;
        public static double ToDouble(string value) => value == null ? 0 : double.Parse(value);
        public static double ToDouble(int value) => value;
        public static double ToDouble(bool value) => value ? 1 : 0;
        public static decimal ToDecimal(string value) => value == null ? 0 : decimal.Parse(value);
        public static decimal ToDecimal(int value) => value;
        public static bool ToBoolean(string value) => value != null && bool.Parse(value);
        public static bool ToBoolean(int value) => value != 0;
        public static byte ToByte(string value) => value == null ? (byte)0 : byte.Parse(value);

        public static byte ToByte(int value)
        {
            if (value < 0 || value > 255)
                Out("an unsigned byte");
            return (byte)value;
        }

        public static char ToChar(int value)            // (255 here, 65535 in .NET)
        {
            if (value < 0 || value > 255)
                Out("a character");
            return (char)value;
        }

        public static string ToString(int value) => value.ToString();
        public static string ToString(double value) => value.ToString();
        public static string ToString(bool value) => value.ToString();
        public static string ToString(char value) => value.ToString();
        public static string ToString(object value) => value == null ? "" : value.ToString();

        static void Base(int b)
        {
            if (b != 2 && b != 8 && b != 10 && b != 16)
                throw new ArgumentException("Invalid Base.");
        }

        public static int ToInt32(string value, int fromBase)
        {
            Base(fromBase);
            if (value == null)
                return 0;
            if (fromBase == 10)
                return int.Parse(value);
            int i = fromBase == 16 && value.Length > 1 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X') ? 2 : 0;
            if (i == value.Length)
                throw new ArgumentOutOfRangeException("startIndex", "Index was out of range. Must be non-negative and less than the size of the collection.");
            int shift = fromBase == 16 ? 4 : fromBase == 8 ? 3 : 1;
            uint v = 0;
            while (i < value.Length)
            {
                int d = Digit(value[i++]);
                if (d >= fromBase)
                    throw new FormatException(i == 1 ? "Could not find any recognizable digits." : "Additional non-parsable characters are at the end of the string.");
                if (v >> (32 - shift) != 0)
                    Out("a UInt32");
                v = (v << shift) | (uint)d;
            }
            return (int)v;
        }

        public static byte ToByte(string value, int fromBase) => ToByte(ToInt32(value, fromBase));

        static int Digit(char c)
            => c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99;

        public static string ToString(int value, int toBase)
        {
            Base(toBase);
            if (toBase == 10)
                return value.ToString();
            int shift = toBase == 16 ? 4 : toBase == 8 ? 3 : 1;
            uint v = (uint)value;
            string s = "";
            do
            {
                s = "0123456789abcdef"[(int)(v & (uint)(toBase - 1))] + s;
                v >>= shift;
            } while (v != 0);
            return s;
        }

        const string Six = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

        public static string ToBase64String(byte[] inArray)
        {
            if (inArray == null)
                throw new ArgumentNullException("inArray");
            var sb = new System.Text.StringBuilder((inArray.Length + 2) / 3 * 4);
            for (int i = 0; i < inArray.Length; i += 3)
            {
                int left = inArray.Length - i;
                byte a = inArray[i], b = left > 1 ? inArray[i + 1] : (byte)0, c = left > 2 ? inArray[i + 2] : (byte)0;
                sb.Append(Six[a >> 2]);
                sb.Append(Six[((a & 3) << 4) | (b >> 4)]);
                sb.Append(left > 1 ? Six[((b & 15) << 2) | (c >> 6)] : '=');
                sb.Append(left > 2 ? Six[c & 63] : '=');
            }
            return sb.ToString();
        }

        public static byte[] FromBase64String(string s)
        {
            if (s == null)
                throw new ArgumentNullException("s");
            int n = 0, pad = 0;
            foreach (char c in s)
                if (c == '=')
                    pad++;
                else if (c > ' ')
                    n++;
            if ((n + pad) % 4 != 0 || pad > 2)
                NotBase64();
            var all = new byte[n * 3 / 4];
            int at = 0, bits = 0, have = 0;
            foreach (char c in s)
            {
                if (c <= ' ')
                    continue;
                if (c == '=')
                    break;
                int v = Six.IndexOf(c);
                if (v < 0)
                    NotBase64();
                bits = ((bits << 6) | v) & 0xFFFF;
                have += 6;
                if (have >= 8)
                {
                    have -= 8;
                    all[at++] = (byte)(bits >> have);
                }
            }
            if (at < all.Length)
                NotBase64();
            return all;
        }

        static void NotBase64()
        {
            throw new FormatException("The input is not a valid Base-64 string as it contains a non-base 64 character, more than two padding characters, or an illegal character among the padding characters.");
        }

        public static string ToHexString(byte[] inArray)
        {
            var sb = new System.Text.StringBuilder(inArray.Length * 2);
            foreach (byte b in inArray)
            {
                sb.Append("0123456789ABCDEF"[b >> 4]);
                sb.Append("0123456789ABCDEF"[b & 15]);
            }
            return sb.ToString();
        }

        public static byte[] FromHexString(string s)
        {
            if (s.Length % 2 != 0)
                throw new FormatException("The input is not a valid hex string as its length is not a multiple of 2.");
            var all = new byte[s.Length / 2];
            for (int i = 0; i < s.Length; i++)
            {
                int d = Digit(s[i]);
                if (d > 15)
                    throw new FormatException("The input is not a valid hex string as it contains a non-hex character.");
                all[i / 2] = (byte)(all[i / 2] << 4 | d);
            }
            return all;
        }
    }

    public class DateTime
    {
        public int Year { get; }
        public int Month { get; }
        public int Day { get; }
        public int Hour { get; }
        public int Minute { get; }
        public int Second { get; }

        public DateTime(int year, int month, int day) : this(year, month, day, 0, 0, 0) { }

        public DateTime(int year, int month, int day, int hour, int minute, int second)
        {
            Year = year;
            Month = month;
            Day = day;
            Hour = hour;
            Minute = minute;
            Second = second;
        }

        public static DateTime Now
        {
            get
            {
                var t = new byte[8];
                cs_C.gettime(t);
                return new DateTime(t[0] | (t[1] << 8), t[2], t[3], t[4], t[5], t[6]);
            }
        }

        public static DateTime UtcNow => Now;
        public static DateTime Today
        {
            get
            {
                DateTime n = Now;
                return new DateTime(n.Year, n.Month, n.Day);
            }
        }

        static string Two(int n) => n < 10 ? "0" + n : n.ToString();

        public override string ToString() => Two(Month) + "/" + Two(Day) + "/" + Year.ToString("D4") + " " + Two(Hour) + ":"
                                             + Two(Minute) + ":" + Two(Second);

        // yyyy MM dd HH mm ss and M d H m s; everything else stands as it is
        public string ToString(string format)
        {
            var sb = new System.Text.StringBuilder();
            int i = 0;
            while (i < format.Length)
            {
                char c = format[i];
                int n = 1;
                while (i + n < format.Length && format[i + n] == c)
                    n++;
                int v = c == 'y' ? Year : c == 'M' ? Month : c == 'd' ? Day : c == 'H' ? Hour : c == 'm' ? Minute
                      : c == 's' ? Second : -1;
                if (v < 0)
                    sb.Append(format.Substring(i, n));
                else if (c == 'y' && n == 2)
                    sb.Append(Two(v % 100));
                else if (n >= 2)
                    sb.Append(v.ToString().PadLeft(n, '0'));
                else
                    sb.Append(v);
                i += n;
            }
            return sb.ToString();
        }
    }

    // The generator new Random(seed) has in .NET (Knuth's subtractive one), so that a seed gives the
    // numbers it gives there. Next(n) is exact for n up to a million.
    public class Random
    {
        int[] seedArray = new int[56];
        int inext;
        int inextp = 21;
        static Random shared;

        public static Random Shared => shared ??= new Random();

        public Random() : this(cs_C.cs_ticks() * 31 + cs_C.getpid()) { }

        public Random(int seed)
        {
            int subtraction = seed == int.MinValue ? int.MaxValue : Math.Abs(seed);
            int mj = 161803398 - subtraction;
            seedArray[55] = mj;
            int mk = 1;
            int ii = 0;
            for (int i = 1; i < 55; i++)
            {
                if ((ii += 21) >= 55)
                    ii -= 55;
                seedArray[ii] = mk;
                mk = mj - mk;
                if (mk < 0)
                    mk += int.MaxValue;
                mj = seedArray[ii];
            }
            for (int k = 1; k < 5; k++)
                for (int i = 1; i < 56; i++)
                {
                    int n = i + 30;
                    if (n >= 55)
                        n -= 55;
                    seedArray[i] -= seedArray[1 + n];
                    if (seedArray[i] < 0)
                        seedArray[i] += int.MaxValue;
                }
        }

        int Sample()
        {
            if (++inext >= 56)
                inext = 1;
            if (++inextp >= 56)
                inextp = 1;
            int r = seedArray[inext] - seedArray[inextp];
            if (r == int.MaxValue)
                r--;
            if (r < 0)
                r += int.MaxValue;
            seedArray[inext] = r;
            return r;
        }

        public int Next() => Sample();

        // sample * range / int.MaxValue without dividing: int.MaxValue is 2^31 - 1, so with
        // sample * range = q * 2^31 + r the quotient is q and what (q + r) / (2^31 - 1) adds: 0, seldom more
        static int Scale(int sample, long range)
        {
            if (range < 65536)          // (the usual case: all of it fits in 32 bits)
            {
                uint m = (uint)range;
                uint a = ((uint)sample >> 16) * m, b = ((uint)sample & 0xFFFF) * m;
                uint high = a + (b >> 16);
                uint q = high >> 15, r = ((high & 0x7FFF) << 16) | (b & 0xFFFF);
                return (int)(q + r >= 2147483647u ? q + 1 : q);
            }
            long x = sample * range;
            long whole = x >> 31, rest = (x & int.MaxValue) + whole;
            while (rest >= int.MaxValue)
            {
                whole++;
                rest -= int.MaxValue;
            }
            return (int)whole;
        }

        public int Next(int maxValue)
        {
            if (maxValue < 0)
                throw new ArgumentOutOfRangeException("maxValue");
            return Scale(Sample(), maxValue);
        }

        public int Next(int minValue, int maxValue)
        {
            if (minValue > maxValue)
                throw new ArgumentOutOfRangeException("minValue");
            return Scale(Sample(), (long)maxValue - minValue) + minValue;
        }

        public double NextDouble() => Sample() * (1.0 / int.MaxValue);
    }
}

namespace System.IO
{
    public static class File
    {
        public static string ReadAllText(string path)
        {
            string s = cs_C.cs_fread(path);
            if (s == null)
                cs_C.Fail(path);
            return s;
        }

        public static string[] ReadAllLines(string path)
        {
            string s = ReadAllText(path);
            var lines = new List<string>();
            int start = 0;
            for (int i = 0; i < s.Length; i++)
                if (s[i] == '\n')
                {
                    int end = i > start && s[i - 1] == '\r' ? i - 1 : i;
                    lines.Add(s.Substring(start, end - start));
                    start = i + 1;
                }
            if (start < s.Length)
                lines.Add(s.Substring(start));
            return lines.ToArray();
        }

        static void Put(string path, string text, short flags)
        {
            short fd = cs_C.open(path, flags, 420);
            if (fd < 0)
                cs_C.Fail(path);
            cs_C.cs_write2(fd, text);
            cs_C.close(fd);
        }

        // (2: for writing, 4: made if it is not there, 8: emptied first, 16: added at its end)
        public static void WriteAllText(string path, string contents) { Put(path, contents, 14); }
        public static void AppendAllText(string path, string contents) { Put(path, contents, 22); }

        static string Joined(IEnumerable<string> lines)
        {
            var sb = new System.Text.StringBuilder();
            foreach (var l in lines)
            {
                sb.Append(l);
                sb.Append('\n');
            }
            return sb.ToString();
        }

        public static void WriteAllLines(string path, IEnumerable<string> contents) { Put(path, Joined(contents), 14); }
        public static void AppendAllLines(string path, IEnumerable<string> contents) { Put(path, Joined(contents), 22); }
        public static bool Exists(string path) => cs_C.cs_isdir(path) == 0;

        public static void Delete(string path)
        {
            if (cs_C.unlink(path) < 0 && cs_C.cs_errno() != 2)
                cs_C.Fail(path);
        }

        public static void Copy(string sourceFileName, string destFileName) { Copy(sourceFileName, destFileName, false); }

        public static void Copy(string sourceFileName, string destFileName, bool overwrite)
        {
            if (!overwrite && cs_C.cs_isdir(destFileName) >= 0)
                throw new IOException("The file '" + cs_C.cs_fullpath(destFileName) + "' already exists.");
            WriteAllText(destFileName, ReadAllText(sourceFileName));
        }

        public static void Move(string sourceFileName, string destFileName)
        {
            if (cs_C.rename(sourceFileName, destFileName) < 0)
                cs_C.Fail(sourceFileName);
        }

        public static byte[] ReadAllBytes(string path)
        {
            using var file = new FileStream(path, FileMode.Open, FileAccess.Read);
            var bytes = new byte[(int)file.Length];
            file.ReadExactly(bytes, 0, bytes.Length);
            return bytes;
        }

        public static void WriteAllBytes(string path, byte[] bytes)
        {
            if (bytes == null)
                throw new ArgumentNullException("bytes");
            using var file = new FileStream(path, FileMode.Create, FileAccess.Write);
            file.Write(bytes, 0, bytes.Length);
        }

        public static FileStream OpenRead(string path) => new FileStream(path, FileMode.Open, FileAccess.Read);
        public static FileStream OpenWrite(string path) => new FileStream(path, FileMode.OpenOrCreate, FileAccess.Write);
        public static FileStream Create(string path) => new FileStream(path, FileMode.Create, FileAccess.ReadWrite);
        public static FileStream Open(string path, FileMode mode) => new FileStream(path, mode);
        public static FileStream Open(string path, FileMode mode, FileAccess access) => new FileStream(path, mode, access);

        // (one thread: these have done their work when they come back)
        public static Task<string> ReadAllTextAsync(string path) => Task.FromResult(ReadAllText(path));
        public static Task<byte[]> ReadAllBytesAsync(string path) => Task.FromResult(ReadAllBytes(path));
        public static Task WriteAllTextAsync(string path, string contents) { WriteAllText(path, contents); return Task.CompletedTask; }
        public static Task WriteAllBytesAsync(string path, byte[] bytes) { WriteAllBytes(path, bytes); return Task.CompletedTask; }

        public static StreamReader OpenText(string path) => new StreamReader(path);
        public static StreamWriter CreateText(string path) => new StreamWriter(path);
        public static StreamWriter AppendText(string path) => new StreamWriter(path, true);
    }

    public class FileInfo
    {
        string path;
        public FileInfo(string fileName) { path = fileName; }
        public bool Exists => cs_C.cs_isdir(path) == 0;
        public long Length
        {
            get
            {
                int n = cs_C.cs_fsize(path);
                if (n < 0)
                    cs_C.Fail(path);
                return n;
            }
        }
        public string Name => Path.GetFileName(path);
        public string FullName => cs_C.cs_fullpath(path);
    }

    public static class Directory
    {
        public static bool Exists(string path) => cs_C.cs_isdir(path) == 1;

        public static void CreateDirectory(string path)
        {
            if (cs_C.cs_isdir(path) != 1 && cs_C.mkdir(path, 493) < 0)
                cs_C.Fail(path);
        }

        public static void Delete(string path)
        {
            if (cs_C.rmdir(path) < 0)
                cs_C.Fail(path);
        }

        static string[] Entries(string path, short kind)
        {
            short fd = cs_C.opendir(path);
            if (fd < 0)
                throw new DirectoryNotFoundException("Could not find a part of the path '" + cs_C.cs_fullpath(path) + "'.");
            var names = new List<string>();
            string name;
            while ((name = cs_C.cs_readdir(fd)) != null)
            {
                if (name == "." || name == "..")
                    continue;
                string full = path.EndsWith("/") ? path + name : path + "/" + name;
                if (kind < 0 || cs_C.cs_isdir(full) == kind)
                    names.Add(full);
            }
            cs_C.close(fd);
            return names.ToArray();
        }

        public static string[] GetFiles(string path) => Entries(path, 0);
        public static string[] GetDirectories(string path) => Entries(path, 1);
        public static string[] GetFileSystemEntries(string path) => Entries(path, -1);
        public static string GetCurrentDirectory() => cs_C.cs_cwd();

        public static void SetCurrentDirectory(string path)
        {
            if (cs_C.chdir(path) < 0)
                throw new DirectoryNotFoundException("Could not find a part of the path '" + cs_C.cs_fullpath(path) + "'.");
        }
    }

    public static class Path
    {
        public static string Combine(string path1, string path2)
            => path2.StartsWith("/") || path1.Length == 0 ? path2 : path1.EndsWith("/") ? path1 + path2 : path1 + "/" + path2;

        public static string Combine(string path1, string path2, string path3) => Combine(Combine(path1, path2), path3);
        public static string GetFileName(string path) => path.Substring(path.LastIndexOf('/') + 1);

        public static string GetExtension(string path)
        {
            string name = GetFileName(path);
            int dot = name.LastIndexOf('.');
            return dot < 0 ? "" : name.Substring(dot);
        }

        public static string GetFileNameWithoutExtension(string path)
        {
            string name = GetFileName(path);
            int dot = name.LastIndexOf('.');
            return dot < 0 ? name : name.Substring(0, dot);
        }

        public static string GetDirectoryName(string path)
        {
            int slash = path.LastIndexOf('/');
            return slash < 0 ? "" : slash == 0 ? "/" : path.Substring(0, slash);
        }

        public static string GetFullPath(string path) => cs_C.cs_fullpath(path);
    }

    public enum SeekOrigin { Begin, Current, End }
    public enum FileMode { CreateNew = 1, Create, Open, OpenOrCreate, Truncate, Append }
    public enum FileAccess { Read = 1, Write, ReadWrite }
    public enum FileShare { None, Read, Write, ReadWrite }

    // What bytes come from and go to: a file (FileStream) or a connection (NetworkStream, of the library
    // System.Net.Sockets). What a kind of stream must have is declared without a body, and the rest is
    // compiled where it is called, so a program that only reads files with File carries nothing of it.
    public abstract class Stream : IDisposable
    {
        public abstract int Read(byte[] buffer, int offset, int count);
        public abstract void Write(byte[] buffer, int offset, int count);
        public abstract void Flush();
        public virtual void Close() { Dispose(true); }
        protected virtual void Dispose(bool disposing) { }
        public abstract bool CanRead { get; }
        public abstract bool CanWrite { get; }
        public virtual short cs_handle() { return -1; }     // the system's descriptor, for a reader or a writer; -1:
                                                    // there is none, and they call Read and Write

        // What only some streams can do stands behind small methods, so that a stream which cannot
        // carries a line for each and not the exceptions:
        // a stream with a place in it (a file): how long it is, and going to a place (counted from
        // origin: 0 the start, 1 the place now, 2 the end), which gives the new place. -1: no such
        // thing, -2: it is closed;
        public virtual int cs_length() { return -1; }
        public virtual int cs_seek(int offset, int origin) { return -1; }
        // a connection: what to throw when the system refused a read of its descriptor (a time limit
        // that ran out, say; a StreamReader over the stream asks).
        public virtual void cs_failed() { }

        public bool CanSeek => cs_length() >= 0;

        public long Length
        {
            get
            {
                int n = cs_length();
                if (n < 0)
                    cs_noplace(n);
                return n;
            }
        }

        public long Seek(long offset, SeekOrigin origin)
        {
            int to = cs_seek((int)offset, (int)origin);
            if (to < 0)
                cs_noplace(to);
            return to;
        }

        static void cs_noplace(int why)
        {
            if (why == -2)
                throw new ObjectDisposedException(null, "Cannot access a closed file.");
            throw new NotSupportedException("This stream does not support seek operations.");
        }

        public long Position
        {
            get => Seek(0, SeekOrigin.Current);
            set => Seek(value, SeekOrigin.Begin);
        }

        public void Dispose() { Close(); }

        public int Read(byte[] buffer) => Read(buffer, 0, buffer.Length);
        public void Write(byte[] buffer) { Write(buffer, 0, buffer.Length); }

        public virtual int ReadByte()
        {
            var one = new byte[1];
            return Read(one, 0, 1) == 1 ? one[0] : -1;
        }

        public virtual void WriteByte(byte value)
        {
            var one = new byte[1];
            one[0] = value;
            Write(one, 0, 1);
        }

        // count bytes, however many reads that takes; the stream ends before: EndOfStreamException
        public void ReadExactly(byte[] buffer, int offset, int count)
        {
            while (count > 0)
            {
                int n = Read(buffer, offset, count);
                if (n <= 0)
                    throw new EndOfStreamException("Unable to read beyond the end of the stream.");
                offset += n;
                count -= n;
            }
        }

        public void ReadExactly(byte[] buffer) { ReadExactly(buffer, 0, buffer.Length); }

        // all that is left of this stream, to another one (256 bytes at a time)
        public void CopyTo(Stream destination)
        {
            if (destination == null)
                throw new ArgumentNullException("destination");
            var piece = new byte[256];
            int n;
            while ((n = Read(piece, 0, 256)) > 0)
                destination.Write(piece, 0, n);
        }

        // The same with await: one thread, so each has done its work when it comes back. (A token
        // with a time limit ends a read that waits on a connection: NetworkStream has its own ReadAsync.)
        public Task<int> ReadAsync(byte[] buffer, int offset, int count) => Task.FromResult(Read(buffer, offset, count));

        public Task<int> ReadAsync(byte[] buffer, int offset, int count, System.Threading.CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            return Task.FromResult(Read(buffer, offset, count));
        }

        public ValueTask<int> ReadAsync(byte[] buffer) => Task.FromResult(Read(buffer, 0, buffer.Length));
        public ValueTask<int> ReadAsync(byte[] buffer, System.Threading.CancellationToken cancellationToken)
            => ReadAsync(buffer, 0, buffer.Length, cancellationToken);

        public Task WriteAsync(byte[] buffer, int offset, int count) { Write(buffer, offset, count); return Task.CompletedTask; }

        public ValueTask WriteAsync(byte[] buffer) { Write(buffer, 0, buffer.Length); return Task.CompletedTask; }

        public ValueTask WriteAsync(byte[] buffer, System.Threading.CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            Write(buffer, 0, buffer.Length);
            return Task.CompletedTask;
        }

        public Task FlushAsync() { Flush(); return Task.CompletedTask; }
        public Task CopyToAsync(Stream destination) { CopyTo(destination); return Task.CompletedTask; }
        public ValueTask DisposeAsync() { Close(); return Task.CompletedTask; }
    }

    // A file as a stream of bytes with a place in it: read, written, or both, from any position. The
    // files of the RAM file system and of the SD card can be sought in; the ones of a floppy disc are
    // read and written from front to back (CanSeek says which). Nothing is held back: what is written
    // is in the file when Write comes back.
    public class FileStream : Stream
    {
        short fd = -1;
        int pos, len;
        bool reads, writes, seeks;
        int floor = -1;                 // opened to append: the place nothing may be written before
        string name;

        public FileStream(string path, FileMode mode)
            : this(path, mode, mode == FileMode.Append ? FileAccess.Write : FileAccess.ReadWrite) { }

        public FileStream(string path, FileMode mode, FileAccess access, FileShare share) : this(path, mode, access) { }

        public FileStream(string path, FileMode mode, FileAccess access)
        {
            if (path == null)
                throw new ArgumentNullException("path");
            if (path.Length == 0)
                throw new ArgumentException("The value cannot be an empty string.", "path");
            if (mode == FileMode.Append && access != FileAccess.Write)
                throw new ArgumentException("Append access can be requested only in write-only mode.", "access");
            if (access == FileAccess.Read && mode != FileMode.Open && mode != FileMode.OpenOrCreate)
                throw new ArgumentException("Combining FileMode: " + mode + " with FileAccess: " + access + " is invalid.", "access");
            name = cs_C.cs_fullpath(path);
            short kind = cs_C.cs_isdir(path);           // 0: a file, 1: a directory, below 0: nothing there
            if (kind == 1)
                throw new UnauthorizedAccessException("Access to the path '" + name + "' is denied.");
            if (kind == 0 && mode == FileMode.CreateNew)
                throw new IOException("The file '" + name + "' already exists.");
            // (1: to read, 2: to write, 4: made if it is not there, 8: emptied first, 16: added at its end)
            short flags = (short)access;
            if (mode == FileMode.CreateNew || mode == FileMode.OpenOrCreate)
                flags += 4;
            else if (mode == FileMode.Create)
                flags += 12;
            else if (mode == FileMode.Truncate)
                flags += 8;
            else if (mode == FileMode.Append)
                flags += 20;
            fd = cs_C.open(path, flags, 420);
            if (fd < 0)
                cs_C.Fail(path);
            reads = access != FileAccess.Write;
            writes = access != FileAccess.Read;
            if (kind == 0 && mode != FileMode.Create && mode != FileMode.Truncate)
                len = cs_C.cs_fsize(path);
            if (mode == FileMode.Append)
                floor = pos = len;
            seeks = cs_C.lseekl(fd, pos) == 0;
        }

        public string Name => name;
        public override bool CanRead => fd >= 0 && reads;
        public override bool CanWrite => fd >= 0 && writes;
        public override short cs_handle() { return fd; }

        void Check(byte[] buffer, int offset, int count)
        {
            if (buffer == null)
                throw new ArgumentNullException("buffer");
            if (offset < 0)
                throw new ArgumentOutOfRangeException("offset", "Non-negative number required.");
            if (count < 0 || count > buffer.Length - offset)
                throw new ArgumentOutOfRangeException("count", "Offset and length were out of bounds for the array or count is greater than the number of elements from index to the end of the source collection.");
            Open();
        }

        void Open()
        {
            if (fd < 0)
                throw new ObjectDisposedException(null, "Cannot access a closed file.");
        }

        public override int Read(byte[] buffer, int offset, int count)
        {
            Check(buffer, offset, count);
            if (!reads)
                throw new NotSupportedException("Stream does not support reading.");
            if (pos > len)                      // a place beyond the end: nothing is there
                return 0;
            int got = 0;
            while (got < count)
            {
                int now = count - got > 16384 ? 16384 : count - got;
                short n = cs_C.cs_readat(fd, buffer, (ushort)(offset + got), (ushort)now);
                if (n < 0)
                    throw new IOException("The system refused to read '" + name + "' (error " + cs_C.cs_errno() + ").");
                if (n == 0)
                    break;
                got += n;
            }
            pos += got;
            return got;
        }

        public override void Write(byte[] buffer, int offset, int count)
        {
            Check(buffer, offset, count);
            if (!writes)
                throw new NotSupportedException("Stream does not support writing.");
            if (pos > len)                      // the place is beyond the end: zeros fill what lies between
            {
                int gap = pos - len;
                pos = len;
                Go(len);
                var zeros = new byte[gap > 256 ? 256 : gap];
                while (gap > 0)
                {
                    int now = gap > 256 ? 256 : gap;
                    Put(zeros, 0, now);
                    gap -= now;
                }
            }
            Put(buffer, offset, count);
        }

        void Put(byte[] buffer, int offset, int count)
        {
            while (count > 0)
            {
                int now = count > 16384 ? 16384 : count;
                short n = cs_C.cs_writeat(fd, buffer, (ushort)offset, (ushort)now);
                if (n <= 0)
                    throw new IOException("The system refused to write '" + name + "' (error " + cs_C.cs_errno() + ").");
                offset += n;
                count -= n;
                pos += n;
            }
            if (pos > len)
                len = pos;
        }

        void Go(int place)
        {
            if (cs_C.lseekl(fd, place) != 0)
                throw new IOException("The system refused to seek in '" + name + "' (error " + cs_C.cs_errno() + ").");
        }

        // (Seek, Position, Length and CanSeek of Stream come here)
        public override int cs_length() { return fd < 0 ? -2 : seeks ? len : -1; }

        public override int cs_seek(int offset, int origin)
        {
            if (fd < 0 || !seeks)
                return fd < 0 ? -2 : -1;
            int to = offset + (origin == 0 ? 0 : origin == 1 ? pos : len);
            if (to < 0)
                throw new IOException("An attempt was made to move the file pointer before the beginning of the file.");
            if (to < floor)
                throw new IOException("Unable seek backward to overwrite data that previously existed in a file opened in Append mode.");
            if (to != pos && to <= len)         // (a place beyond the end is gone to when something is written there)
                Go(to);
            pos = to;
            return to;
        }

        public override void Flush() { Open(); }

        public override void Close()
        {
            if (fd >= 0)
                cs_C.close(fd);
            fd = -1;
        }
    }

    // A stream in memory: an array that grows as it is written (its room 256 bytes, then twice as much
    // each time, in place where the heap has room behind it), or an array of the program's own.
    public class MemoryStream : Stream
    {
        byte[] data;
        int start, pos, len, room;      // (start: where in data the stream begins; room: bytes from there on)
        bool open = true, writes = true, grows, shown;

        public MemoryStream() : this(0) { }

        public MemoryStream(int capacity)
        {
            if (capacity < 0)
                throw new ArgumentOutOfRangeException("capacity", "Capacity must be positive.");
            data = new byte[capacity];
            room = capacity;
            grows = shown = true;
        }

        public MemoryStream(byte[] buffer) : this(buffer, true) { }

        public MemoryStream(byte[] buffer, bool writable)
        {
            if (buffer == null)
                throw new ArgumentNullException("buffer", "Buffer cannot be null.");
            data = buffer;
            len = room = buffer.Length;
            writes = writable;
        }

        public MemoryStream(byte[] buffer, int index, int count) : this(buffer, index, count, true) { }

        public MemoryStream(byte[] buffer, int index, int count, bool writable) : this(buffer, writable)
        {
            if (index < 0)
                throw new ArgumentOutOfRangeException("index", "Non-negative number required.");
            if (count < 0)
                throw new ArgumentOutOfRangeException("count", "Non-negative number required.");
            if (count > buffer.Length - index)
                throw new ArgumentException("Offset and length were out of bounds for the array or count is greater than the number of elements from index to the end of the source collection.");
            start = index;
            len = room = count;
        }

        public override bool CanRead => open;
        public override bool CanWrite => open && writes;
        public override short cs_handle() { return -1; }

        void Open()
        {
            if (!open)
                throw new ObjectDisposedException(null, "Cannot access a closed Stream.");
        }

        void Check(byte[] buffer, int offset, int count)
        {
            if (buffer == null)
                throw new ArgumentNullException("buffer");
            if (offset < 0)
                throw new ArgumentOutOfRangeException("offset", "Non-negative number required.");
            if (count < 0 || count > buffer.Length - offset)
                throw new ArgumentOutOfRangeException("count", "Offset and length were out of bounds for the array or count is greater than the number of elements from index to the end of the source collection.");
            Open();
        }

        public override int Read(byte[] buffer, int offset, int count)
        {
            Check(buffer, offset, count);
            int n = len - pos;
            if (n > count)
                n = count;
            if (n <= 0)
                return 0;
            cs_C.cs_bcopy(data, (ushort)(start + pos), buffer, (ushort)offset, (ushort)n);
            pos += n;
            return n;
        }

        public override int ReadByte()
        {
            Open();
            return pos < len ? data[start + pos++] : -1;
        }

        // room for `count` bytes at the place, which is behind them then; zeros before it
        void Room(int count)
        {
            if (!writes)
            {
                Open();
                throw new NotSupportedException("Stream does not support writing.");
            }
            int end = pos + count;
            if (end > room)
            {
                if (!grows)
                    throw new NotSupportedException("Memory stream is not expandable.");
                room = room < 128 ? 256 : room * 2;
                if (room < end)
                    room = end;
                data = cs_C.cs_regrow(data, (ushort)room);
            }
            for (int i = len; i < pos; i++)
                data[start + i] = 0;
            pos = end;
            if (pos > len)
                len = pos;
        }

        public override void Write(byte[] buffer, int offset, int count)
        {
            Check(buffer, offset, count);
            Room(count);
            cs_C.cs_bcopy(buffer, (ushort)offset, data, (ushort)(start + pos - count), (ushort)count);
        }

        public override void WriteByte(byte value)
        {
            Open();
            Room(1);
            data[start + pos - 1] = value;
        }

        // (Seek, Position, Length and CanSeek of Stream come here)
        public override int cs_length() { return open ? len : -2; }

        public override int cs_seek(int offset, int origin)
        {
            if (!open)
                return -2;
            int to = offset + (origin == 0 ? 0 : origin == 1 ? pos : len);
            if (to < 0)
                throw new IOException("An attempt was made to move the position before the beginning of the stream.");
            pos = to;
            return to;
        }

        public void SetLength(long value)
        {
            if (value < 0)
                throw new ArgumentOutOfRangeException("value", "Stream length must be non-negative and less than 2^31 - 1 - origin.");
            int at = pos;
            pos = (int)value;
            Room(0);
            len = (int)value;
            pos = at > len ? len : at;
        }

        public int Capacity
        {
            get
            {
                Open();
                return room;
            }
            set
            {
                if (value < len)
                    throw new ArgumentOutOfRangeException("value", "capacity was less than the current size.");
                Open();
                if (value == room)
                    return;
                if (!grows)
                    throw new NotSupportedException("Memory stream is not expandable.");
                data = cs_C.cs_regrow(data, (ushort)value);
                room = value;
            }
        }

        public byte[] ToArray()
        {
            var all = new byte[len];
            cs_C.cs_bcopy(data, (ushort)start, all, 0, (ushort)len);
            return all;
        }

        public byte[] GetBuffer()
        {
            if (!shown)
                throw new UnauthorizedAccessException("MemoryStream's internal buffer cannot be accessed.");
            return data;
        }

        public void WriteTo(Stream stream)
        {
            if (stream == null)
                throw new ArgumentNullException("stream", "Stream cannot be null.");
            Open();
            stream.Write(data, start, len);
        }

        public override void Flush() { }
        public override void Close() { open = writes = false; }
    }

    // Numbers and texts as bytes, the lowest byte of a number first, and back: the format of .NET's
    // BinaryWriter and BinaryReader, so that a file goes from one machine to the other.
    public class BinaryWriter : IDisposable
    {
        Stream to;
        bool keep;
        byte[] eight = new byte[8];

        public BinaryWriter(Stream output) : this(output, null, false) { }
        public BinaryWriter(Stream output, System.Text.Encoding encoding) : this(output, encoding, false) { }

        // (texts are UTF-8, whatever encoding is named)
        public BinaryWriter(Stream output, System.Text.Encoding encoding, bool leaveOpen)
        {
            if (output == null)
                throw new ArgumentNullException("output");
            if (!output.CanWrite)
                throw new ArgumentException("Stream was not writable.");
            to = output;
            keep = leaveOpen;
        }

        public Stream BaseStream => to;

        void Put(int value, int count)
        {
            cs_C.cs_putn(eight, 0, value);
            to.Write(eight, 0, count);
        }

        public void Write(byte value) { to.WriteByte(value); }
        public void Write(sbyte value) { to.WriteByte((byte)value); }
        public void Write(bool value) { to.WriteByte(value ? (byte)1 : (byte)0); }
        public void Write(short value) { Put(value, 2); }
        public void Write(ushort value) { Put(value, 2); }
        public void Write(int value) { Put(value, 4); }
        public void Write(uint value) { Put((int)value, 4); }

        public void Write(long value)
        {
            cs_C.cs_putn(eight, 0, (int)value);
            cs_C.cs_putn(eight, 4, (int)(value >> 32));
            to.Write(eight, 0, 8);
        }

        public void Write(ulong value) { Write((long)value); }
        public void Write(float value) { Put(BitConverter.SingleToInt32Bits(value), 4); }
        public void Write(double value) { Write(BitConverter.DoubleToInt64Bits(value)); }
        public void Write(byte[] buffer) { to.Write(buffer, 0, buffer.Length); }
        public void Write(byte[] buffer, int index, int count) { to.Write(buffer, index, count); }

        public void Write(char ch)
        {
            if (ch > 127)
            {
                to.WriteByte((byte)(0xC0 | (ch >> 6)));
                to.WriteByte((byte)(0x80 | (ch & 63)));
            }
            else
                to.WriteByte((byte)ch);
        }

        public void Write(char[] chars)
        {
            foreach (char c in chars)
                Write(c);
        }

        // a text: how many bytes, seven bits at a time, and they
        public void Write(string value)
        {
            if (value == null)
                throw new ArgumentNullException("value");
            var bytes = System.Text.Encoding.UTF8.GetBytes(value);
            Write7BitEncodedInt(bytes.Length);
            to.Write(bytes, 0, bytes.Length);
        }

        public void Write7BitEncodedInt(int value)
        {
            uint v = (uint)value;
            while (v > 127)
            {
                to.WriteByte((byte)(v | 128));
                v >>= 7;
            }
            to.WriteByte((byte)v);
        }

        public long Seek(int offset, SeekOrigin origin) => to.Seek(offset, origin);
        public void Flush() { to.Flush(); }

        public void Close()
        {
            if (!keep)
                to.Close();
        }

        public void Dispose() { Close(); }
    }

    public class BinaryReader : IDisposable
    {
        Stream from;
        bool keep;
        byte[] eight = new byte[8];

        public BinaryReader(Stream input) : this(input, null, false) { }
        public BinaryReader(Stream input, System.Text.Encoding encoding) : this(input, encoding, false) { }

        public BinaryReader(Stream input, System.Text.Encoding encoding, bool leaveOpen)
        {
            if (input == null)
                throw new ArgumentNullException("input");
            if (!input.CanRead)
                throw new ArgumentException("Stream was not readable.");
            from = input;
            keep = leaveOpen;
        }

        public Stream BaseStream => from;

        int Get(short kind, int count)
        {
            from.ReadExactly(eight, 0, count);
            return cs_C.cs_getn(eight, 0, kind);
        }

        static void End()
        {
            throw new EndOfStreamException("Unable to read beyond the end of the stream.");
        }

        public byte ReadByte()
        {
            int b = from.ReadByte();
            if (b < 0)
                End();
            return (byte)b;
        }

        public sbyte ReadSByte() => (sbyte)ReadByte();
        public bool ReadBoolean() => ReadByte() != 0;
        public short ReadInt16() => (short)Get(-2, 2);
        public ushort ReadUInt16() => (ushort)Get(2, 2);
        public int ReadInt32() => Get(4, 4);
        public uint ReadUInt32() => (uint)Get(4, 4);

        public long ReadInt64()
        {
            from.ReadExactly(eight, 0, 8);
            return ((long)cs_C.cs_getn(eight, 4, 4) << 32) | (uint)cs_C.cs_getn(eight, 0, 4);
        }

        public ulong ReadUInt64() => (ulong)ReadInt64();
        public float ReadSingle() => BitConverter.Int32BitsToSingle(Get(4, 4));
        public double ReadDouble() => BitConverter.Int64BitsToDouble(ReadInt64());

        // the next character, -1 at the end; one this machine has no place for is a ?
        public int Read()
        {
            int b = from.ReadByte();
            if (b < 128)
                return b;
            int more = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : 1;
            int c = more == 1 ? b & 31 : 0x1000;
            while (more-- > 0)
                c = (c << 6) | (ReadByte() & 63);
            return c < 256 ? c : '?';
        }

        public char ReadChar()
        {
            int c = Read();
            if (c < 0)
                End();
            return (char)c;
        }

        // the next character, which stays where it is; -1 at the end, or if the stream cannot go back
        public int PeekChar()
        {
            if (!from.CanSeek)
                return -1;
            long at = from.Position;
            int c = Read();
            from.Position = at;
            return c;
        }

        public char[] ReadChars(int count)
        {
            var all = new List<char>();
            int c;
            while (all.Count < count && (c = Read()) >= 0)
                all.Add((char)c);
            return all.ToArray();
        }

        public int Read(byte[] buffer, int index, int count) => from.Read(buffer, index, count);

        public byte[] ReadBytes(int count)      // (fewer at the end of the stream)
        {
            if (count < 0)
                throw new ArgumentOutOfRangeException("count", "Non-negative number required.");
            var all = new byte[count];
            int have = 0, n;
            while (have < count && (n = from.Read(all, have, count - have)) > 0)
                have += n;
            if (have < count)
                all = cs_C.cs_regrow(all, (ushort)have);
            return all;
        }

        public string ReadString()
        {
            int n = Read7BitEncodedInt();
            if (n == 0)
                return "";
            var bytes = new byte[n];
            from.ReadExactly(bytes, 0, n);
            return System.Text.Encoding.UTF8.GetString(bytes);
        }

        public int Read7BitEncodedInt()
        {
            int v = 0, shift = 0;
            byte b;
            do
            {
                if (shift > 28)
                    throw new FormatException("Too many bytes in what should have been a 7-bit encoded integer.");
                b = ReadByte();
                v |= (b & 127) << shift;
                shift += 7;
            } while (b > 127);
            return v;
        }

        public void Close()
        {
            if (!keep)
                from.Close();
        }

        public void Dispose() { Close(); }
    }

    // Console.Error, Console.Out and, with a file behind it, StreamWriter
    public class TextWriter : IDisposable
    {
        protected short fd;
        protected Action<string> cs_to;         // where the text goes when there is no descriptor (a MemoryStream)

        public TextWriter(short fd) { this.fd = fd; }

        void Put(string text)
        {
            if (cs_to == null)
                cs_C.cs_write2(fd, text);
            else if (text != null)
                cs_to(text);
        }

        public void Write(string value) { Put(value); }
        public void Write(char value) { Put(value.ToString()); }
        public void Write(object value) { Put(value == null ? "" : value.ToString()); }
        public void WriteLine() { Put("\n"); }
        public void WriteLine(string value) { Put(value + "\n"); }
        public void WriteLine(object value) { Put(value + "\n"); }
        public void Flush() { }
        public virtual void Close() { }
        public void Dispose() { Close(); }
    }

    public class StreamWriter : TextWriter
    {
        IDisposable under;              // written over a stream: closing the writer closes it

        public bool AutoFlush { get; set; }     // (nothing is held back here: what is written goes out)

        public StreamWriter(Stream stream) : base(stream.cs_handle())
        {
            if (!stream.CanWrite)
                throw new ArgumentException("Stream was not writable.");
            under = stream;
            if (fd < 0)
                cs_to = s => stream.Write(cs_C.cs_sbytes(s, 255));
        }

        public Task WriteAsync(string value) { Write(value); return Task.CompletedTask; }
        public Task WriteLineAsync(string value) { WriteLine(value); return Task.CompletedTask; }
        public Task FlushAsync() { return Task.CompletedTask; }

        public StreamWriter(string path) : this(path, false) { }

        public StreamWriter(string path, bool append) : base(-1)
        {
            short f = cs_C.open(path, append ? (short)22 : (short)14, 420);
            if (f < 0)
                cs_C.Fail(path);
            fd = f;
        }

        public override void Close()
        {
            if (under != null)
                under.Dispose();
            else if (fd >= 0)
                cs_C.close(fd);
            under = null;
            fd = -1;
        }
    }

    public class StreamReader : IDisposable
    {
        short fd;
        char[] buf = new char[128];
        short pos, len;
        bool done;
        IDisposable under;              // read from a stream: closing the reader closes it,
        Action failed;                  // and when a read fails, the stream says why (a time limit, for one)
        Func<char[], int> more;         // a stream without a descriptor (a MemoryStream) is asked for its bytes

        public StreamReader(string path)
        {
            fd = cs_C.open(path, 1, 0);
            if (fd < 0)
                cs_C.Fail(path);
        }

        public StreamReader(Stream stream)
        {
            if (!stream.CanRead)
                throw new ArgumentException("Stream was not readable.");
            fd = stream.cs_handle();
            under = stream;
            failed = stream.cs_failed;
            if (fd < 0)
                more = b => stream.Read(cs_C.cs_chbytes(b), 0, 128);
        }

        public Task<string> ReadLineAsync() => Task.FromResult(ReadLine());
        public Task<string> ReadToEndAsync() => Task.FromResult(ReadToEnd());

        bool Fill()
        {
            if (done)
                return false;
            len = more != null ? (short)more(buf) : cs_C.read(fd, buf, 128);
            pos = 0;
            if (len < 0 && failed != null)
            {
                len = 0;
                failed();               // (throws; a reader of a file takes a failed read for the end)
            }
            if (len <= 0)
            {
                len = 0;
                done = true;
                return false;
            }
            return true;
        }

        public bool EndOfStream => pos >= len && !Fill();

        public int Peek() => pos >= len && !Fill() ? -1 : buf[pos];

        public int Read()
        {
            if (pos >= len && !Fill())
                return -1;
            return buf[pos++];
        }

        public string ReadLine()
        {
            if (pos >= len && !Fill())
                return null;
            var sb = new System.Text.StringBuilder();
            while (pos < len || Fill())
            {
                char c = buf[pos++];
                if (c == '\n')
                    break;
                if (c != '\r')
                    sb.Append(c);
            }
            return sb.ToString();
        }

        public string ReadToEnd()
        {
            var sb = new System.Text.StringBuilder();
            while (pos < len || Fill())
                sb.Append(buf[pos++]);
            return sb.ToString();
        }

        public void Close()
        {
            if (under != null)
                under.Dispose();
            else if (fd >= 0)
                cs_C.close(fd);
            under = null;
            fd = -1;
        }

        public void Dispose() { Close(); }
    }
}

namespace System.Text
{
    // Text as bytes and back. A char is a byte here, so ASCII and Latin1 copy (ASCII gives ? for what
    // is above 127, as in .NET), and UTF8 writes the characters from 128 to 255 as the two bytes they are.
    public class Encoding
    {
        byte kind;                      // 0 ASCII, 1 Latin1, 2 UTF8
        static Encoding ascii, latin1, utf8;

        Encoding(byte kind) { this.kind = kind; }

        public static Encoding ASCII => ascii ??= new Encoding(0);
        public static Encoding Latin1 => latin1 ??= new Encoding(1);
        public static Encoding UTF8 => utf8 ??= new Encoding(2);
        public static Encoding Default => UTF8;

        public int GetByteCount(string s)
        {
            if (s == null)
                throw new ArgumentNullException("s");
            int n = s.Length;
            if (kind == 2)
                for (int i = 0; i < s.Length; i++)
                    if (s[i] > 127)
                        n++;
            return n;
        }

        public byte[] GetBytes(string s)
        {
            if (s == null)
                throw new ArgumentNullException("s");
            var bytes = cs_C.cs_sbytes(s, kind == 1 ? (byte)255 : (byte)127);
            if (bytes != null)              // (each character its byte: all of ASCII)
                return bytes;
            bytes = new byte[GetByteCount(s)];
            int at = 0;
            for (int i = 0; i < s.Length; i++)
            {
                char c = s[i];
                if (c < 128 || kind == 1)
                    bytes[at++] = (byte)c;
                else if (kind == 0)
                    bytes[at++] = (byte)'?';
                else
                {
                    bytes[at++] = (byte)(0xC0 | (c >> 6));
                    bytes[at++] = (byte)(0x80 | (c & 63));
                }
            }
            return bytes;
        }

        public string GetString(byte[] bytes)
        {
            if (bytes == null)
                throw new ArgumentNullException("bytes");
            return GetString(bytes, 0, bytes.Length);
        }

        public string GetString(byte[] bytes, int index, int count)
        {
            if (bytes == null)
                throw new ArgumentNullException("bytes");
            if (index < 0 || count < 0 || index + count > bytes.Length)
                throw new ArgumentOutOfRangeException("count");
            string plain = cs_C.cs_bstr(bytes, (ushort)index, (ushort)count, kind == 1 ? (byte)255 : (byte)127);
            if (plain != null)
                return plain;
            var sb = new StringBuilder();
            int end = index + count;
            while (index < end)
            {
                byte b = bytes[index++];
                if (b < 128 || kind == 1)
                    sb.Append((char)b);
                else if (kind == 0)
                    sb.Append('?');
                else if ((b & 0xFC) == 0xC0 && index < end && (bytes[index] & 0xC0) == 0x80)
                    sb.Append((char)(((b & 3) << 6) | (bytes[index++] & 63)));
                else                    // a character this machine has no place for
                {
                    sb.Append('?');
                    while (index < end && (bytes[index] & 0xC0) == 0x80)
                        index++;
                }
            }
            return sb.ToString();
        }
    }
}

namespace System.Diagnostics
{
    // time in steps of 20 ms: that is the clock the system has
    public class Stopwatch
    {
        int start;
        int total;
        bool running;

        public static Stopwatch StartNew()
        {
            var s = new Stopwatch();
            s.Start();
            return s;
        }

        public void Start()
        {
            if (!running)
            {
                start = cs_C.cs_ticks();
                running = true;
            }
        }

        public void Stop()
        {
            if (running)
            {
                total += cs_C.cs_ticks() - start;
                running = false;
            }
        }

        public void Reset() { total = 0; running = false; }
        public void Restart() { total = 0; start = cs_C.cs_ticks(); running = true; }
        public bool IsRunning => running;
        public long ElapsedMilliseconds => running ? total + (cs_C.cs_ticks() - start) : total;
        public TimeSpan Elapsed => TimeSpan.FromMilliseconds(running ? total + (cs_C.cs_ticks() - start) : total);
    }

    // a program started from this one
    public class Process
    {
        public int Id { get; private set; }
        public int ExitCode { get; private set; }
        public bool HasExited { get; private set; }

        public static Process Start(string fileName) => Start(fileName, "");

        public static Process Start(string fileName, string arguments)
        {
            short pid = cs_C.spawn(fileName, arguments);
            if (pid < 0)
                throw new InvalidOperationException("An error occurred trying to start process '" + fileName + "'.");
            var p = new Process();
            p.Id = pid;
            return p;
        }

        public static Process GetCurrentProcess()
        {
            var p = new Process();
            p.Id = cs_C.getpid();
            return p;
        }

        public void WaitForExit()
        {
            short status = 0;
            while (!HasExited)
            {
                short pid = cs_C.wait(ref status);
                if (pid < 0)
                    break;
                if (pid == Id)
                {
                    ExitCode = status;
                    HasExited = true;
                }
            }
        }

        public void Kill() { cs_C.kill((short)Id, 9); }
    }
}

namespace System.Threading
{
    public static class Timeout
    {
        public const int Infinite = -1;
        public static TimeSpan InfiniteTimeSpan => TimeSpan.FromMilliseconds(-1);
    }

    // What can call an operation off. There is one thread here, so nothing calls Cancel while an
    // operation waits; what does end a wait is the time limit a source was made with (or CancelAfter):
    // the operations of the library that wait (a connection being made, a read from one, a request of
    // HttpClient) take what is left of it as the longest they may wait.
    public class CancellationTokenSource : IDisposable
    {
        bool cancelled, timed;
        int until;

        public CancellationTokenSource() { }
        public CancellationTokenSource(int millisecondsDelay) { CancelAfter(millisecondsDelay); }
        public CancellationTokenSource(TimeSpan delay) { CancelAfter(delay.cs_ms()); }

        public CancellationToken Token => new CancellationToken(this);
        public bool IsCancellationRequested => cancelled || (timed && cs_C.cs_ticks() - until >= 0);
        public void Cancel() { cancelled = true; }

        public void CancelAfter(int millisecondsDelay)
        {
            timed = millisecondsDelay >= 0;
            until = cs_C.cs_ticks() + millisecondsDelay;
        }

        public void CancelAfter(TimeSpan delay) { CancelAfter(delay.cs_ms()); }
        public void Dispose() { }

        // milliseconds until it is called off: 0 if it is, -1 if no time is set
        public int cs_left()
        {
            if (cancelled)
                return 0;
            if (!timed)
                return -1;
            int left = until - cs_C.cs_ticks();
            return left < 0 ? 0 : left;
        }
    }

    public struct CancellationToken
    {
        CancellationTokenSource source;

        public CancellationToken(CancellationTokenSource source) { this.source = source; }

        public static CancellationToken None => new CancellationToken(null);
        public bool CanBeCanceled => source != null;
        public bool IsCancellationRequested => source != null && source.IsCancellationRequested;

        public void ThrowIfCancellationRequested()
        {
            if (IsCancellationRequested)
                throw new OperationCanceledException();
        }

        public int cs_left() { return source == null ? -1 : source.cs_left(); }
    }
}
