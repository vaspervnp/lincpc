// Boot.cs - the entry point of a LinCPC program on the PC (tools/pccs.py makes it the StartupObject); it
// calls the program's own Main (or its top-level statements).
//
// macOS lets only the process's first thread have windows, so there the program runs on a thread of its
// own, and the first thread waits: for the program's end, or for its Screen.Open, and then runs the
// window (Window.cs) for the rest. On Linux and Windows the program keeps the first thread and the
// window gets one of its own.
using System;
using System.Linq;
using System.Reflection;
using System.Runtime.ExceptionServices;
using System.Threading;
using System.Threading.Tasks;

namespace LinCPC.Pc
{
    public static class Boot
    {
        public static bool MacMode;
        internal static readonly ManualResetEventSlim WantWindow = new ManualResetEventSlim();
        static readonly ManualResetEventSlim done = new ManualResetEventSlim();
        static int code;

        static MethodInfo Entry()
        {
            foreach (var t in typeof(Boot).Assembly.GetTypes())
            {
                if (t.Namespace != null && t.Namespace.StartsWith("LinCPC"))
                    continue;
                var m = t.GetMethods(BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic)
                         .FirstOrDefault(x => x.Name == "Main" || x.Name == "<Main>$");
                if (m != null)
                    return m;
            }
            throw new MissingMethodException("The program has no Main.");
        }

        static int Run(MethodInfo m, string[] args)
        {
            object r;
            try
            {
                r = m.Invoke(null, m.GetParameters().Length == 0 ? null : new object[] { args });
            }
            catch (TargetInvocationException e)
            {
                ExceptionDispatchInfo.Capture(e.InnerException).Throw();
                throw;
            }
            if (r is Task task)
            {
                task.GetAwaiter().GetResult();
                r = task.GetType().GetProperty("Result")?.GetValue(task);
            }
            return r is int i ? i : 0;
        }

        public static int Main(string[] args)
        {
            var m = Entry();
            bool headless = System.Environment.GetEnvironmentVariable("LINCPC_HEADLESS") == "1";
            if (!OperatingSystem.IsMacOS() || headless)
                return Run(m, args);
            MacMode = true;
            var program = new Thread(() =>
            {
                code = Run(m, args);
                done.Set();
                WantWindow.Set();
            }) { IsBackground = true };
            program.Start();
            WaitHandle.WaitAny(new[] { WantWindow.WaitHandle });
            if (!done.IsSet)
                Window.RunHere();               // the window, on this first thread, until it closes
            done.Wait();
            Cpc.Dump();
            return code;
        }
    }
}
