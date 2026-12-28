# Changelog

Versions are `date.release.build`: the date as year, month and day, then the release and the build of that release.

## 20261228.1.2

- `tools/windows/New-P2Connection.ps1` works without `-Phonebook`: it stopped with error 621

## 20261228.1.1

- `ppp_serial.spin2`: PPP over a serial line in place of an Ethernet chip, tested with Windows 11. Existing programs work as before
- `sd_web_server.spin2` can use PPP: compile with `-D PPP`
- Every driver has `name()`, a text with the driver's name. The start page of the demo site shows it as `<%=@DRIVER%>`. Put the new `INDEX.P2P` on the
  card together with the new program: the older program leaves `<%=@DRIVER%>` on the page as it is
- Example `web_page_ppp.spin2`, `tools/windows/p2ppp.inf`, which lets Windows dial over a plain serial cable, and
  `tools/windows/New-P2Connection.ps1`, which makes the connection

## 20261227.1.1

First public release.

- TCP (client and server), UDP, ARP, IPv4 and ping
- Drivers for the LAN8720, ENC624J600/424J600, W5500, W6100 and W6300
- Services: DHCP, mDNS (`name.local`) and a DNS resolver
- Multitasking web server for the files on an SD card, with live values in pages, and a demo site
- `net.version()` returns the version
