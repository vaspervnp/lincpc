# mail: email on LinCPC

`mail` reads and writes email in two places:

- **local mail** between the users of the system, as Unix has it: every user has a mailbox, `/var/mail/NAME`, and an address without `@` (or `name@lincpc`) is one of them. No network needed.
- **a real mailbox** (Gmail, Outlook, your provider) over IMAP and SMTP, through a small program on a PC, `tools/mailbridge.py`, because the M4 Board has no TLS and mail services accept nothing else; or, with the bridge off, straight to a server that takes plain IMAP and SMTP (one of your own at home, say).

It is the package `mail` (on the network and on the net disc, `dist/lincpc-net.dsk`): `cpk install mail`, as root. It needs a RAM expansion (56K, 80 pages of memory). Installing it also makes `/var/mail` and a mailbox for every user (`mail --setup`; run it again as root after adding a user).

## On the screen

```
cpc@lincpc:/home/cpc$ mail
```

```
 Local mail of cpc (3, new 1)   TAB: IMAP   b: bridge on
N   1 root@lincpc          Lunch on Friday?                                  15 Dec 13:38
    2 guest@lincpc         Your file                                         14 Dec 09:12
```

| key | |
|---|---|
| UP, DOWN, PAGE keys | choose a message |
| RETURN | read it (SPACE / - a screen, UP / DOWN a line, r reply, d delete, q back) |
| c | write a new one |
| r | reply to the chosen one (its text quoted) |
| d | delete it (local: when you leave the mailbox; `u` takes it back before) |
| TAB | local mail / the IMAP INBOX |
| g | look for new mail |
| a | the account: asks its settings and writes `~/.mailrc` |
| b | the bridge on / off: IMAP and SMTP through mailbridge, or straight to the servers (saved in `~/.mailrc`) |
| q | quit |

Writing: `To:` and `Subject:` are asked on the status line (several addresses with commas between them), then the text is written as in an editor: the cursor keys, HOME, END, DEL and the key that rubs out move and change it, RETURN starts a new line. **CTRL+X** sends, **ESC** gives up. A message holds up to 3,000 bytes of text.

Reading: what comes as plain text is shown as it is; a message of several parts shows its text part and names its attachments (`Attached: invoice.pdf`; they are not saved). A message that is only HTML is turned into text. Quoted-printable and base64 are decoded, and the character sets UTF-8, ISO-8859-1 (and Windows' Western) and ISO-8859-7 (Greek, and Windows' Greek) become UTF-8, which a language pack shows (USAGE.md 21). From an IMAP mailbox the first 24K of a message are fetched.

## From the command line

```
mail -s "Lunch" cpc guest < note.txt        send standard input (local users, or addresses with @)
echo "Done." | mail -s "Build" me@example.com
mail -H                                     the list of your local mailbox
mail -p 1                                   message 1 of it, as text (1 is the newest)
mail -H -i, mail -p 1 -i                    the same for the IMAP INBOX
mail -p 1 -w 56                             so wide (20 to 79 columns)
mail -d 2                                   deletes message 2 (local: at once; IMAP: on the server)
mail -r 1                                   a reply to message 1: To, Subject with Re:, its text quoted
mail -T                                     the list for a program: flags (N, r), from, subject, date,
                                            TABs between
mail -c FILE, mail -f MBOX                  another account file, another mailbox file
```

## On the desktop

**Contacts.** The people of `~/.contacts` ([DESKTOP.md](DESKTOP.md), Contacts) can be written to by name: the beginning of a name and TAB at `To:` put the address there, TAB again the next one's; `mail -s Hello maria < letter` finds it too, if there is no user `maria` and one contact alone begins so.

**Mail** (`deskmail`, the package `deskmail`, in the start menu under Internet) is a window over these commands: the list, a message, a new one or a reply written in Notepad's editor (`To:` and `Subject:` lines, an empty line, the text; CTRL+X sends), `d` twice deletes, TAB switches between local mail and the IMAP INBOX. `mail` runs while the window waits, so its 80 pages do not stay beside the desktop. The account is the one `a` writes; the password must be in `~/.mailrc`, as the window has nobody to ask. [DESKTOP.md](DESKTOP.md) has its keys.

## A real mailbox

