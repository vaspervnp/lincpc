using System.Text;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Assistant;

/// <summary>
/// What a model writes, as it comes, in the letters of an Amstrad (plan item 256): the signs of Markdown go, a program between ```
/// stays as it is between two marks, 3 and 4. What is not known yet to be a sign waits for what follows it.
/// </summary>
public sealed class Plain
{
    public const char Code = '\x03', Text = '\x04';
    readonly StringBuilder _wait = new();                   // the beginning of a line, or signs, not decided yet
    bool _begin = true, _code, _think, _stress;
    char _before = ' ';

    public string Add(string s)
    {
        var o = new StringBuilder();
        foreach (char c in s)
            One(c, o);
        return o.ToString();
    }

    public string End()
    {
        var o = new StringBuilder();
        Line(o, true);
        if (_code)
            o.Append(Text);
        _code = false;
        return o.ToString();
    }

    void One(char c, StringBuilder o)
    {
        if (c == '\r')
            return;
        _wait.Append(c);
        if (c == '\n')
        {
            Line(o, false);
            _begin = true;
            return;
        }
        string w = _wait.ToString();
        if (_begin && (w.TrimStart() is var t && (t.Length == 0 || "```".StartsWith(t) || t.StartsWith("```") || !_code && ("<think>".StartsWith(t) || "######".StartsWith(t) || t is "-" or "*" or "+" or "**")) || _think))
            return;
        if (!_code && c is '*' or '`' or '\\' || char.IsHighSurrogate(c))
            return;
        _wait.Clear();
        o.Append(Said(w, _begin));
        _begin = false;
    }

    /// <summary>A line is at its end: fences and a model's loud thinking are lines of their own.</summary>
    void Line(StringBuilder o, bool last)
    {
        string w = _wait.ToString(), t = w.Trim();
        _wait.Clear();
        if (_begin && !_code && t.StartsWith("<think>"))
            _think = true;
        if (_think)
        {
            int i = w.IndexOf("</think>", StringComparison.Ordinal);
            if (i < 0)
                return;
            _think = false;
            w = w[(i + 8)..];
            if (w.Trim().Length == 0)
                return;
        }
        if (_begin && t.StartsWith("```"))
        {
            _code = !_code;
            o.Append(_code ? Code : Text);
            return;
        }
        o.Append(Said(w, _begin));
        _ = last;
    }

    string Said(string s, bool begin)
    {
        if (_code)
            return Letters.Of(s, true);
        if (begin)
        {
            string t = s.TrimStart(' ');
            int k = t.TakeWhile(c => c == '#').Count();
            if (k is > 0 and < 7 && t.Length > k && t[k] == ' ')
                s = t[(k + 1)..];
            else if (t.StartsWith("* ") || t.StartsWith("+ "))
                s = s[..(s.Length - t.Length)] + "- " + t[2..];
            else if (t.Trim() is { Length: > 2 } r && (r.All(c => c == '-') || r.All(c => c == '*') || r.All(c => c == '_')))
                s = "--------\n";
        }
        var o = new StringBuilder();
        for (int i = 0; i < s.Length; i++)
        {
            if (s[i] == '\\' && i + 1 < s.Length && "\\`*_{}[]()#+-.!|<>$".Contains(s[i + 1]))
                o.Append(s[++i]);
            else if (s[i] == '*' && i + 1 < s.Length && s[i + 1] == '*')
                i++;                                        // (bold)
            else if (s[i] == '`')
                continue;
            else if (s[i] == '*' && (_stress || _before is ' ' or '(' or '"' or '\n' && i + 1 < s.Length && s[i + 1] is not (' ' or '\n' or '=')))
                _stress = !_stress;                         // (*stress*, not 2 * 3)
            else
                o.Append(s[i]);
            if (o.Length > 0)
                _before = o[^1];
        }
        if (s.EndsWith('\n'))
            _stress = false;
        return Letters.Of(o.ToString(), true);
    }
}
