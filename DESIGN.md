# P2 Unified TCP/IP Stack: design

**Status: main decisions made 2026-12-26. Steps 1 to 16 are done; the stack runs on the LAN8720, ENC624J600, W6100, W6300 and W5500.** Names and calls can still change.

## Objective (Terry E. Trapp, KE4PJW, 2026-12-27)

**One TCP/IP stack that works with any of several Ethernet drivers. The application, such as a web server, is
completely independent of the Ethernet chip.**

| Tier | Runs in | Contains |
|---|---|---|
| Application | the top program's cogs | Web server and the like. Knows sockets and services, never the chip |
| Stack and services | one cog | ARP, IPv4, ICMP, UDP, TCP; DHCP, mDNS, DNS resolver and others, which the application may call |
| Driver | one cog; two only for the LAN8720 | All low-level communication with the chip |

This goes before "as few cogs as possible". Only the setup in the top program names the driver and its pins.

Where the code stands:

| Part of the objective | Today |
|---|---|
| Stack and services know no chip | Met: they contain no chip name or pin |
| Application code is the same for every chip | Met: the web servers are objects without a driver, and the same file runs on both (step 8). The short examples still hold setup and application in one file |
| Stack in its own cog | Met by default. `runAsTask()` remains as an option |
| Services in the stack's cog | Met: DHCP, mDNS and the DNS resolver (step 11) |
| Low-level communication in the driver's cog | Met, but the LAN8720 needs two cogs: a receiver and a sender (step 10). The ENC624J600 needs one (step 9) |

Steps 8 to 11 closed the gaps; their results are below.

## Goal

Make it easy to write Spin2 programs that use Ethernet:

- Any cog can open, read, write and close sockets.
- ARP, ping replies and all TCP/UDP bookkeeping happen out of sight.
- Application code stays in the application's own cogs.
- The TCP/IP stack is separate from the Ethernet chip, so other chips can be used, such as the ENC624J600.

## Decided

- **Both modes** (Terry E. Trapp, KE4PJW, 2026-12-26): the stack gets its own cog by default, and can run as a task in the
  caller's cog instead.
- **Room for small helper services** in the network cog, such as mDNS, DHCP and DNS registration (Terry E. Trapp, KE4PJW,
  2026-12-26: "may want to"). See Helper services.
- **DNS registration goes through DHCP** (Terry E. Trapp, KE4PJW, 2026-12-26): the DHCP request carries the host name and the
  DHCP server registers it. The library does not update DNS servers directly.
- **Socket buffers** live in memory the program passes to `start()` (Terry E. Trapp, KE4PJW, 2026-12-26). See Memory.
- **The chip is chosen** by passing `eth.driver()` to `start()` (Terry E. Trapp, KE4PJW, 2026-12-26). See Driver interface.
- **The UDP handler stays** as an advanced option; `udpRecv()` is the normal way (Terry E. Trapp, KE4PJW, 2026-12-26).

## Layers

| Layer | File | Job |
|---|---|---|
| Application | the user's program | Uses sockets or a helper |
| Helpers, later | one file per protocol | Web server, E1.31: run in the application's cogs |
| Services | one file per service | DHCP, mDNS, DNS registration: run in the network cog |
| Stack | `p2_tcpip.spin2` | Sockets, TCP, UDP, ICMP, ARP, IPv4 |
| Driver | `eth_lan8720.spin2`, others | Raw frames, link status, MAC address |

A layer only calls the one below it. The stack must not contain a pin number or a chip name.

## Cogs

| Setup | Driver | Stack | Application | Smallest total |
|---|---|---|---|---|
| LAN8720, since step 10 | 2 | 1 | 1 | 4 |
| LAN8720, task option | 2 | shares the application's cog | 1 | 3 |
| ENC624J600, since step 9 | 1 | 1 | 1 | 3 |
| ENC624J600, task option | 1 | shares the application's cog | 1 | 2 |
| W6100, W6300, W5500 | 1 | 1 | 1 | 3 |
| W6100, W6300, W5500, task option | 1 | shares the application's cog | 1 | 2 |

The LAN8720 needs a receiver cog because it has no frame buffer. The stack cannot share that cog at 100 Mbit:
receive takes about 52 clocks and transmit about 46 of the 96 available per 32 bits at 300 MHz, and both can
happen at once.

The task option keeps the smallest total for programs that fit in one cog. Both modes would use the same code
and the same calls. In task mode, the program must keep calling `TASKNEXT()` or waiting calls, as today.

## What a program looks like

```spin2
CON
  _clkfreq = 300_000_000

OBJ
  eth : "eth_lan8720"                   ' change the chip here
  net : "p2_tcpip"

VAR
  long  netMem[net.DEFAULT_LONGS]       ' socket buffers
  byte  buf[512]

PUB main() | u, n, ip, port
  eth.setPins(0)                        ' first pin of the board
  if net.start(eth.driver(), @netMem, net.ip4(192,168,1,50), net.ip4(255,255,255,0), net.ip4(192,168,1,1)) < 0
    debug("Ethernet did not start")
    repeat

  u := net.udpOpen(7)                   ' UDP echo
  repeat
    n, ip, port := net.udpRecv(u, @buf, 512, net.FOREVER)
    net.udpSend(u, ip, port, @buf, n <# 512)
```

Another object, in any cog, declares `net : "p2_tcpip"` and uses the same running stack. Only the main program
calls `start()`.

## Public calls

Existing names stay. "Waits" means the caller's cog waits; the network keeps running.

| Call | Change from today |
|---|---|
| `start(driver, mem, ip, mask, gateway)` | Takes a driver and memory; returns 0 or an error code |
| `startSized(...)` | New: as `start()`, with your own number of sockets |
| `runAsTask()` | New: before `start()`, to run the stack as a task in the caller's cog |
| `setMac(pMac)` | New: use this MAC address, not the one on the board; was the last value given to `start()` |
| `tcpListen`, `tcpAccept`, `tcpConnect` | Same use, from any cog |
| `tcpSend`, `tcpSendStr`, `tcpRecv`, `tcpRecvLine` | Same use, from any cog |
| `tcpClose`, `tcpAbort` | Become requests that the network cog carries out |
| `udpOpen(port)` | Handler moves to a separate call, `udpHandler(u, method)` |
| `udpSend` | Queues the datagram and returns; never waits. `E_FULL` if the queue is full |
| `udpNoRoute` | New: datagrams dropped because the address did not answer ARP |
| `udpRecv` | Same use, from any cog |
| `linkUp`, `macAddr`, `stats` | Same |

