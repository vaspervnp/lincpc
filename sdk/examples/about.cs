// about.cs - what the system says of itself, with the SDK's library LinCPC ("using LinCPC;" brings in
// sdk/cs/lib/LinCPC.cs, and the program carries of it what it uses).
//
//     tools/lcs.py sdk/examples/about.cs -o ABOUT
using System;
using LinCPC;
using static System.Console;

WriteLine($"{Machine.Name} {Machine.Release} on a {Machine.Processor}: {Machine.MemoryK}K in {Machine.Banks} banks, up {Machine.UptimeSeconds / 60} min");
string boards = "";
if (Machine.HasM4)
    boards += " M4";
if (Machine.HasSymbiface)
    boards += " SYMBiFACE";
if (Machine.HasMouse)
    boards += " mouse";
if (Machine.HasClock)
    boards += " clock";
WriteLine("boards:" + (boards == "" ? " none" : boards));
string where = Terminal.IsWindow ? $", a window of desktop {Terminal.Desktop}" : Terminal.IsNetwork ? ", over the network" : "";
WriteLine($"you are {User.Name} on {Terminal.Name}, {Terminal.Columns}x{Terminal.Rows}{where}");
if (Network.IsUp)
    WriteLine($"network: {Network.Address} ({Network.HostName}), gateway {Network.Gateway}, name server {Network.NameServer}");
else
    WriteLine("network: " + (Network.HasBoard ? "down" : "none"));
