namespace LinCPC.Fetch;

/// <summary>How PageFetch asks.</summary>
public class FetchOptions
{
    public string Agent { get; set; } = "";                         // the whole User-Agent; each program makes its own if this is empty
    public string Languages { get; set; } = "el,en;q=0.8";          // what the pages are asked for in
    public string[] Also { get; set; } = [];                        // "host:port" of this machine or its network that may be read all the same
    public bool Anywhere { get; set; }                              // the tests': also addresses of this machine and its network
}

/// <summary>The feeds of Feeds.</summary>
public class NewsOptions
{
    public string[] Feeds { get; set; } = [];                       // for everybody, "Name https://...": a name, a blank, the address
    public int Minutes { get; set; } = 20;                          // so long what was fetched serves everybody
}