New error codes: `E_DRIVER`, `E_NOCOG` (no free cog, task or lock), `E_MEMORY`, `E_FULL`, and `E_STATE` (`start()` has not
succeeded yet, or was called twice).

## Sharing rules

**For users, one rule: at any moment, one reader and one writer per socket.** They may be different cogs.
Different sockets need no care at all.

Inside the library:

1. **Only the network cog touches the driver and the transmit frame.** Pins and the SE1 event belong to a cog,
   so another cog could not transmit safely even with a lock.
2. **Each shared variable has one writer.** The caller writes data and then its counter (`txEnd`, `rxRd`); the
   network cog writes data and then its own (`rxWr`, `sndUna`).
3. **One hardware lock** protects claiming things: open, listen, accept, connect, and adding to the UDP send
   queue.
4. **The lock is never held while waiting.** No `TASKNEXT()` and no timeout loop while holding it. This also
   matters for tasks: P2 locks belong to a cog, so two tasks in one cog would both be let in.
5. **Connect, close and abort are request flags.** The network cog acts on them and reports the result.

### What in the code before step 3 broke these rules

All changed in step 3.

| Code | Problem from another cog | Change |
|---|---|---|
| `tcpAccept` | Two cogs can claim the same connection | Claim under the lock |
| `tcpConnect` | Allocates a socket and sends the SYN itself | Allocate under the lock; request the SYN |
| Incoming SYN (`rxTcp`) | Allocates sockets too, so can collide with `tcpConnect` | Allocate under the same lock |
| `tcpClose`, `tcpAbort` | Change `state` while the network cog may be changing it | Request flags |
| `tcpRecv` | Sets `ackNow`, which the network cog clears; an update can be lost and stall the sender | Network cog watches `rxRd` and decides itself |
| `udpSend` | Uses the one transmit frame | Send queue |
| `udpOpen` | Two cogs can claim the same slot | Claim under the lock |

## Driver interface

`driver()` returns the address of a table of longs: a version number, the largest frame the driver can send, and
these methods. The stack calls all of them from one cog. This part is built (step 2); the constants `D_...` at the
top of `p2_tcpip.spin2` and of each driver give the order in the table and must match.

| Method | Job |
|---|---|
| `getMac(pMac) : ok` | Copy the 6 byte MAC address from the board; called before `start()`, and only if the program gave none |
| `start(pMac) : ok` | Set up the chip with this MAC address; may start its own cog |
| `rxFrame() : p, len` | Oldest received frame in hub RAM, without CRC; `len` = 0 if none |
| `rxDone()` | Release that frame |
| `tx(p, len)` | Send one frame; `p` can be reused when it returns |
| `linkUp() : up` | Link status; must return quickly |
| `stats() : good, bad, full` | Counters |

Besides the table, every driver of this library has `name() : pStr`, a text for messages and pages. The setup file calls it directly. It is not in
the table, so the table's version stays the same and drivers written by others keep working.

Rules for every driver:

- **One cog for a chip with its own frame buffer** (Terry E. Trapp, KE4PJW, 2026-12-27), such as the ENC624J600. Only the LAN8720 has two:
  it has no buffer, so one cog must catch the bits as they arrive, also while a frame is being sent.
- All pins and all waiting for the chip belong to the driver's cogs. The methods in the table only use hub RAM, except
  that `start()` and `getMac()` wait for the driver's answer, and `tx()` waits when all its buffers are full.
- Deliver frames for our MAC address, broadcast and multicast, with a good CRC only.
- Receive frames of up to 1514 bytes without CRC, even if the driver can only send shorter ones.
- Pad short frames and add the CRC in the driver or the chip. The driver may pad in place: the stack's buffer has
  room for 60 bytes, and for 3 more after the frame.
- Frame buffers start on a long boundary.
- Chip settings, such as pins, are made with the driver's own methods before `net.start()`.

The stack works out its TCP segment size from the driver's largest frame. For the LAN8720 that stays 1512 bytes,
which keeps full frames a multiple of 4.

### LAN8720

`eth_lan8720.spin2`. The chip has no frame buffer, so the driver has two cogs since step 10: the receiver, in PASM, and
the sender, which also does MDIO and reads the MAC address. The sender takes frames from a queue of 4 buffers in hub RAM.

### ENC624J600

`eth_enc624j600.spin2`, written in step 7 for the SPI interface, so it also fits the smaller ENC424J600. The chip has a
MAC, 24 KB of frame memory, CRC and a factory MAC address, so it could work without a cog, and did until step 9. Now
all SPI runs in a cog of the driver, which exchanges frames with the stack through 4 receive and 4 transmit buffers in hub RAM. SPI runs at no more than 14 MHz. The chip's parallel bus is faster but needs many more pins; it is not supported.

### WIZnet chips

`eth_wiznet.spin2`, for the W6100 and W5500 over SPI and the W6300 over quad SPI. `setPins()` or `setQuadPins()` chooses the
interface; the chip's identification tells a W6100 from a W5500. The W5500 has other register addresses, so the driver copies the
right list, `regs61` or `regs55`, when it starts. The chip's own TCP/IP is not used: only
socket 0 is open, in raw mode (MACRAW), and it gets all of the chip's memory: 16 KB in each direction, 32 KB in the W6300. The chip must not answer
ping or refuse connections by itself, so those functions are blocked. It adds and checks the CRC and pads short frames.
Each received frame has a two byte length in front, which counts those two bytes too. The chip does not count frames that it had
to drop, so `stats()` cannot report them. It has no MAC address: the program must call `net.setMac()`.

## PPP over a serial line (works with Windows, not yet tested with `pppd`)

A serial line in place of an Ethernet chip: `ppp_serial.spin2`, a driver like the others. The stack, the services and the application do not
change, so no user program is affected.

    ppp.setPins(rx, tx, baud)
    net.start(ppp.driver(), @netMem, 0, 0, 0)       ' the address comes from the other side ...
    net.addService(ppp.service())                   ' ... and this hands it to the stack

**How it fits.** The stack only knows Ethernet frames, so the driver acts as a small Ethernet with one neighbour:

- Sending: it takes the 14 byte Ethernet header off and sends the IPv4 packet in a PPP frame. It answers the stack's ARP requests itself,
  except those for our own address, and drops everything else that is not IPv4.
