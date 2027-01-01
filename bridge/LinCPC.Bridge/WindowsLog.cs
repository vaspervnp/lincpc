using System.Runtime.Versioning;

namespace LinCPC.Bridge;

[SupportedOSPlatform("windows")]
static class WindowsLog
{
    /// <summary>What the service says goes to the Event Viewer: Windows Logs, Application.</summary>
    public static void Add(ILoggingBuilder l) => l.AddEventLog(new Microsoft.Extensions.Logging.EventLog.EventLogSettings { SourceName = "LinCPCBridge" });
}
