// errors.cs - try, catch, finally, throw, using: exceptions as .NET has them
// pages: 28
#nullable disable
using System;
using System.Collections.Generic;

class Errors
{
    static int depth = 0;

    static int Parse(string s)
    {
        try
        {
            return int.Parse(s);
        }
        catch (FormatException)
        {
            Console.WriteLine($"  '{s}' is no number");
            return -1;
        }
        finally
        {
            Console.WriteLine($"  parsed '{s}'");
        }
    }

    static void Deep(int n)
    {
        if (n == 0)
            throw new InvalidOperationException("the bottom");
        try
        {
            Deep(n - 1);
        }
        finally
        {
            depth++;
        }
    }

    static string Classify(int n)
    {
        try
        {
            if (n < 0) throw new ArgumentOutOfRangeException(nameof(n), "negative");
            if (n == 0) throw new ArgumentException("zero", nameof(n));
            if (n > 100) throw new StockException("too many", n);
            if (n == 13) throw new Exception();
            return "fine";
        }
        catch (StockException e) when (e.Count > 1000)
        {
            return "far too many: " + e.Count;
        }
        catch (StockException e)
        {
            return e.Message + ": " + e.Count;
        }
        catch (ArgumentOutOfRangeException e)
        {
            return "range: " + e.ParamName + "/" + e.Message;
        }
        catch (ArgumentException e)
        {
            return "argument: " + e.Message;
        }
        catch (Exception e)
        {
            return e.GetType().Name + ": " + e.Message;
        }
    }

    static int Loop()
    {
        int sum = 0;
        for (int i = 0; i < 10; i++)
        {
            try
            {
                if (i == 2) continue;
                if (i == 5) break;
                if (i == 3) throw new Exception("three");
                sum += i;
            }
            catch (Exception e)
            {
                Console.WriteLine("  caught " + e.Message);
                sum += 100;
            }
            finally
            {
                sum += 1000;
            }
        }
        return sum;
    }

    static int Nested()
    {
        try
        {
            try
            {
                try
                {
                    throw new NotSupportedException("inner");
                }
                finally
                {
                    Console.WriteLine("  finally 1");
                }
            }
            catch (InvalidOperationException)
            {
                Console.WriteLine("  wrong catch");
            }
            finally
            {
                Console.WriteLine("  finally 2");
            }
        }
        catch (NotSupportedException e)
        {
            Console.WriteLine("  right catch: " + e.Message);
            return 7;
        }
        finally
        {
            Console.WriteLine("  finally 3");
        }
        return 0;
    }

    static void Rethrow()
    {
        try
        {
            try
            {
                throw new StockException("first", 5);
            }
            catch (StockException e)
            {
                Console.WriteLine("  seen " + e.Count);
                throw;
            }
        }
        catch (Exception e)
        {
            Console.WriteLine("  again: " + e.Message + " " + (e is StockException));
        }
        try
        {
            try
            {
                int.Parse("x1");
            }
            catch (Exception e)
            {
                throw new StockException("wrapped", e);
            }
        }
        catch (StockException e)
        {
            Console.WriteLine("  " + e.Message + " <- " + e.InnerException.GetType().Name + ", count " + e.Count);
        }
    }

    static string Name(string s) => s ?? throw new ArgumentNullException(nameof(s));

    static int Half(int n) => n % 2 == 0 ? n / 2 : throw new ArgumentException("odd");

    static void Runtime()
    {
        int[] a = new int[3];
        string s = null;
        Errors none = null;
        var list = new List<int> { 1, 2, 3 };
        int zero = a[0];
        for (int k = 0; k < 9; k++)
        {
            try
            {
                switch (k)
                {
                    case 0: a[3] = 1; break;
                    case 1: Console.WriteLine(s.Length); break;
                    case 2: Console.WriteLine(10 / zero); break;
                    case 3: Console.WriteLine(none.field); break;
                    case 4: Console.WriteLine(list[5]); break;
                    case 5: Console.WriteLine(10 % zero); break;
                    case 6: none.Method(); break;
                    case 7: Console.WriteLine("abc".Substring(2, 5)); break;
                    case 8: Console.WriteLine(Half(7)); break;
                }
                Console.WriteLine("  nothing happened");
            }
            catch (IndexOutOfRangeException e)
            {
                Console.WriteLine($"  {k}: index: {e.Message}");
            }
            catch (NullReferenceException e)
            {
                Console.WriteLine($"  {k}: null: {e.Message}");
            }
            catch (DivideByZeroException e)
            {
                Console.WriteLine($"  {k}: zero: {e.Message}");
            }
            catch (ArgumentOutOfRangeException e)
            {
                Console.WriteLine($"  {k}: range ({e.GetType().FullName})");
            }
            catch (Exception e)
            {
                Console.WriteLine($"  {k}: {e.GetType().Name}: {e.Message}");
            }
        }
    }

    int field = 4;
    void Method() { field++; }

    static void Main()
    {
        Console.WriteLine("parse");
        Console.WriteLine(Parse("42") + Parse("4x2"));

        Console.WriteLine("deep");
        try
        {
            Deep(6);
        }
        catch (InvalidOperationException e)
        {
            Console.WriteLine($"  {e.Message}, {depth} finally blocks");
        }

        Console.WriteLine("classify");
        foreach (int n in new[] { 5, -1, 0, 500, 5000, 13 })
            Console.WriteLine("  " + n + " " + Classify(n));

        Console.WriteLine("loop");
        Console.WriteLine("  " + Loop());

        Console.WriteLine("nested");
        Console.WriteLine("  " + Nested());

        Console.WriteLine("rethrow");
        Rethrow();

        Console.WriteLine("expressions");
        try
        {
            Console.WriteLine("  " + Name("Ada") + " " + Half(10));
            Console.WriteLine("  " + Name(null));
        }
        catch (ArgumentNullException e)
        {
            Console.WriteLine("  " + e.Message);
        }

        Console.WriteLine("runtime");
        Runtime();

        Console.WriteLine("using");
        using (var r = new Resource("a"))
        {
            using var q = new Resource("b");
            Console.WriteLine("  inside " + r.Name + q.Name);
        }
        try
        {
            using (var r = new Resource("c"))
                throw new Exception("left early");
        }
        catch (Exception e)
        {
            Console.WriteLine("  " + e.Message);
        }

        Console.WriteLine("types");
        Exception x = new StockException("s", 1);
        Console.WriteLine("  " + x.GetType().Name + " " + (x.GetType() == typeof(StockException)) + " " +
                          (x.GetType() == typeof(Exception)) + " " + typeof(Errors).Name + " " + typeof(int).FullName);
        Console.WriteLine("  " + new Exception().Message);
        Console.WriteLine("  " + new StockException().Message);
        Console.WriteLine("  " + new KeyNotFoundException().Message);
        Console.WriteLine("  " + new ArgumentNullException("p").Message);
        Console.WriteLine("  " + new Exception("with text"));
        Console.WriteLine("done");
    }
}

class StockException : Exception
{
    public int Count { get; }
    public StockException() { }
    public StockException(string message, int count) : base(message) { Count = count; }
    public StockException(string message, Exception inner) : base(message, inner) { Count = -1; }
}

class Resource : IDisposable
{
    public string Name;
    public Resource(string name) { Name = name; Console.WriteLine("  open " + name); }
    public void Dispose() { Console.WriteLine("  close " + Name); }
}