- Receiving: it checks the PPP frame and puts an Ethernet header with a made-up neighbour address in front.
- `getMac()` returns a made-up address, so the program needs no `setMac()`.
- `linkUp()` is true when both sides have agreed on the settings and an address.
- `service()` gives a table for `addService()`. Its `tick()` passes a new address to the stack with `S_SETADDR`. DHCP is not used on PPP.
- The stack learns a neighbour only inside its own subnet, so a mask of 255.255.255.255, usual for PPP, would stop all sending. The driver
  gives 255.255.255.0 and a gateway in that range; every packet goes down the line anyway.

**One cog.** A loop in PASM moves the bytes and does the framing and the check sum. The negotiation is slow and rare, so it runs in
`rxFrame()` and `linkUp()`, which the stack calls in its own cog all the time.

**PPP itself.** Framing as in RFC 1662 (flags, escapes, FCS-16); LCP and IPCP as in RFC 1661 and 1332, including echo requests, by which a
dead line is noticed. Options we do not know are refused, so header compression stays off. No password, no IPv6.

**Windows** dials first, even over a direct cable. With `setDialUp(true)` the PASM loop passes on characters as text while `textOn` is set, and
`commands()` answers them: `AT...` with OK, `ATD...` with CONNECT, `CLIENT` with CLIENTSERVER. Then PPP begins. After a hang-up, a dead line, or 20
seconds without PPP it waits for the next call. A new call is also answered during PPP, when the other side has gone without a word: every frame
begins with $FF, so what begins with something else is passed on as text. In `p2ppp.inf` the lower filter must be `ROOTMODEM` (`RootMdm.sys`): with `Modem`, Windows
cannot open the port (error 633). Its `Properties` line holds the highest speed; Windows never goes above it, whatever the connection asks for. Dropping DTR resets the P2 over its programming cable; opening the port does not.

**Different from Ethernet:**

- A serial line is slow: about 11 KB/s at 115200 baud, and at most about 190 KB/s at 2 Mbaud. A full frame takes 130 ms at 115200 baud.
- So `tx()` must not wait for room, as the other drivers do: it drops the frame when the queue is full, and TCP sends it again.
- Without flow control (RTS/CTS) bytes are lost if the P2 cannot keep up; the check sum finds this and the frame is dropped.

**Steps**, each tested before the next:

1. Bytes in and out at 115200 baud to 2 Mbaud, in one cog, without loss.
2. Framing and check sum, against known frames.
3. LCP and IPCP, against a real PPP program and not only our own test. Done with Windows; `pppd` is open.
4. `net.start()` with the driver: ping, TCP echo, web page: done. A line that is pulled and put back: open.
5. An example, `GUIDE.md`, `README.md`, `TESTING.md`: done.

## Helper services

Small background jobs run in the network cog, so they cost no extra cog. Each is its own object in its own file:
a program that does not declare one does not carry its code.

```spin2
OBJ
  dhcp : "net_dhcp"
  mdns : "net_mdns"

  net.addService(dhcp.service(@hostName))
  net.addService(mdns.service(@hostName))
```

A service never waits and never loops for long. The stack calls it in two ways:

| Call | When | Used for |
|---|---|---|
| Packet method | A datagram arrives on the service's UDP port | Answer an mDNS query, handle a DHCP reply |
| `tick()` | About ten times a second | Timeouts, retries, lease renewal |

This is chosen over giving each service its own task. It needs no extra task stacks and adds almost nothing to
the network loop when idle. It works the same in both modes. The price is that each service is written as a small
state machine.

**What fits.** A job belongs here if it is rare, short and small. Web servers, file transfers and E1.31 processing
stay in application cogs. While a service runs, the network cog does not empty the receive ring. Eight buffers
cover about 1 ms of full-size frames, but only about 50 us of the smallest ones. Proposed limit: 200 us per call,
measured on hardware.

| Service | What it needs from the stack |
|---|---|
| DHCP | Start with no address (0.0.0.0), send and receive broadcasts, and change address, mask and gateway while running |
| mDNS | Receive 224.0.0.251 port 5353 (multicast already gets through), and send with a TTL of 255; today the TTL is always 64 |
| DNS registration, through DHCP | The host name in the DHCP request; the DHCP server does the rest, if it is set up to |

Consequences for the stack:

- `udpSend()` must be safe to call from a service. It is, because it queues and never waits.
- Service ports use their own slots, so they do not use up the program's UDP sockets. They need no receive buffer.
- The address can change while running. Open TCP connections are then dropped with an error.
- New calls: `addService()`, `setAddress()`, and `waitReady(ms)`, which waits for link and an address.
- Host names are compared without regard to case.

## Memory

The stack's variables move from `VAR` to `DAT`, so that every object declaring the stack shares one copy.
That holds only if they all name it by the same path: see Step 6 results. Test
builds with Spin Tools 0.57.3 showed two limits:

- **Buffers must not go in `DAT`.** `DAT` is part of the program image: 61,440 bytes of buffers made the
  program 61,440 bytes larger to download and store.
- **Sizes must not be set with an override** such as `| TCP_SOCKS = 8`. An object declared with different values
  becomes a second, separate stack, with no warning.

So the main program provides the memory. `DEFAULT_LONGS` covers 4 TCP and 4 UDP sockets: 48 KB of buffers, a 4 KB
send queue, and about 3.4 KB for the socket and ARP tables, the transmit frame and the network task's stack. For other
sizes, `startSized()` takes the socket counts. `DAT` holds only pointers, counters and settings, and there is no
`VAR` in the stack.

## Risks

| Risk | How it is handled |
|---|---|
| Faults between cogs that show up rarely | Few sharing rules, and a stress test from several cogs |
| Data may be seen after its counter | Not seen in step 1; checked again by the stress test |
| UDP queue held up by an address that does not answer ARP | Drop that datagram after a time limit and count it |
| A slow UDP handler stalls the network | Documented as advanced; `udpRecv()` is the normal way |
| A service that takes too long loses frames | The 200 us limit, and a counter for the longest call |
| Emulator may not support extra cogs, locks or new instructions | Extend it, or rely on hardware tests |

## Order of work

Each step is loaded, tested and committed before the next.

1. **Prove the driver table.** Done, see below.
2. **Driver interface.** Done, see below.
3. **Shared state and rules.** Done, see below. The stack still runs as a task.
4. **Network cog.** Done, see below.
5. **Examples and guide.** Done, see below: `examples/` and `GUIDE.md`.
6. **Services:** the hook first, then DHCP with the host name, then mDNS. Done, see below.
7. **Second driver**, to show that the interface is right. Done, see below.

