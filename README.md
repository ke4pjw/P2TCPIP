# P2 Unified TCP/IP Stack

**P2TCPIP** puts a Parallax Propeller 2 on the network. It is a TCP/IP stack in software, written in Spin2 and PASM2, and it works the same
way with five different Ethernet chips.

Version 20261227.1.1 · MIT License · Copyright (c) 2026 Terry E. Trapp, KE4PJW

## Why

Most Ethernet libraries belong to one chip. Change the chip, and you change your program. This project separates the two:

- **Your program does not depend on the chip.** You choose a driver and its pins when the program starts. Everything after that is the same.
- **It is easy to use.** A web server, a UDP listener or a TCP client is a short, ordinary Spin2 program.
- **It uses few cogs.** The driver has one cog, the stack another. Many connections can share a single cog as cooperative tasks. To save a
  cog, the stack can run as a task inside your own.
- **Any cog can use the network.** Objects in different cogs share the same running stack.

## Supported Ethernet chips

| Chip | Connection | Driver | Driver cogs |
|---|---|---|---|
| Microchip **LAN8720** (ManAtWork's Ethernet PHY Accessory Board) | RMII, 8 pins | `eth_lan8720.spin2` | 2 |
| Microchip **ENC624J600 / ENC424J600** | SPI, 4 pins | `eth_enc624j600.spin2` | 1 |
| WIZnet **W5500** | SPI, 4 pins and reset | `eth_wiznet.spin2` | 1 |
| WIZnet **W6100** | SPI, 4 pins and reset | `eth_wiznet.spin2` | 1 |
| WIZnet **W6300** | Quad SPI, 6 pins and reset | `eth_wiznet.spin2` | 1 |

The LAN8720 has no buffer for frames, so it needs a second cog. **The hardware TCP/IP stack in the WIZnet chips is not used**:
their socket 0 runs in MACRAW mode and only passes raw Ethernet frames. The P2 does all of the TCP/IP in software, so every chip behaves the
same, and the chip's 8 hardware sockets are not a limit. The ENC424J600 uses the same driver but has not been tested.

No Ethernet chip? `ppp_serial.spin2` connects the P2 to a computer over a serial line with PPP, such as the USB cable that loads your programs.
It is new: tested with Windows 11, not yet with Linux. See [GUIDE.md](GUIDE.md).

## The multitasking web server

`sd_web_server.spin2` serves a web site from a FAT32 SD card. Six tasks in one cog listen at the same time, so a slow visitor does not hold up
the others, and your own code runs in that cog too.

![The P2 as drawn on the demo site](sdcard/PICS/CHIP.PNG)

| | |
|---|---|
| Listening tasks | 6, all on the same port, in the program's own cog |
| Connections | 6 served at once; the stack has 8 TCP sockets, so 2 more can wait |
| Port | 80, or any other |
| Cogs in total | 4: program and web server, network, SD card, Ethernet driver (5 with the LAN8720) |
| Hub RAM | About 211 KB for the whole program, including 8 TCP sockets |
| Requests | `GET` and `HEAD`, HTTP/1.1, one per connection |
| Speed | 800 to 864 KB/s with 6 requests at once, on all five chips at 300 MHz |
| File types | 48 extensions, among them HTML, CSS, JavaScript, JSON, PNG, JPEG, GIF, SVG, ICO, MP3, MP4, PDF and fonts |
| Default documents | `INDEX.HTM`, `INDEX.P2P`, `INDEX.TXT`, in every folder |
| Live values | `<%=@NAME%>` in a `.P2P` page becomes a text or number from your program; up to 32 names |
| Error pages | Your own for 400, 404, 405, 414 and 500 |
| Address and name | From DHCP, and `http://p2web.local/` by mDNS |
| Time limits | 5 seconds for a silent visitor, 15 seconds for one that takes no data |
| SD card | FAT32, names of 8.3 characters. It can be taken out and put back while the server runs |
| Not included | HTTPS, forms and uploads, long file names |

A demo site with error pages is in the folder `sdcard`. `tools/Send-SdFiles.ps1` copies it to the card without taking the card out of the P2.

## What the stack does

- TCP client and server, UDP, ARP, IPv4 and ping
- DHCP, mDNS and DNS as small services in the network cog
- E1.31 (sACN) lighting data, straight from the receive buffer

It does not have IPv6, IP fragments, IGMP, TCP window scaling or TLS.

## Getting started

You need [Spin Tools](https://github.com/maccasoft/spin-tools) 0.57.3 or later, a Propeller 2 at 200 MHz or more, and one of the chips above.

```spin2
CON
  _clkfreq = 300_000_000

OBJ
  eth : "eth_lan8720"                   ' the only lines that depend on the chip: this one ...
  net : "p2_tcpip"

VAR
  long  netMem[net.DEFAULT_LONGS]       ' memory for 4 TCP and 4 UDP sockets

PUB main()
  eth.setPins(0)                        ' ... and this one.  WIZnet chips also need net.setMac()
  if net.start(eth.driver(), @netMem, net.ip4(192,168,1,50), net.ip4(255,255,255,0), net.ip4(192,168,1,1)) < 0
    repeat                              ' no board, no MAC address or no free cog
  repeat                                ' the P2 now answers ping
```

Then open one of the programs in `examples`, such as `web_page.spin2`, or load the web server:

    spinc -d -r -p COM6 -t sd_web_server.spin2

[GUIDE.md](GUIDE.md) shows how to do everything else.

## What is in the project

| File | What it is |
|---|---|
| [GUIDE.md](GUIDE.md) | How to use the library: all calls, all errors, help when it does not work |
| [DESIGN.md](DESIGN.md) | How it is built, and what a driver for another chip must provide |
| [TESTING.md](TESTING.md) | What was tested, with results, and what was not |
| [CHANGELOG.md](CHANGELOG.md) | Versions |
| `examples` | Short programs: web page (one for each chip), TCP client, UDP echo, E1.31, DHCP and name, DNS |
| `p2_tcpip.spin2` | The stack |
| `eth_*.spin2` | The Ethernet drivers |
| `ppp_serial.spin2`, `tools/windows/p2ppp.inf` | PPP over a serial line, and what Windows needs for it |
| `net_dhcp.spin2`, `net_mdns.spin2`, `net_dns.spin2` | The services |
| `sd_web_server.spin2`, `http_files.spin2` | The web server: the program, and the object to use in your own |
| `tcpip_demo.spin2` | Web page, TCP and UDP echo, and E1.31 counter in one cog |

## State of the project

All five chips pass the same web server tests at 300 MHz. Not tested yet: runs of an hour or more, and 200 MHz with the LAN8720 and
ENC624J600. Known open point: in 2 of 15 test runs, one web request took a second longer than it should. [TESTING.md](TESTING.md) has the details.

## License

MIT, see [LICENSE](LICENSE). Copyright (c) 2026 Terry E. Trapp, KE4PJW.

Parts are the work of others, also under the MIT License: Nicolas Benezan (ManAtWork) and Jesse Burt for the LAN8720 receive and transmit
method, Chris Gadd and Stephen M Moraco for the SD card driver, Jon McPhalen for the string, number and serial objects, and Robert Quattlebaum
for MD5. [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) has their notices.

Propeller and Parallax are trademarks of Parallax Inc. This project is not made or endorsed by Parallax. All other names belong to their owners.