1. **On a Windows PC**, the simplest: `mailbridge-setup.exe` (built by `make mailbridge-setup` into `dist`) installs MailBridge as a Windows service, started with Windows: the bridge in C# (`tools/mailbridge`), with .NET 10 inside it, so nothing else needs installing. It asks for the mail service (Gmail, Outlook, Yahoo, iCloud, or the IMAP and SMTP servers of another), whether the CPC is the 1984 emulator on this PC or a real one on the home network (then it listens on every address and opens the two ports in Windows Firewall for private networks) and the two ports (1143 and 1025). The answers go to `mailbridge.conf` in its folder, the same options as the command line below; running the installer again changes them. What it does goes to the Event Viewer (Windows Logs > Application, source MailBridge). The same program runs by hand too, on Windows or on any PC with .NET 10 (`dotnet run --project tools/mailbridge -- gmail`).

   **On any PC** (the one that runs the 1984 emulator, or any PC on the CPC's network) with Python 3:

   ```
   python3 tools/mailbridge.py gmail
   IMAP: 127.0.0.1:1143 -> imap.gmail.com:993 (TLS)
   SMTP: 127.0.0.1:1025 -> smtp.gmail.com:465 (TLS)
   ```

   The presets are `gmail`, `outlook`, `yahoo` and `icloud`; any other service is `python3 tools/mailbridge.py imap.example.com smtp.example.com:587`. Port 993 and 465 are TLS from the start, 143 and 587 plain first and then STARTTLS, which the bridge does itself. The server's certificate is checked.

   It listens on `127.0.0.1`: in the 1984 emulator on the same PC that is enough. A real CPC on the network needs `--listen 0.0.0.0`, and the PC's firewall must let the ports in. Between the CPC and the PC the password travels in the clear, as on any plain connection: keep that to a network you trust.

2. **In LinCPC**, the account: `a` in `mail` asks for it and writes `~/.mailrc` (only you can read it). First it asks whether to go through the bridge (`y`); then the bridge's PC and its two ports:

   ```
   from    Maria Papadaki <maria@example.com>
   bridge  on
   via     127.0.0.1 1143 1025
   user    maria@example.com
   pass    abcd efgh ijkl mnop
   tz      +0200
   ```

   Without `pass` the password is asked each time. `tz` is the zone of LinCPC's clock, for the `Date:` of what you send.

3. **The password.** Gmail, Outlook, Yahoo and iCloud do not take your own password from a program like this: make an *app password* in the account's security settings (Gmail: Google Account, Security, 2-Step Verification, App passwords) and use that. IMAP must be on in the mailbox's settings.

What `mail` does there: the newest 40 messages of the INBOX, read ones marked as read on the server, a deleted one deleted there (`\Deleted` and `EXPUNGE`; Gmail keeps it in All Mail); sent mail goes out through the SMTP server, with your `from`, and the service keeps a copy in Sent as it does for any client. One account, the INBOX only.

## Without the bridge

A server that takes IMAP and SMTP without TLS (a mail server of your own on the home network, a test server) needs no bridge. Answer `n` to the first question of `a`, then give the servers themselves (IMAP port 143, SMTP 25 or 587 as the server has it):

```
bridge  off
imap    mail.home.lan 143
smtp    mail.home.lan 25
```

`b` in the list switches between the two at any time and saves it; both settings stay in `~/.mailrc`, so going back is one key. The top line says which is on. Without the bridge, the password goes over the network as it is: the big services (Gmail, Outlook ...) take nothing without TLS, so for them the bridge stays on. An account file of `mail` 1.0 (no `bridge` line, `imap` and `smtp` pointing at the bridge) works as it was: it is read as bridge off, straight to those addresses, which are the bridge's.

## Local mail

Every user has `/var/mail/NAME`, `rw--w--w-`: its owner reads it, anyone may add to it, nobody else reads it. `/var/mail` is `rwxrwxrwt`. The file is an mbox: messages one after the other, each after a line `From sender date`; a line of a text that starts with `From ` is written `>From `. A message read gets `Status: RO`, deleted ones go when you leave the mailbox. Messages that come while you read are kept. `/var` is in RAM and saved with the rest (USAGE.md 12).

## Testing it

`make test-mail` builds `mail` with g++ and puts it through local mail, MIME (quoted-printable, base64 in Greek, HTML only, an attachment, encoded words), the screen driven by keys, and IMAP and SMTP through `mailbridge.py` against fake servers with TLS and STARTTLS (a certificate made for the test), and with the bridge off straight to a plain IMAP and SMTP server (`b` and `a` on the screen switch it); the C# bridge (`tools/mailbridge`, built with `dotnet` when there is one) set by its `mailbridge.conf`, as the Windows service is, with IMAP, SMTP over STARTTLS and a certificate it cannot trust refused; then installs it in the headless emulator, has root write to cpc and to itself on the command line and from the screen's editor, and checks that cpc reads its mail and cannot read root's.
