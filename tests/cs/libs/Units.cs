// Units.cs - a library for tests/cs/usings.cs: one that another library uses
namespace Units
{
    public static class Length
    {
        public const string Unit = "mm";
        public static int FromCm(int cm) => cm * 10;
        public static string Show(int mm) => mm + " " + Unit;
    }

    // nothing uses this class: it stays out of the program
    public class Furlong
    {
        public int Yards = 220;
        public int Feet() => Yards * 3;
    }
}
