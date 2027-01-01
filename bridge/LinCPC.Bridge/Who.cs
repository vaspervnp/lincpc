using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;

namespace LinCPC.Bridge;

/// <summary>
/// Who may use the bridge: nobody has an account here, so only this PC and the machines of its own network, whatever a router
/// lets through. And no page that stands open in a browser of that network: it could ask in the name of the PC that shows it.
/// </summary>
public static class Who
{
    /// <summary>An address of this PC or of a private network (RFC 1918, 4193, link-local).</summary>
    public static bool Near(IPAddress a)
    {
        if (a.IsIPv4MappedToIPv6)
            a = a.MapToIPv4();
        if (IPAddress.IsLoopback(a))
            return true;
        if (a.AddressFamily == AddressFamily.InterNetworkV6)
            return a.IsIPv6LinkLocal || a.IsIPv6UniqueLocal;
        byte[] b = a.GetAddressBytes();
        return b[0] == 10 || b[0] == 172 && b[1] is >= 16 and < 32 || b[0] == 192 && b[1] == 168 || b[0] == 169 && b[1] == 254;
    }

    /// <summary>
    /// The request is one that an Amstrad makes, or a person who looks at the bridge's own page. What a page of somebody else's makes
    /// a browser ask says so (Sec-Fetch-Site, Origin); and one that has its own name lead here (DNS rebinding) comes with that name.
    /// </summary>
    public static bool Own(HttpRequest q, Settings o)
    {
        string site = q.Headers["Sec-Fetch-Site"].ToString(), origin = q.Headers.Origin.ToString(), host = q.Host.Host;
        if (site is not ("" or "none" or "same-origin") || origin.Length > 0 && origin != "http://" + q.Host)
            return false;
        if (host.Length == 0 || IPAddress.TryParse(host.Trim('[', ']'), out _))
            return true;
        string name = host.ToLowerInvariant().TrimEnd('.'), pc = Environment.MachineName.ToLowerInvariant();
        return name == "localhost" || name == pc || name is var n && (n == pc + ".local" || n == pc + ".lan" || n == pc + ".home" || n == pc + ".home.arpa")
               || o.Names.Contains(name, StringComparer.OrdinalIgnoreCase);
    }

    /// <summary>The addresses by which an Amstrad of the network finds this PC; those with a way out of the network first.</summary>
    public static List<IPAddress> Here()
    {
        try
        {
            return [.. NetworkInterface.GetAllNetworkInterfaces()
                .Where(n => n.OperationalStatus == OperationalStatus.Up && n.NetworkInterfaceType != NetworkInterfaceType.Loopback)
                .Select(n => n.GetIPProperties())
                .OrderByDescending(p => p.GatewayAddresses.Any(g => g.Address.AddressFamily == AddressFamily.InterNetwork && !g.Address.Equals(IPAddress.Any)))
                .SelectMany(p => p.UnicastAddresses).Select(u => u.Address)
                .Where(a => a.AddressFamily == AddressFamily.InterNetwork && Near(a) && a.GetAddressBytes()[0] != 169).Distinct()];
        }
        catch (NetworkInformationException)
        {
            return [];
        }
    }
}
