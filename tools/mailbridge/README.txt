LinCPC MailBridge
=================

LinCPC's mail (on an Amstrad CPC with an M4 Board, or in the 1984 emulator) speaks plain IMAP and
SMTP, since the M4 Board has no TLS, and mail services take nothing but TLS. MailBridge, a Windows
service on this PC, takes the CPC's plain connections and makes TLS ones to your mail service.

The service
  MailBridge starts with Windows (Services: "LinCPC MailBridge") and again if it fails. Its settings
  are in mailbridge.conf, in this folder: the mail service and the two ports, as its command line
  (mailbridge --help). To change them, run the installer again, or edit the file as administrator
  and then, in a Command Prompt as administrator:
      net stop MailBridge
      net start MailBridge
  What it does (each connection, and why one failed) goes to the Event Viewer: Windows Logs >
  Application, source MailBridge.

In LinCPC
  In mail, the key a sets the account (or ~/.mailrc by hand):
    the bridge: on
    its PC: this PC's address (127.0.0.1 for the 1984 emulator on this PC), and the two ports
            (1143 for IMAP and 1025 for SMTP, unless you chose others)
    your user name: the whole address, user@gmail.com
    your password: an app password for Gmail, Outlook, Yahoo and iCloud (made in the account's
            security settings), not the usual one

A real CPC on the network
  The installer's "home network" choice makes the bridge listen on every address of this PC and
  opens the two ports in Windows Firewall for private networks: the network has to be a private
  one (Settings > Network > its properties). Anyone on that network can use the bridge, and the
  password travels in the clear between the CPC and this PC, as on any plain connection: keep it
  to a home network.

Run by hand
  mailbridge gmail           (or outlook, yahoo, icloud)
  mailbridge imap.example.com smtp.example.com:587
  with the service stopped, or other ports (--imap-port, --smtp-port), since two cannot listen on
  the same ones. Ctrl+C ends it.
