using System.Globalization;
using System.Text.Json;

namespace LinCPC.Web.Services;

/// <summary>
/// The site's two languages. The pages are written in English; Lang/el.json has the Greek of each
/// sentence, by the English one. What is missing there comes out in English (tests/web.py looks for it).
/// </summary>
public sealed class Words(IWebHostEnvironment env)
{
    readonly Dictionary<string, string> _greek = JsonSerializer.Deserialize<Dictionary<string, string>>(
        File.ReadAllText(Path.Combine(env.ContentRootPath, "Lang", "el.json")))!;

    public static bool IsGreek => CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "el";

    public string this[string text] => In(IsGreek, text);

    public string this[string text, params object[] args] => string.Format(CultureInfo.CurrentCulture, this[text], args);

    public string In(bool greek, string text) => greek && _greek.TryGetValue(text, out var el) ? el : text;

    public string In(bool greek, string text, params object[] args) => string.Format(CultureInfo.InvariantCulture, In(greek, text), args);
}
