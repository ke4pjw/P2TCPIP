# Testing

What was tested, how, and what was not. The bench: Propeller 2 at 300 MHz, one network cable straight to a Windows PC.

## Bringing up a board

1. Set `PHY_BASE` and the addresses in `tcpip_demo.spin2`. Compile with debug on.
2. "MAC ..." appears: the EEPROM and PHY answer.
3. "link up" appears with a cable plugged in.
4. "receiver good" counts up. If only "errors" counts up, suspect receive timing or pin order.
5. `ping` works: transmit is good.
6. Open the web page, then try the echo ports.

Run at 200 MHz or more. The link is advertised as 100 Mbit full duplex only.

## Results

### On hardware

2026-12-26, P2 at 300 MHz, board cabled straight to a PC, each test a few seconds long:

| Test | Result |
|---|---|
| Ping, 8 to 1400 bytes | pass |
| UDP echo, one at a time | 2930 of 2930 |
| 2400 pairs of back-to-back frames | none lost |
| 638 byte UDP packets into a handler, bursts of 8, 40 bursts/s | 1280 of 1280 |
| 2 TCP echoes at the same time | data correct, about 1050 KB/s each |
| UDP echo + 2 TCP echoes + web pages at the same time | all correct; receive ring full 36 times |

The same tests passed again on 2026-12-27 after the move to shared state, with TCP echo at about 1040 KB/s each.
With the stack in its own cog, which is now the default, TCP echo reaches about 1550 KB/s on each of two connections.
`test/shared` also passed: four cogs using the stack at the same time, with outgoing connections. See `DESIGN.md`.

DHCP and mDNS were tested against a small DHCP server written for the test and Windows' own name lookup, not yet
against a real router. See `DESIGN.md`.

Not tested on hardware: 200 MHz with the LAN8720 or ENC624J600 (the WIZnet chips were), long runs.

Web server for an SD card (`sd_web_server.spin2`, 2026-12-27, LAN8720, 300 MHz, 32 GB card): 60 of 60 checks and 180 of 180 files with
6 requests at once, 864 KB/s (723 KB/s after `runAsTask()`). Without a card it answers 503 and tries again; pulling the card
while it runs and putting it back worked too. Not tested: long runs, 200 MHz.

The same server and site on the other chips, with address and name from DHCP and mDNS. Every run: 60 of 60 checks, 180 of 180 files.

| Chip | Runs | Network in its own cog | After `runAsTask()` |
|---|---|---|---|
| W6100, SPI | 4 | 840-848 KB/s | 728 KB/s |
| W6300, quad SPI | 5 | 852 KB/s | 684-727 KB/s |
| W5500, SPI | 3 | 842-847 KB/s | 723 KB/s |
| ENC624J600, SPI | 3 | 802-804 KB/s | 717 KB/s |

In 2 of these 15 runs (W6100, W6300) one request took a second longer; that first W6100 run made 495 KB/s. The cause is not known.
Perhaps a connection request that was not answered: Windows repeats it after 1 second.

### In an emulator

Before the receiver was changed on 2026-12-26 to accept back-to-back frames; not repeated since. The
compiled program, including the Spin2 v55 interpreter and this driver, was run in a P2 emulator with a
model of the PHY, MDIO, MAC EEPROM and RMII timing, connected to Linux.

| Test | Result |
|---|---|
| Ping, 8 to 1400 bytes | pass |
| 2 x 100 KB TCP echo + 20 web pages + UDP + outgoing 102 KB, at the same time | pass |
| Same with 2% and with 10% packet loss each way | all TCP data correct |
| Receiver that stops reading for 4 s; 12 aborted connections | pass |
| 638 byte UDP packets into a handler (estimated cycle counts) | about 9,000/s at 200 MHz, 13,000/s at 300 MHz |

The emulator cannot show electrical or smart pin timing problems, and it holds frames back when the
receive ring is full, where a real network would lose them.

To repeat these tests: `sudo bash run_tests.sh test_net.binary` in the folder `test`, on Linux or WSL2 with gcc and Python 3. Make
`test_net.binary` first, in the main folder:

    spinc -L . -b -o test/test_net test/test_net.spin2
