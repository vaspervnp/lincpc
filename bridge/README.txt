LinCPC Bridge
=============

Web pages, maps and mail for LinCPC on an Amstrad CPC with an M4 Board, or in an emulator. The M4
Board has no TLS, which web and mail servers want today. This program on a PC of the same network
has, and speaks plain http, IMAP and SMTP with LinCPC.

Start it
  Windows    lincpc-bridge-setup.exe makes a service of it. Or by hand, in a terminal:
                 lincpc-bridge --lan
  Linux      ./lincpc-bridge install --lan          runs from now on, whenever you are logged in
             ./lincpc-bridge --lan                  runs in the terminal, until CTRL+C
  macOS      the same as on Linux. If macOS does not want to start it, because it came from the
             internet and Apple does not know who made it:
                 xattr -dr com.apple.quarantine .
             in this folder, if you trust where you have it from.

  Without --lan it is for this PC only, for an emulator that runs here.
  With mail:  lincpc-bridge gmail --lan     (or outlook, yahoo, icloud, or the two servers:
              lincpc-bridge imap.example.com smtp.example.com:587 --lan)
  lincpc-bridge --help has the rest.

  The PC's firewall has to let port 6128 in, and 1143 and 1025 for mail. (The installer for
  Windows does that for private networks.)

In LinCPC
  Once, as root, with this PC's address (127.0.0.1 for an emulator on this PC):
      cpk install bridge
      bridge 192.168.1.10
  Then Web, Maps and News use it. In mail the key a sets the account: your user name is the whole
  address, and the password an app password for Gmail, Outlook, Yahoo and iCloud (made in the
  account's security settings), not the usual one.

  http://127.0.0.1:6128/ on this PC shows what the bridge does and what to type.

Pages that JavaScript makes
  They are opened in Chrome, Chromium or Edge, if this PC has one, without a window and in a
  profile of its own, which has nothing of yours.

What is yours on this PC
  Off until you ask for it, and only for who knows the code that the bridge shows at its start and at
  http://127.0.0.1:6128/ (in LinCPC: bridge 192.168.1.10 CODE). Add to its words:
      --files FOLDER             a folder of this PC: the command pc, PC on the desktop
      --ssh any                  ssh, with this PC's keys
      --assistant ollama         a model on this PC answers questions: ask, Assistant. Also
                                 lmstudio, or claude (at Anthropic, which costs money)
      --calendar icloud --contacts icloud --dav-user YOU --dav-password-file FILE
                                 calendar and contacts the same as there: davsync
      --screen                   this PC's screen on the Amstrad, with its mouse and keys: pcscreen.
                                 Whoever has the code can then do here what you can. --look: to look at
  The service on Windows has an account of its own, which sees neither your folders nor your keys nor
  your screen: for these start the bridge yourself, in its place.
  More: https://github.com/vaspervnp/lincpc/blob/main/docs/PC.md

Finding places in Maps
  Off until you start the bridge with --search osm. Read the usage policy of OpenStreetMap's
  search first: https://operations.osmfoundation.org/policies/nominatim/

Who may use it
  This PC, and with --lan the machines of the home network: there are no accounts. What goes
  between the Amstrad and the PC is plain, the password of the mail too. Keep it to a network whose
  people you trust.

The service on Windows
  LinCPCBridge starts with Windows and again if it fails. Its settings are in lincpc-bridge.conf in
  this folder: run the installer again to change them, or edit the file as administrator and then
      net stop LinCPCBridge
      net start LinCPCBridge
  What it says goes to the Event Viewer: Windows Logs > Application, source LinCPCBridge.

The maps are (c) OpenStreetMap contributors, openstreetmap.org/copyright.
More: https://github.com/vaspervnp/lincpc/tree/main/bridge
