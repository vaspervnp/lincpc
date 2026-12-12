using LinCPC;

namespace Stock.Report;

/// Where the program runs. This file is the one lcs compiles (see the project file); it asks the
/// LinCPC library, which .NET does not have.
public static class Where
{
    public static string Name => $"on {Machine.Name}, a machine of {Machine.MemoryK}K";
}
