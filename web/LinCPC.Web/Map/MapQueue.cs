using System.Diagnostics;
using System.Text.Json;
using LinCPC.Web.Services;
using Microsoft.Extensions.Options;

namespace LinCPC.Web.Map;

/// <summary>Its turn has not come: Message says how long it may take. Who asks again soon has kept the place.</summary>
public sealed class MapWait(string why) : MapFault(why);

/// <summary>
/// Whatever this site asks of OpenStreetMap, tiles and searches alike, stands in one line: what came first goes
/// first, one at a time, and no two begin within a second (Map:Pause). What lies in the store does not come here.
/// What two people want stands in the line once. When the turn comes of something that nobody has asked for in the
/// last 20 seconds, it is left out, since who wanted it looks at something else by now.
///
/// An Amstrad gives a connection up after 20 seconds without a byte, and its window is deaf meanwhile. So nobody is
/// kept waiting here for long (Soon): they are told how far it is and ask again.
/// </summary>
public sealed class MapQueue(IOptions<MapOptions> o, ILogger<MapQueue> log)
{
    const int Most = 120;
    static readonly TimeSpan Gone = TimeSpan.FromSeconds(20), Again = TimeSpan.FromSeconds(15),
                             Near = TimeSpan.FromSeconds(6), Hold = TimeSpan.FromSeconds(8);

    sealed class Job(string name, Func<Task<byte[]>> how)
    {
        public readonly string Name = name;
        public readonly Func<Task<byte[]>> How = how;
        public readonly TaskCompletionSource<byte[]> Done = new(TaskCreationOptions.RunContinuationsAsynchronously);
        public long Wanted = Stopwatch.GetTimestamp();
        public bool Left => Stopwatch.GetElapsedTime(Wanted) > Gone;
    }

    readonly TimeSpan _pause = TimeSpan.FromMilliseconds(o.Value.Pause);
    readonly Queue<Job> _line = [];
    readonly Dictionary<string, Job> _jobs = [];        // those of the line, the one at work, and for a while those that failed
    readonly Lock _lock = new();
    long _last;                                         // when the last one went out
    bool _runs;

    /// <summary>
    /// The end of the line for this, unless it stands there already. It has its place when this returns. One that
    /// failed a moment ago is not tried again: it fails.
    /// </summary>
    public Task<byte[]> Ask(string name, Func<Task<byte[]>> how)
    {
        lock (_lock)
        {
            if (!_jobs.TryGetValue(name, out var job))
            {
                if (_line.Count >= Most)
                    return Task.FromException<byte[]>(new MapWait("Many are waiting for a map"));
                _jobs[name] = job = new Job(name, how);
                _line.Enqueue(job);
                if (!_runs)
                {
                    _runs = true;
                    _ = Task.Run(Run);
                }
            }
            job.Wanted = Stopwatch.GetTimestamp();
            return job.Done.Task;
        }
    }

    /// <summary>Somebody still waits for it.</summary>
    public void Want(string name)
    {
        lock (_lock)
            if (_jobs.TryGetValue(name, out var job))
                job.Wanted = Stopwatch.GetTimestamp();
    }

    /// <summary>The work, which needs these from the line: what comes of it, or MapWait when that takes longer than one can be kept.</summary>
    public async Task<T> Soon<T>(Task<T> work, params string[] names)
    {
        if (!work.IsCompleted && (Far(names) > Near || await Task.WhenAny(work, Task.Delay(Hold)) != work))
            throw new MapWait($"In the queue: about {Math.Max(1, Math.Ceiling(Far(names).TotalSeconds)):0} s");
        return await work;
    }

    /// <summary>
    /// The connection stands and the request goes out now. A new one with its TLS takes a while: counted from its
    /// beginning, the next request would reach them less than a second after this one.
    /// </summary>
    public void Out() => Volatile.Write(ref _last, Stopwatch.GetTimestamp());

    /// <summary>Until the last of these has its turn.</summary>
    TimeSpan Far(string[] names)
    {
        lock (_lock)
        {
            int all = 0, mine = 0;
            foreach (var job in _line.Where(j => !j.Left))
            {
                all++;
                if (names.Contains(job.Name))
                    mine = all;
            }
            return mine * _pause;
        }
    }

    async Task Run()
    {
        for (;;)
        {
            while (Volatile.Read(ref _last) is not 0 and var last && _pause - Stopwatch.GetElapsedTime(last) is { Ticks: > 0 } rest)
                await Task.Delay(rest + TimeSpan.FromMilliseconds(1));
            Job? job;
            bool left;
            lock (_lock)
            {
                if (!_line.TryDequeue(out job))
                {
                    _runs = false;
                    return;
                }
                if (left = job.Left)
                    _jobs.Remove(job.Name);
            }
            if (left)
            {
                job.Done.SetException(new MapWait("It is asked for again"));
                continue;
            }
            Out();
            try
            {
                byte[] got = await job.How();
                Forget(job);
                job.Done.SetResult(got);
            }
            catch (Exception e)
            {
                if (e is HttpRequestException or TaskCanceledException or IOException or JsonException)
                    log.LogWarning("OpenStreetMap, {Name}: {Why}", job.Name, e.Message);
                else
                    log.LogError(e, "OpenStreetMap, {Name}", job.Name);
                _ = Task.Delay(Again).ContinueWith(_ => Forget(job), TaskScheduler.Default);
                job.Done.SetException(e);
            }
        }
    }

    void Forget(Job job)
    {
        lock (_lock)
            _jobs.Remove(job.Name);
    }
}