The service hook is allowed for in steps 3 and 4, so that adding it later does not change the sharing rules.

### Step 1 results

`test/drvtable`, on hardware at 300 MHz, 2026-12-26. All checks passed.

| Check | Result |
|---|---|
| Two objects that declare the stack | Same data address |
| 20,000 rounds through the table, same cog | No errors, 2192 clocks per round |
| 20,000 rounds through the table, another cog | No errors, 2168 clocks per round |
| 20,000 rounds of direct calls, for comparison | 2104 clocks per round |
| `bytemove`, then the counter, between two cogs for 10 s | 114,794 blocks, none wrong |

A round is one receive, one release and one 60 byte transmit with a stand-in driver. The table adds about 90 clocks
to a round, or 0.3 us. Sending one full-size frame takes about 122 us.

### Step 2 results

The stack uses the driver only through the table. Same hardware tests as before the change, at 300 MHz, 2026-12-27:

| Test | Before | After |
|---|---|---|
| 2400 pairs of back-to-back frames | none lost | none lost |
| 638 byte UDP packets, bursts of 8 | 1280 of 1280 | 1280 of 1280 |
| 2 TCP echoes at the same time | about 1050 KB/s each | 1057 KB/s each |
| UDP echo + 2 TCP echoes + web pages | all correct, ring full 36 times | all correct, ring full 48 times |
| Ping at 14 sizes from 1 to 1470 bytes | not tested in this form | all answered |

The emulator tests were not run: they need Linux, which this PC does not have.

### Step 3 results

At 300 MHz, 2026-12-27. The demo, one program cog, 8 TCP sockets:

| Test | Step 2 | Step 3 |
|---|---|---|
| 2400 pairs of back-to-back frames | none lost | none lost |
| 638 byte UDP packets, bursts of 8 | 1280 of 1280 | 1280 of 1280 |
| 2 TCP echoes at the same time | 1057 KB/s each | about 1040 KB/s each |
| UDP echo + 2 TCP echoes + web pages | all correct | all correct |
| UDP echo, one at a time | about 1.0 ms each | 1.2 to 1.35 ms each |
| Ping at 14 sizes from 1 to 1470 bytes | all answered | all answered |

UDP echo takes longer because a datagram now waits in the send queue for the next pass of the stack.

`test/shared`: three cogs use the stack at the same time, for 60 s:

| Check | Result |
|---|---|
| Long TCP echoes, one to each cog | data correct |
| 3155 short TCP connections to a port on which two cogs accept | all correct |
| 900 outgoing connections, 20 blocks echoed on each | all correct |
| UDP sockets opened and closed by all three cogs, about 123,000 times | none given to two users |
| UDP echo, one to each cog | 24,158 of 24,383; the rest lost |
| Receive ring full | 1597 times |
| 200 datagrams to a silent address during UDP echo (separate run of 4 s) | all dropped and counted; echo lost 2 of 2143 |
| Wrong driver table, memory or number of sockets; calls before `start()`; second `start()` | right error code each time |

The lost UDP packets are blamed on the full receive ring (and, for the 2, the full send queue), but this was not
traced packet by packet. TCP recovers by resending. The network task shares its cog here with 8 other tasks; step 4
gives it a cog of its own, so repeat this test then.

The network task used 154 longs of stack, so `TASK_LONGS` went from 200 to 256.

