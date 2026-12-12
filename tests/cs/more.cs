// more.cs - the corners: ref and out, switch on numbers and characters, a namespace, int Main
using System.Text;

namespace Corners
{
    enum Level { Low = 1, Mid, High }

    class Pair
    {
        public int A, B;
        public static int Made;
        public Pair(int a, int b) { A = a; B = b; Made++; }
        public void Swap() { Swap(ref A, ref B); }
        public static void Swap(ref int x, ref int y) { int t = x; x = y; y = t; }
        public bool Split(int total, out int half, out int rest)
        {
            half = total / 2;
            rest = total - half;
            return total % 2 == 0;
        }
        public Pair Bigger(Pair other) => other == null || A + B >= other.A + other.B ? this : other;
    }

    class Program
    {
        static int calls = Start(40);
        static readonly string[] Names = { "zero", "one", "two" };

        static int Start(int n) => n + 2;

        static string Kind(char c)
        {
            switch (c)
            {
                case 'a': case 'e': case 'i': case 'o': case 'u':
                    return "vowel";
                case ' ':
                    return "blank";
                default:
                    if (char.IsDigit(c)) return "digit";
                    return char.IsLetter(c) ? "consonant" : "other";
            }
        }

        static string Size(int n)
        {
            string s;
            switch (n)
            {
                case 0: s = "none"; break;
                case 1: s = "one"; break;
                case 100000: s = "a hundred thousand"; break;
                case -1: s = "less than none"; break;
                default: s = n < 0 ? "negative" : "many"; break;
            }
            return s;
        }

        static int Main(string[] args)
        {
            var p = new Pair(3, 9);
            p.Swap();
            int h, r;
            bool even = p.Split(11, out h, out r);
            Console.WriteLine($"{p.A} {p.B} {even} {h} {r} {p.Split(8, out int h2, out _)} {h2}");
            int x = 1, y = 2;
            Pair.Swap(ref x, ref y);
            Console.WriteLine($"{x} {y} {p.Bigger(new Pair(20, 1)).A} {p.Bigger(null!).A} {Pair.Made} {calls}");
            Console.WriteLine($"{Kind('e')} {Kind('x')} {Kind('7')} {Kind(' ')} {Kind('?')}");
            Console.WriteLine($"{Size(0)}, {Size(1)}, {Size(100000)}, {Size(-1)}, {Size(-7)}, {Size(12)}");
            Pair? nothing = null;
            Pair same = p;
            Console.WriteLine($"{nothing is null} {p is not null} {object.ReferenceEquals(p, same)} {default(int)} {nameof(Pair)}");
            Level lv = Level.Mid;
            lv++;
            Console.WriteLine($"{lv} {(int)lv} {Level.Low < Level.High} {lv == Level.High} {(Level)1}");
            var sb = new StringBuilder("start");
            sb.AppendLine().Append(12).Append('!').AppendLine("end");
            string text = sb.ToString();
            sb.Clear();
            sb.Append(text.Length);
            Console.WriteLine($"{text.Replace("\n", "/")} {sb} {string.Concat("a", "b", "c")} {Environment.NewLine.Length}");
            var list = new List<short>(8) { 3, -4 };
            list.Add(5);
            short sum = 0;
            foreach (short v in list) sum += v;
            ushort big = 65000;
            uint wide = (uint)big * 70000;
            Console.WriteLine($"{sum} {list.Count} {big + 1000} {wide} {wide / 7} {255.ToString("X4")} {args.Length}");
            GC.Collect();
            Console.WriteLine($"{Names[2]}{Names.Length} {args[1].ToUpper()} {(args[0] == "one" ? "first" : "?")} {int.MaxValue / -1}");
            return args.Length == 2 ? 0 : 1;
        }
    }
}
