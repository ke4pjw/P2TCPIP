# Changelog

Versions are `date.release.build`: the date as year, month and day, then the release and the build of that release.

## 20261227.1.1

First public release.

- TCP (client and server), UDP, ARP, IPv4 and ping
- Drivers for the LAN8720, ENC624J600/424J600, W5500, W6100 and W6300
- Services: DHCP, mDNS (`name.local`) and a DNS resolver
- Multitasking web server for the files on an SD card, with live values in pages, and a demo site
- `net.version()` returns the version