Not tested: `setMac()`, a refused outgoing connection (the PC's firewall does not answer), a long run, and the emulator tests.

Found on the way, and corrected after step 7: a TCP connection to port 0 was accepted when fewer than
`LISTENERS` ports were listening, because 0 marks a free entry. Nobody could accept it, so it held a socket.

### Step 4 results

At 300 MHz, 2026-12-27. The stack has its own cog unless the program calls `runAsTask()` before `start()`. Demo:

| Test | Task mode | Own cog |
|---|---|---|
| 2 TCP echoes at the same time | 1039 KB/s each | about 1550 KB/s each |
| 1 TCP echo | not measured | about 2000 KB/s |
| UDP echo + 2 TCP echoes + web pages | all correct, TCP 814 KB/s each | all correct, TCP 1261 and 1366 KB/s |
| UDP echo, one at a time | 1.3 ms each | 0.95 to 1.05 ms each |
| Back-to-back pairs of frames | see below | see below |
| 638 byte UDP packets, bursts of 8, nothing else running | not counted | 1280 of 1280 |
| The same during 2 TCP echoes, `RX_BUFS = 8` | 1915 of 1920 | 1893 and 1894 of 1920 |
| The same during 2 TCP echoes, `RX_BUFS = 16` | not measured | 1920 of 1920, ring never full |
| Ping while the program waits 17 s without `TASKNEXT()` | not possible | 64 of 64 answered |

**With 8 receive buffers, E1.31 packets are lost while TCP is busy**, in both modes. That misses a goal under "Done
when". 16 buffers cured it in one 6 s run and cost 12 KB. They are the default since 2026-12-27:
run again with that default for 10 s during 2 TCP echoes, 3200 of 3200 arrived in each mode and the ring was never full.

Pairs: a run of 1200 straight after loading lost one frame, in both modes; none was lost in any later run (3600 pairs in
each mode). The likely cause is the PC, which has to ask for the P2's address first and drops a packet meanwhile.

`test/shared`, now with four program cogs:

| Check | Task mode, 60 s | Own cog, 90 s |
|---|---|---|
| 4 long TCP echoes | data correct | data correct |
| Short TCP connections to a port on which three cogs accept | 2091, all correct | 3204, all correct |
| Outgoing connections, 20 blocks echoed on each | 922, all correct | 1938, all correct |
| UDP sockets opened and closed by four cogs | about 200,000, none given to two users | about 287,000, none given to two users |
| UDP echo, one to each cog | 1.2% lost | 0.6% lost |
| Receive ring full | 2528 times | 3415 times |
| Wrong calls to `start()` | right error code | right error code |
| Driver fails inside the network cog | not applicable | `E_DRIVER`, the cog stops, and the next `start()` works |

Most stack used by the network cog: 155 of 256 longs.

Not tested: the one-hour run, `setMac()`, no free cog (`E_NOCOG`), a refused outgoing connection, 200 MHz, and the
emulator tests.

### Step 5 results

Each example is one file of 30 to 82 lines that compiles as it stands. All were run on the P2 at 300 MHz, 2026-12-27:

| Example | Check | Result |
|---|---|---|
| `udp_echo` | 211 datagrams of 0 to 1470 bytes; 600 back-to-back pairs; 3390 one at a time | all correct |
| `web_page` | Opened in a browser; 653 pages by 3 clients at the same time | all correct |
| `tcp_client` | Two pages from a small server on the PC, one line longer than the buffer | all correct |
| `e131_buffer` | 8 universes at 40 frames/s: 400 frames unicast, 200 multicast, 10 blackout | none missed, levels correct |
| `e131_buffer` | 8 packets that must be ignored: wrong universe, preview, old, damaged, not levels, too short | all ignored |
| `e131_buffer` | A gap of 3 in the sequence numbers | counted as 3 missed |

The code in `GUIDE.md` was put together into one program and run as well.

### Step 6 results

Built and run on the P2 at 300 MHz, 2026-12-27. There is no router on the test cable, so the DHCP server was a small
one written for the test on the PC. **Not tested: a real router, a busy network, and whether a server registers the
host name in DNS.** The test showed only that the name is in every request.

**The same file by two paths is two copies.** The compiler shares an object only if every `OBJ` line names it by the
same path text. `"../p2_tcpip"` in a program and `"p2_tcpip"` in a service gave two stacks, and the service called
the one that was not running, with no warning. So a service does not declare the stack: `addService()` puts pointers to
the calls it needs into the service's table, as `driver()` does for the chip. A program's own objects must still
all use the same path text, or `-L`.

| DHCP check | Result |
|---|---|
| First address, with the host name in each request | about 0.1 s after the link is up |
| Server silent, or an answer with a wrong number | not accepted; asked again after 2, 4 and 8 s |
| Renewal at half of the lease | same address, connections stay open |
| No answer until the lease ends | asks the server, then any server, then gives the address up; TCP ends with `E_CLOSED` |
| Server refuses, or gives another address | changes over; the PC reaches the new address |

| mDNS check | Result |
|---|---|
| `ping p2test.local` and Windows' own lookup | found; other names not answered |
| Multicast, direct and ordinary DNS questions; a question for IPv6 | answered; "only IPv4" for IPv6 |
| Another host claims the name | changes to `p2test-2` |
| 1500 random messages, and 500 on the DHCP port | still running, name still answered |

| Together | Result |
|---|---|
| 2 TCP echoes with both services and a 6 s lease | 1620 KB/s each; task mode 1120 KB/s each |
| Back-to-back pairs with both services | 28 runs, 33,600 pairs, none lost; an earlier run just after loading lost one pair, as in step 4 |
| Longest service call, normal use | 89 us |
| Longest service call, 1 KB mDNS messages full of names | 229 us, above the 200 us limit |
| Most stack used by the network cog | 187 of 256 longs |
| Four cogs, fixed address (`test/shared`) | TCP data correct, no socket given to two users |

The stack now announces its address when it gets one and when the link comes up. Without that, a PC that had asked for
the address too early could not reach the P2 for 10 seconds or more.

Not tested: pulling the cable while a lease runs. The code asks again for the same address when the link returns.

### Step 7 results

**The driver works with a real ENC624J600** (part 3 below). Written from data sheet DS39935C
and errata DS80000477B; none of the errata affects it. The driver interface needed no change, and `p2_tcpip.spin2` was
not edited: another chip took one new file, a different `OBJ` line and other pin settings.

It was tested on the P2 at 300 MHz, 2026-12-27, in three ways:

**1. SPI signals at full speed.** 128 bytes each way, checked by a second cog on pins cut off from the outside.

| Check | Result | Data sheet |
|---|---|---|
| Contents, reading and writing | correct at 13.6, 7.9 and 2 MHz | |
| Shortest clock period | 22 clocks = 73 ns | at least 71 ns |
| Shortest high and low time | 11 clocks each | 45 to 55% |
| 128 bytes and a command | 79 us reading, 83 us writing | |

That is about 1.6 MB/s on the SPI lines.

**2. The whole stack, with a model of the chip** (`test/encmodel`). One cog answers the SPI commands by the rules of the
data sheet and counts broken rules; another passes the frames on to the LAN8720 board, so a PC can use the stack over a
real cable. The model allows only 2 MHz, so its speeds (about 50 KB/s on each of two connections) mean nothing.

| Check | Result |
|---|---|
| UDP and TCP echo, own cog and task mode | data correct, no rule broken |
| Frame of 1514 bytes sent | every byte correct; the model checks it, as the LAN8720 driver cannot send it |
| Ring overflow: about 300 frames dropped | goes on, data correct |
| Damaged "next frame" address | empties the ring and goes on; one datagram lost |
| Transmission that never ends | given up after 20 ms |
| Change to half duplex and back | MAC settings follow the link |
| No chip | `E_DRIVER` |

The model found one fault, now corrected: the MAC stayed in half duplex on the first full duplex link.

**3. A real ENC624J600** on a mikroETH 100 board (`test/enc624`), P8 to P11, cabled straight to the PC. The driver needed
no change.

| Check | 2 MHz, own cog | 13.6 MHz, own cog | 13.6 MHz, task mode |
|---|---|---|---|
| UDP echo | 694 of 694 | 1815 of 1815 | 1669 of 1669 |
| TCP echo, one connection | 107 KB/s | 569 KB/s | 528 KB/s |
| Two TCP connections with UDP | 52 + 51 KB/s | 282 + 283 KB/s | 264 + 264 KB/s |
| After a flood of 900 long datagrams | goes on | goes on | goes on |
| UDP echo of 20 sizes, 1 to 1472 bytes | all correct | all correct | all correct |
| Frames with errors | 0 | 0 | 0 |

All data came back correct. 1 to 3 of 2000 pings timed out in each run; the LAN8720 shows about 1 in 3000. That was traced
to the PC for the LAN8720, but not checked for this chip. An echo sends every byte over SPI twice.

Not covered: 200 MHz, half duplex and 10 Mb/s with the real chip, pulling the cable, long runs.

**The mikroETH 100 board** starts with its parallel interface: R2 (100 k) pulls INT/SPISEL down. For SPI, INT# must be
pulled up to 3.3 V more strongly (10 k, both pins on CN1) when the power comes on. J4 must be off, because PSPCFG4 is
the SCK pin; J1 to J3 do not matter. With the wrong mode `start()` returns `E_DRIVER` and the chip never drives SO.

### Step 8 results

2026-12-27. The application is apart from the setup:

| Setup, names the driver and pins | Application, names no driver |
|---|---|
| `examples/web_page.spin2` (LAN8720), `examples/web_page_enc624.spin2` | `examples/web_server.spin2` |
| `tcpip_demo.spin2`, either chip | `demo_servers.spin2`: web, TCP echo, UDP echo, E1.31 counter |

The server code was moved, not changed. The same files, on the P2 at 300 MHz:

| Check | LAN8720 | ENC624J600 |
|---|---|---|
| Example, 3 clients for 5 s | 772 pages, none failed | 723 pages, none failed |
| Demo in both modes: web, UDP and 2 TCP echoes at once | all correct | all correct |
| E1.31 packets, both modes | 640 of 640 | 640 of 640 |
| 1200 back-to-back pairs, both modes | none lost | not run |

**Where an application object may be.** It must name the stack by the same path text as the top file, and the compiler looks
in the folder it is started from first. An object in the main folder, used from `examples/`, gave one stack or two
depending on that folder. Next to the top file, with the same path text, there was one stack from every folder tried.

### Step 9 results

Built 2026-12-27. `start()` and `getMac()` give orders to the driver's cog; `rxFrame()`, `rxDone()`, `tx()`, `linkUp()` and
`stats()` only touch hub RAM. The stack was not changed. It costs one cog and about 12 KB of hub RAM.

| Check at 300 MHz | Result |
|---|---|
| Chip model: ping, UDP, TCP, half duplex, both modes, 1514 byte frame | data correct, no rule of the data sheet broken |
| Chip model: wrong next address, hanging transmitter | recovers; 1 datagram lost each |
| Real chip: reset and MAC address from the new cog | works |
| Real chip: 20 datagram sizes, flood of 900 long datagrams; both modes, and at 2 MHz | data correct, 0 bad frames |
| Real chip: 640 E1.31 packets, both modes | none lost |
| Real chip: 2000 pings per run | 1 to 3 lost, as before step 9 |
| Stack of the driver's cog | 70 of 128 longs used, under load |

Speed with the real chip at 13.6 MHz, old and new driver in the same session with the same demo:

| Load | Old, own cog | New, own cog | New, task mode |
|---|---|---|---|
| One TCP echo | 570 KB/s | 590 KB/s | 600 KB/s |
| Two TCP echoes, with UDP and web | 282 + 251 KB/s | 297 + 298 KB/s | 300 + 300 KB/s |
| UDP echoes in the same 5 s | 390 | 602 | 597 |

SPI at 13.6 MHz carries at most 1.7 MB/s, and an echo crosses it twice, so SPI is the limit.

### Step 10 results

Built 2026-12-27. The LAN8720 driver has a second cog, the sender: it sends, reads the link status over MDIO and reads the
MAC address. The stack queues frames in 4 buffers in hub RAM. The receiver and the transmit PASM are the same as before.
It costs one more cog and about 7 KB of hub RAM.

One cog for both was not possible: receiving and sending each need the cog's only hub FIFO, and together they take about
98 clocks for each 32 bits, with 96 available at 300 MHz and 64 at 200 MHz.

| Check at 300 MHz | Result |
|---|---|
| MAC address, PHY found, receiver started | works |
| Both drivers started 9 times in a row | 4 cogs in use in all, none left over |
| Stack of the sender cog, under load | 56 of 128 longs used |
| 1200 back-to-back pairs, both modes | none lost |
| E1.31 during two TCP echoes for 10 s, both modes | 3200 of 3200 |
| 2000 pings per run | 1 lost, old driver 1 to 2 |
| Chip model of the ENC624J600, which uses this driver | passes as before |

Speed with the demo, old and new driver in the same session. Single short runs, so small differences mean little:

| Load | Old, own cog | New, own cog | Old, task mode | New, task mode |
|---|---|---|---|---|
| One TCP echo | 2185 KB/s | 2266 KB/s | 1469 KB/s | 1425 KB/s |
| Two TCP echoes, with UDP and web | 1359 + 1271 | 1505 + 1555 | 783 + 814 | 938 + 937 |
| UDP echoes in the same 4 s | 1537 | 2250 | 1156 | 1382 |

The restart check found that `c == CMD_MAC ? readMac() : setUp()` calls both methods, which left an extra receiver cog
running. The step 9 driver had the same line, where it only reset the chip once more. Corrected in both.

### Step 11 results

2026-12-27. `net_dns.spin2` is a service like DHCP and mDNS: no extra cog, no change to the stack. `lookup()` sends the
question and waits in the caller's cog; `packet()` checks the answer in the network cog. Each lookup has a slot with one
writer at a time, and only the network frees a slot whose caller has stopped waiting, because an answer may be coming in.
`net_dhcp.spin2` now also asks for the DNS server (option 6) and tells it with `dnsServer()`.

Tested with `test/dns` and a small DNS server on the PC, on the P2 at 300 MHz with the LAN8720. **Not tested: a real DNS
server, `examples/dns_lookup.spin2` as a whole, and the resolver with the ENC624J600.** Option 6 was tested on the P2 with
a stand-in for the DHCP server.

| Check, both modes | Result |
|---|---|
| 51 checks: kinds of answer, errors, impossible names, 253 character name | all right |
| Answers with a wrong number, question or port; cut off; 40 with random changes | ignored, the right one is used |
| 1 or 2 questions lost | answer after 1.0 or 3.0 s |
| Six lookups at once, four slots | all right; two wait for a slot |
| Six tasks in two cogs, with TCP and UDP echo, 5.5 s | 9797 lookups (own cog), 8005 (task mode), all right |
| Longest call in the network cog | 193 us, with the largest answer that is accepted |

`serviceSend()` returns the number of bytes, not 0. The first version took that for "queue full" and asked every 10 ms.

**12. The name** P2 Unified TCP/IP Stack, in the documents. File names stay, so existing programs keep working.

**13. W6100 over SPI** (`eth_wiznet.spin2`, done 2026-12-27). Spinner Edge board (Terry E. Trapp, KE4PJW) on P16 to P23, J1 removed, cabled
straight to the PC, P2 at 300 MHz. No change to the stack or the servers.

| Check | Stack in its own cog | Task mode |
|---|---|---|
| One TCP echo | 752 KB/s | 786 KB/s |
| Two TCP echoes with UDP echo and web pages, all correct | 410 + 409 KB/s | 411 + 411 KB/s |
| E1.31, 3200 packets in 10 s while two TCP echoes run | none lost | none lost, but TCP covered only the first 3.5 s |
| 1200 pairs of frames, nose to tail | none lost | none lost |
| 2000 pings | 1 or 2 lost | 1 lost |
| UDP echo, 13 sizes from 1 to 512 bytes; echo after a flood of 900 long datagrams | all correct | all correct |

- Reading a bit in the middle of the clock's high half worked at 18.75 MHz and not at 21.4 MHz. Now a bit is read just as the clock
  falls again, and 25 MHz works, the most this loop can do. The default is one step below that, 21.4 MHz at 300 MHz.
- The link takes about 1.7 s after a start, and sometimes 4 s. All 65 starts with enough time to wait came up.
- In the very first load of the demo no frame arrived for 14 s. It did not happen again in about 20 loads, and the cause is not known.
- 12 restarts leave one driver cog in use. The driver uses 66 of its 128 longs of stack.
- Not tested: 200 MHz, pulling the cable, half duplex, 10 Mb/s, long runs, the services, `test/shared`.

**14. W6300 over quad SPI** (same file, done 2026-12-27). Spinner Edge 2 board (Terry E. Trapp, KE4PJW) on P32 to P39, cabled straight to the PC,
P2 at 300 MHz, quad SPI at 25 MHz. No change to the stack or the servers.

| Check | Stack in its own cog | Task mode |
|---|---|---|
| One TCP echo | 1562 KB/s | 1135 KB/s |
| Two TCP echoes with UDP echo and web pages, all correct | 1162 + 1171 KB/s | 809 + 809 KB/s |
| E1.31, 3200 packets in 10 s while two TCP echoes run | none lost | none lost |
| 1200 pairs of frames, nose to tail | none lost | none lost |
| 2000 pings | none lost | 2 lost |
| UDP echo, 13 sizes from 1 to 512 bytes; echo after a flood of 900 long datagrams | all correct | all correct |

- 25 MHz is the most this loop can do at 300 MHz. With the P2 at 340 MHz it ran at 28 MHz without errors, so there is some margin.
- At 200 MHz (17 MHz quad SPI): one TCP echo 1220 KB/s, all correct. In one of eight 2 s web tests there only 10 pages came instead
  of about 120, none of them wrong. It did not happen again, and the cause is not known.
- With `setSpeed(2_000_000)` all correct, 359 KB/s. 10 of 10 starts came up. The driver uses 77 of its 128 longs of stack.
- The W6100 still starts with the changed driver, 10 of 10; its traffic tests were not repeated, as the cable was in the other board.
- Not tested: pulling the cable, half duplex, 10 Mb/s, long runs, the services, `test/shared`.

**15. W5500 over SPI** (same file, done 2026-12-27). W5500 board on P40 to P45, cabled straight to the PC, P2 at 300 MHz, SPI at
21.4 MHz. No change to the stack or the servers. Register addresses come from WIZnet's ioLibrary, not from the data sheet.

| Check | Stack in its own cog | Task mode |
|---|---|---|
| One TCP echo | 749 KB/s | 774 KB/s |
| Two TCP echoes with UDP echo and web pages, all correct | 409 + 402 KB/s | 407 + 407 KB/s |
| E1.31, 3200 packets in 10 s while two TCP echoes run | none lost | none lost |
| 1200 pairs of frames, nose to tail | none lost | none lost |
| 2000 pings | none lost | none lost |
| UDP echo, 13 sizes from 1 to 512 bytes; echo after a flood of 900 long datagrams | all correct | all correct |

- Also all correct: SPI at 25 MHz (810 KB/s) and 2 MHz (100 KB/s), and the P2 at 200 MHz (567 KB/s).
- 10 of 10 starts came up, with the link after 1.6 s. The driver uses 79 of its 128 longs of stack.
- The W6300 and W6100 passed all their traffic tests again with this version, in both modes, at about the same speed: W6300 1501 KB/s,
  task mode 1135 KB/s; W6100 737 and 786 KB/s. This time TCP ran during the whole E1.31 test of the W6100 in task mode too: none lost.
- The W6100 also ran at 200 MHz: 566 KB/s, all correct.
- Not tested: pulling the cable, half duplex, 10 Mb/s, long runs, the services, `test/shared`.

**16. Dead TCP connections** (done 2026-12-27). When the cable is out, a PC drops its connections and cannot tell us. The stack
kept them, so in the first cable test both echo tasks of the demo stayed blocked until their own limit of 60 s. A program that
waits with `net.FOREVER` would have lost the socket for good. Now the stack asks, with an ACK that has an old sequence number:

- every connection within a second after the link returns, and any connection that was silent for `KEEP_SEC` (30 s);
- again after 1, 1, 1, 4, 8 and 16 s if there is no answer. Any answer ends it. After about 31 s of silence the connection is closed.
- A reset as answer closes it at once. Windows sent none in our test, probably because of its firewall. So a machine on our own network that
  answers ARP but not three questions in a row has dropped the connection, and it is closed then.
- Data that waits to be sent again goes out at once when the link returns, not after the long pause it had reached.
- The program's call then returns `E_CLOSED`, also when it waits with `net.FOREVER`. No call has changed. The check runs once a second (`getsec()`), so it costs no speed.
- We also answer such questions from others when they carry no data byte. Those with one (Windows) were answered before.

| Check, W6100 | Before | Now |
|---|---|---|
| Real cable out twice: TCP echo on a new connection after the second time | data after 32 s, others refused | at once |
| Cable out (simulated), all echo tasks blocked: new client is served | not within 15 s | after 3.0 s, task mode 3.7 s |
| Path lost for 3 s without the link going down | not tested | after 29 s |
| Idle connection that is still alive, silent for up to 33 s | survives | survives |

Traffic tests of step 13 repeated in both modes: same speed, nothing lost.

The LAN8720 passed too, with this version: real cable out twice, new TCP connections after 3.2 and 0.3 s, then two TCP echoes at 1529 and
1477 KB/s. Traffic tests in both modes, nothing lost: one TCP echo 2206 KB/s, task mode 1397 KB/s; two with UDP echo and web pages
1552 + 1498 and 927 + 933 KB/s. Old and new stack in turn, 8 runs each: 2243 and 2258 KB/s, so no measurable cost.

mDNS was tested again with this version on the LAN8720, over the direct cable with a fixed address, in both modes: Windows finds
`p2test.local`, and ping and the web page work by name; nine kinds of direct and multicast questions are answered as they should be;
about 2200 lookups in 2 s one after the other, and 1668 and 1916 in 2.8 s while two TCP echoes and a UDP echo ran, all right. When
another host claims the name, the P2 becomes `p2test-2`. Longest service call 102 us, 110 us after the change below.

**Hostile mDNS messages** (asked by Terry E. Trapp, KE4PJW, 2026-12-27). Requests are read in the driver's buffer and never copied, so they could not
overflow anything. Two other faults were found and corrected in `net_mdns.spin2`:

- Each claim by another host raised the number behind our name without limit. With a name of 32 characters, 8 digits wrote past the end
  of `host[]` (seen with a guard behind it, starting near that number). The number now stops at 999 and starts again at 2; after 15 taken
  names there are 5 s between tries.
- A message full of names kept the network cog busy for up to 2640 us. The search now runs in PASM2 over the whole message and stops after
  about 100 us, so questions far back in such a message may stay unanswered. Longest call now 185 us at 300 MHz; not measured at 200 MHz.

Tested in both modes with guards around the buffers: 5400 hostile messages (cut off at every length, circular pointers, false counts and
sizes, full-size, in fragments, random), no guard touched, and 500 of 500 lookups in mixed capitals right before and after.

**Windows connection sharing as DHCP and DNS server** (LAN8720, own cog, 2026-12-27; the PC shares its Wi-Fi with the cable):

| Check | Result |
|---|---|
| Address, mask, gateway and DNS server from DHCP | 192.168.137.103, 2.2 s after `start()`; lease 7 days |
| `example.com`, `www.parallax.com` | found, in 1022 ms (the first) and 26 ms |
| A name that does not exist | error -12, 17 ms |
| Page of `example.com` through the gateway, 20 times, with a lookup each | 20 right |
| `p2test.local` from the PC, with the address from DHCP | found, page opens |

Renewal and task mode: see the end of this step.

**Hostile DNS answers** (LAN8720, both modes, guards around the buffers of `net_dns.spin2`; no change was needed). Answers are read in the
driver's buffer and never copied. A test DNS server on the PC sent 9 false answers around each right one: cut off, wrong number, question
or port, false counts and sizes, endless names, full-size, random. Three lookups ran at the same time.

| Check | Own cog | Task mode |
|---|---|---|
| False answers in 22 s | 132,000 | 103,000 |
| Guards touched | none | none |
| Lookups where every false answer must be ignored | 8240 right, 1 without an answer | 6453 right, 1 without an answer |
| Longest service call | 158 us | 156 us |
| Slots free and web page served afterwards | yes | yes |

In 9 full runs 6 lookups got no answer in 6 s, although the PC had sent it three times (seen in one case). The flood overruns the 16
receive buffers (`rxStats()`: full 395 to 527 times). With 250 us between the answers nothing was lost in own cog mode: 9337 lookups, 9337
questions; task mode needed 2 repeats and lost no lookup. Why one lookup can lose its answer three times in a row was not found out.
One lookup in one run gave a wrong result. It was not caught again; the likely reason is a false answer whose changed number happened to
be that of another lookup of the same name.

**Hostile DHCP answers** (LAN8720, direct cable, connection sharing off, guards around the buffers of `net_dhcp.spin2`, host name of 32
characters, lease of 4 s). No guard was touched, but two faults were found and corrected:

- A message with hundreds of options kept the network cog busy for 3705 us. PASM2 now looks for the options we want, and a message that takes
  more than about 100 us, or is damaged, is ignored as a whole. Longest service call now 120 us at 300 MHz.
- Addresses that no computer can have were accepted: the P2 took 224.0.0.1 and 192.168.1.0. Now 0.x, 127.x, 224.x and above, and the first
  and last address of the network are ignored; a mask that is not one is replaced by 255.255.255.0.

| Check, corrected version | Own cog | Task mode |
|---|---|---|
| 14 s of messages to ignore, while the lease is renewed again and again | 26,859 | 26,674 |
| TCP echo during that time | 907, all right, same connection | 906, all right, same connection |
| 9 s with false refusals, addresses, masks and times as well | 17,433 | 17,360 |
| Afterwards | right address again, echo works | the same |

Whoever is on the same network and answers like a real server can still give the P2 a false but possible address: DHCP has no protection
against that.

**The corrected services with Windows connection sharing**, 2026-12-27, LAN8720:

| Check | Own cog | Task mode |
|---|---|---|
| Address, mask, gateway, DNS server, lease of 7 days | right, after 2.2 s | right, after 4.0 s |
| Two names found, one that does not exist refused | yes | yes |
| Page of `example.com`, 20 times with a lookup each | 20 right | 20 right |
| `p2test.local` and its page from the PC | yes | yes |
| Renewal every 3 s (test copy), one TCP connection open for 16 s | 8 answers, no refusal, 491 echoes right | not run |

In own cog mode the first lookup after a start took 1.0 s both times, so its first question went unanswered; the cause was not looked for.
The 4.0 s probably contain one repeated DHCP request. Not tested: a router, the end of a lease with Windows, pulling the cable.

Not tested: the ENC624J600, W6300 and W5500 with this version, a
switch or router between, a program that waits with `net.FOREVER`, and the empty questions from others.

### SD card web server (2026-12-27)

`http_files.spin2` serves files with 6 tasks in the program's cog. Reads run in the background, so other tasks and the program go on; opening a
file blocks the cog (longest gap in the program's loop: 10 ms, 19 ms after `runAsTask()`). Results are in `TESTING.md`.

The SD driver 1.9.1 needed two changes for Spin Tools 0.57.3, both made by `tools/convert_sd_driver.pl`. `+<=` and `+>=` without brackets gave wrong
results in 96 of 320 forms tried; `+<` and `+>` were right in all. The stack and its drivers do not use `+<=` or `+>=`.

Before there was a card, the server was tested with a stand-in for the driver: 42 of 42 checks, among them tags split across two reads, a read error
half way, 12 connections broken off, and a silent client. No file was left open. Each task used at most 84 of its 256 longs of stack.

## Done when

- No frames are lost in the back-to-back test, and TCP echo is no slower than today: about 1050 KB/s on each of
  two connections at 300 MHz.
- 638 byte UDP packets in bursts of 8 at 40 bursts/s all arrive while other cogs use TCP.
- At least four cogs open, use and close sockets at the same time for an hour with no wrong data, no lost
  sockets and no hang.
- The same program runs on a second chip by changing only the driver line and its settings.
- Both modes pass the same tests, apart from the calls from other cogs in task mode.
- With DHCP and mDNS running, the back-to-back test still loses nothing.
- Each example is short enough to read in one sitting and works as written.

## Not part of this

Direct DNS updates, IGMP, IPv6, and TCP window scaling. The layers leave room for them later.
