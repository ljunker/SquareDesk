# Phone remote control (#44)

Notes from the branch `feature/remote-control`.

## Decisions

- **Its own server.** `EmbeddedServer` (Taminations) stays localhost-only with its Host check.
  `RemoteControlServer` listens on every IPv4 interface, ports 8980–8989, and tries the last
  used port first (saved in the settings), so the phone's home-screen bookmark keeps working.
- **Pairing token instead of a login.** 128 random bits, made on first use, kept in the
  settings, shown only in the pairing dialog (QR code and URL `http://<ip>:<port>/?t=<token>`).
  The page sends it in the `X-Remote-Token` header, never as a cookie, and there are no CORS
  headers, so a web page in some other browser on the network cannot send commands. The
  token is compared in constant time. *New Code...* in the dialog makes a new one.
- **Fixed command list.** `playPause, fadeOut, volumeUp/Down, tempoUp/Down, pitchUp/Down,
  nextSong, previousSong`, mapped in `mainwindow_remote.cpp` to the same functions the hotkeys
  use; next/previous is `loadAdjacentSong()`. Anything else gets 400.
- **Polling, not WebSockets.** The page polls `/api/status` every 500 ms; MainWindow refreshes
  the status on a 500 ms timer while the server runs. That is plenty for a remote and keeps
  the server simple.
- **Addresses.** The dialog offers the Mac's IPv4 addresses, the iPhone hotspot subnet
  (172.20.10.0/28) first, then private networks. Loopback, link-local and point-to-point (VPN)
  interfaces are left out: a VPN tunnel address came first on the development Mac.
- **QR code from Core Image.** `CIQRCodeGenerator` on macOS (`remoteqrcode_mac.mm`), so there is
  no new third-party code. On Linux the dialog shows only the URL.
- **Off by default.** *Preferences > Advanced > Phone remote control*, or *Music > Pair Remote
  Control...*, which offers to turn it on.

## Checked by hand on a Mac

- the page in a phone-sized browser against a mock server (layout, buttons, polling);
- the generated QR code decodes to the pairing URL (Core Image's QR detector).

Still to check on a Mac with the iPhone hotspot: pairing, every button, the status display,
and the macOS firewall prompt on first start.
