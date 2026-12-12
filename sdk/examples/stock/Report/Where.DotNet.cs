namespace Stock.Report;

/// Where the program runs. This file is the one .NET compiles (see the project file).
public static class Where
{
    public static string Name => $"on .NET {Environment.Version.Major}, a machine with {Environment.ProcessorCount} processors";
}
