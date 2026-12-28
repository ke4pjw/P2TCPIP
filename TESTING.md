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

**PPP over a serial line**, 2026-12-28, P2 at 300 MHz. Windows 11 (ARM) with its own dial-up, over the programming cable at 115200 baud:

| Test | Stack in its own cog | Stack as a task |
|---|---|---|
| Connect | 6.7 s | 6.6 s |
| Web pages, one after another | 10 of 10 | 10 of 10 |
| TCP echo, 60,000 bytes | right, 9.9 KB/s each way | right, 10.0 KB/s each way |
| 2 TCP echoes and 3 web pages at the same time | all right | all right |

The same at 2,000,000 baud, without flow control:

| Test | Stack in its own cog | Stack as a task |
|---|---|---|
| Connect | 6.6 s | 6.6 s |
| TCP echo, 600,000 bytes | right, 177 KB/s each way | right, 150 KB/s each way |
| 2 TCP echoes and 3 web pages at the same time | all right, 91 KB/s each | all right, 91-99 KB/s each |

- `sd_web_server.spin2` with `-D PPP` at 2,000,000 baud: 3 times 16 of 16 files identical, 96-155 KB/s; one file of 58 KB at 182 KB/s.
- The start page shows `Driver: PPP over a serial line`. With the ENC624J600 it shows `ENC624J600`; the other four boards were not looked at.
- UDP echo at 115200 baud, 1 to 1472 bytes: 20 of 20, stack in its own cog. (The echo in `tcpip_demo.spin2` handles 512 bytes at most.)
- `sd_web_server.spin2` with `-D PPP` at 115200 baud: all 16 plain files of the demo site identical, both live pages right, 116 KB in 11.9 s; 6 files at the same
  time identical; a missing page gives 404; `http://p2web.local/` works.
- 30 seconds without traffic: still connected.
- Hanging up resets the P2, as expected on the programming port; the next call then fails with error 692 until the program is loaded again.
- `test/ppp/ppp_test.spin2`, two copies of the driver on one P2: passed at 2 Mbaud and at 115200 baud.
- A line that is dropped without a goodbye, with a test program in place of Windows: the P2 answers the next call at once.
- `sd_web_server.spin2` in flash: Windows hung up and called again 3 times, twice at once and once after 3 seconds. Connected each time, in 6.8 to
  8.8 s, and the page came.
- Not tested: Linux with `pppd`, a second call by Windows without a reset, Windows dialing again by itself after a dropped line, a line that is pulled, long runs, Windows on an Intel or AMD PC.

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
