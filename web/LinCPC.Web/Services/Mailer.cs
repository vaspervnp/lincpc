using System.Net;
using System.Net.Mail;
using LinCPC.Web.Data;
using Microsoft.Extensions.Options;

namespace LinCPC.Web.Services;

public sealed class Mailer(IOptions<MailOptions> options, IOptions<SiteOptions> site, Words words, SiteFolders folders,
                           ILogger<Mailer> log)
{
    /// <summary>A mail in the reader's language: a sentence, a link, and who sends it. False: it could not go.</summary>
    public async Task<bool> Send(AppUser to, string subject, string text, string? path = null)
    {
        var o = options.Value;
        string body = words.In(to.Greek, "Hello {0},", to.UserName ?? "") + "\n\n" + words.In(to.Greek, text) + "\n\n"
                      + (path == null ? "" : site.Value.Address.TrimEnd('/') + path + "\n\n")
                      + words.In(to.Greek, "If you did not ask for this, there is nothing you have to do.") + "\n\nLinCPC\n"
                      + site.Value.Address + "\n";
        string head = "LinCPC: " + words.In(to.Greek, subject);
        if (o.Host.Length == 0)
        {
            string file = Path.Combine(folders.Mail, $"{DateTime.UtcNow:yyyyMMdd-HHmmss-fff}-{Guid.NewGuid():N}.txt");
            await File.WriteAllTextAsync(file, $"To: {to.Email}\nSubject: {head}\n\n{body}");
            log.LogWarning("Mail:Host is not set: a mail was written into {File}", file);
            return true;
        }
        try
        {
            using var mail = new MailMessage(new MailAddress(o.From, "LinCPC"), new MailAddress(to.Email!)) { Subject = head, Body = body };
            using var smtp = new SmtpClient(o.Host, o.Port) { EnableSsl = o.Tls, Timeout = 20000 };
            if (o.User.Length > 0)
                smtp.Credentials = new NetworkCredential(o.User, o.Password);
            await smtp.SendMailAsync(mail);
            return true;
        }
        catch (Exception e) when (e is SmtpException or InvalidOperationException or FormatException)
        {
            log.LogError(e, "A mail could not be sent");
            return false;
        }
    }
}
