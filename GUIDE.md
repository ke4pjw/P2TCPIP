# P2 Unified TCP/IP Stack: using the network in your Spin2 program

This guide is for people who write programs with the library. You do not need to know how TCP/IP works inside.
`README.md` introduces the project; `TESTING.md` has the test results; `DESIGN.md` explains how the library is built.

## What you need

- A Propeller 2 running at 200 MHz or more. The hardware tests were done at 300 MHz.
- ManAtWork's LAN8720 Ethernet board on 8 pins, starting at a multiple of 8.
- Spin Tools, version 0.57.3 or later.
- An IP address: choose a free one yourself, or let your router give one with DHCP.

## Start with an example

Each example is one short file. Open it, change `PHY_BASE` and the addresses, and load it with debug on.

| Example | Shows | Try it |
|---|---|---|
| [udp_echo.spin2](examples/udp_echo.spin2) | Receive and send UDP | Send a datagram to port 7 |
| [web_page.spin2](examples/web_page.spin2) | Accept TCP connections | Open `http://192.168.1.50/` |
| [tcp_client.spin2](examples/tcp_client.spin2) | Connect to a server | Set the address of a web server on your network |
| [e131_buffer.spin2](examples/e131_buffer.spin2) | Lighting data into a buffer | Send E1.31 universes 1 to 8 |
| [name_and_dhcp.spin2](examples/name_and_dhcp.spin2) | Address from DHCP, and a name | `ping p2demo.local` |
| [dns_lookup.spin2](examples/dns_lookup.spin2) | Find a server by its name | Needs a network with DHCP and internet |

`tcpip_demo.spin2` does several of these at once, with many tasks in one cog.

From the command line, start `spinc` in the folder `examples`:

    cd examples
    spinc -d -r -p COM6 -t udp_echo.spin2

**Do not start it in the main folder** with `spinc examples/udp_echo.spin2`. The compiler looks for `"../p2_tcpip"` from the folder
you are in first, which is then the folder *above* the project. If an older `p2_tcpip.spin2` or `eth_lan8720.spin2` is there, it is used
without a warning.

### If your program is in several files

Every file that uses the stack must name it by **exactly the same path**. If one says `"p2_tcpip"` and another
`"../p2_tcpip"`, the compiler makes two separate stacks without a warning, and only one of them is running: calls to
the other return `E_STATE`. The safest way is `"p2_tcpip"` everywhere, with the library folder given to the compiler
as `-L folder`.

## The start of every program

```spin2
OBJ
  eth : "eth_lan8720"                   ' the driver for your Ethernet chip
  net : "p2_tcpip"

VAR
  long  netMem[net.DEFAULT_LONGS]       ' memory for 4 TCP and 4 UDP sockets

PUB main() | r
  eth.setPins(0)                        ' first pin of the board
  r := net.start(eth.driver(), @netMem, net.ip4(192,168,1,50), net.ip4(255,255,255,0), net.ip4(192,168,1,1))
  if r < 0
    debug("Ethernet did not start, error ", sdec_(r))
```

The three addresses are the P2's own address, the network mask and the router. If you have no router, use `0`.

After `start()` the network runs in its own cogs. It answers ping and keeps connections alive by itself, whatever your
program does. The cable may be plugged in later, or pulled and put back; `net.linkUp()` tells you whether there is a link.

## Address from DHCP, and a name

Instead of choosing an address you can ask the network for one, and let others find the P2 by name.

```spin2
OBJ
  dhcp : "net_dhcp"
  mdns : "net_mdns"

  net.start(eth.driver(), @netMem, 0, 0, 0)             ' 0 = no address yet
  net.addService(dhcp.service(@"myname"))
  net.addService(mdns.service(@"myname"))
  if net.waitReady(30_000) < 0                          ' wait up to 30 seconds for link and address
    debug("No address")
  ip, mask, gateway := net.address()
```

- Both run in the network cog and need no more cogs. You can use one without the other.
- A name may have letters, digits and `-`, at most 32 characters.
- **DHCP** keeps the address for you. If the server says no, or the lease ends without an answer, the address is given
  up, all TCP connections end with `E_CLOSED`, and the P2 starts asking again. `dhcp.lease()` gives the seconds left.
- The name goes to the DHCP server too. Whether it then appears in your network's DNS is up to the server.
- **mDNS** makes `http://myname.local/` work without any server. If the name is taken already, the P2 uses `myname-2`:
  `mdns.name()` tells you which. Capitals make no difference.

The services tell nothing about errors: `waitReady()` returns `E_TIMEOUT` as long as there is no address.

You can write such services yourself: see `addService()` in `p2_tcpip.spin2`.

## Web server for files on an SD card

`sd_web_server.spin2` is a complete program. It serves the files on an SD card in the P2 Edge's socket (P58-P61).

1. Format the card as FAT32 and copy the contents of the folder `sdcard` to its top folder. Or leave the card in the P2 and run
   `tools\Send-SdFiles.ps1 -Port COM6`; add `-Check` to see what would change. It never deletes anything.
2. Choose your Ethernet driver and pins in `sd_web_server.spin2`, as in every program.
3. Load it into RAM: `spinc -d -r -p COM6 -t sd_web_server.spin2`. Then open http://p2web.local/.

**Without an Ethernet chip**, the same program can use PPP over the USB cable: compile with `-D PPP`, or remove the `'` before `#define PPP`
near the top of the file. Leave debug off:

    spinc -D PPP -r -p COM6 sd_web_server.spin2

Then connect the computer as described in [A serial line instead of an Ethernet chip](#a-serial-line-instead-of-an-ethernet-chip-ppp) and open
http://192.168.7.1/ or http://p2web.local/. For Linux, set `WINDOWS = FALSE`. The speed is `PPP_BAUD`, 2,000,000 baud.

The program itself does not go on the card. Never put a file named `_BOOT_P2.BIX` there: the P2 could start from it.

To use the server in your own program, declare `web : "http_files"` and copy these lines:

```spin2
  web.addString(@"GREETING", @greeting)         ' a text
  web.addNumber(@"VISITS", @visits)             ' a long
  web.start(80, SD_CS, SD_MOSI, SD_MISO, SD_SCK)
  repeat
    tasknext()                                  ' the servers run here
```

**Values in a page.** In a file whose name ends in `.P2P`, `<%=@GREETING%>` becomes the text `greeting` as it is at that moment. Capitals
and small letters are the same. A name that you have not added stays on the page as it is. The text goes in unchanged: if
it can come from outside, replace `<` by `&lt;` first.

**File names** have at most 8 characters, a dot, and 3 more, because the SD driver knows no others. `/index.html` is also found, by the
short name that Windows gives it (`INDEX~1.HTM`), if the part before the dot has at most 6 characters.

**Folders.** For an address ending in `/`, the server looks for `INDEX.HTM`, `INDEX.P2P` and `INDEX.TXT`, in this order.

**Error pages** are `/ERRORS/400.HTM`, `404`, `405`, `414` and `500` (or `.P2P`). Begin links and pictures in them with `/`. If a page is
missing, and when there is no card (503), the server sends one line of its own.

**File types** are in the table `mimeTypes` at the end of `http_files.spin2`. Change `MIME_TEXTS` when you add one.

| Call | What it does |
|---|---|
| `start(port, cs, mosi, miso, sck)` | Mount the card and start 6 server tasks in this cog. 0, or an error; without a card the server still runs |
| `addString(name, text)`, `addNumber(name, address)` | A value for `.P2P` pages, 32 at most. The name must stay where it is in memory |
| `checkCard()` | Mount the card again if it has failed or was changed. Call it every few seconds; without a card it holds up your cog for about 2 seconds |
| `hits()` | Files sent |

It costs one cog for the SD driver, and your cog runs the server tasks. While it opens a file, your loop waits: 10 ms at most
in our tests.

## UDP: single messages

UDP sends separate messages, called datagrams. They are quick, but one can get lost and nobody tells you.

```spin2
  u := net.udpOpen(7)                                   ' a socket on port 7
  n, ip, port := net.udpRecv(u, @buf, 1500, 1000)       ' wait up to 1000 ms
  if n >= 0
    net.udpSend(u, ip, port, @buf, n)                   ' answer the sender
```

- A datagram can be up to 1470 bytes.
- `udpSend()` does not wait. If it returns `E_FULL`, nothing was sent: try again a little later.
- To send to everybody on your network, use address `net.ip4(255,255,255,255)`.

## TCP server: wait for others to connect

TCP is a connection that carries a stream of bytes. Everything arrives, in order, or you get an error.

```spin2
  net.tcpListen(80)
  repeat
    s := net.tcpAccept(80, net.FOREVER)                 ' a socket for this connection
    n := net.tcpRecv(s, @buf, 512, 5000)                ' 1 .. 512 bytes, or 0 or less
    net.tcpSendStr(s, @"Hello")
    net.tcpClose(s)
```

- `tcpRecv()` returns what has arrived, which can be less than was sent in one go. For text, `tcpRecvLine()` collects
  a whole line for you.
- `0` from `tcpRecv()` means that the other side has finished sending.
- If the other side disappears, for example because the cable was pulled, the network notices it: a few seconds after the link
  returns, or after about half a minute to a minute of silence. `tcpRecv()` and `tcpSend()` then return `E_CLOSED`. Close the socket
  as always. While the cable is out, a waiting `tcpRecv()` goes on waiting, so give it a time limit if that matters.
- `tcpSend()` waits while its buffer is full and returns when everything is queued.
- Always call `tcpClose()`, also after an error. Otherwise the socket stays in use.

## TCP client: connect to somebody

```spin2
  s := net.tcpConnect(net.ip4(192,168,1,200), 80, 5000) ' wait up to 5 seconds
  if s >= 0
    net.tcpSendStr(s, @"Hello")
    net.tcpClose(s)
```

`tcpConnect()` needs an IP address. If you have a name, look it up first.

## Finding an address by name (DNS)

```spin2
OBJ
  dns : "net_dns"

  net.addService(dns.service(0))
  dns.serverFrom(@dhcp.dnsServer)                       ' use the DNS server that DHCP tells us

  r, ip := dns.lookup(@"example.com", 5000)             ' wait up to 5 seconds
  if r == 0
    s := net.tcpConnect(ip, 80, 5000)
```

- With a fixed address, name the server yourself: `dns.service(net.ip4(192,168,1,1))`. That is often your router.
- **Check `r`, not `ip`.** Many good addresses are negative numbers in Spin2.
- `lookup()` can be called from any cog or task. Four run at the same time; others wait for their turn.
- Without an answer it asks again after 1, 2, 4, 4 ... seconds, until your time is up.
- It asks each time and remembers nothing. For many connections to one server, keep the address yourself.
- It does not find `.local` names, IPv6 addresses, or short names without a domain.

| `r` | Name | Meaning |
|---|---|---|
| 0 | | `ip` is the address |
| -1 | `E_TIMEOUT` | No answer in time |
| -10 | `E_STATE` | `addService()` has not been called |
| -11 | `E_NOADDR` | The P2 has no IP address yet |
| -12 | `E_NAME` | No such name, or it has no IPv4 address |
| -13 | `E_NOSERVER` | No DNS server is known |
| -14 | `E_SERVER` | The DNS server reported a problem |

## E1.31 lighting data

E1.31 packets come in bursts, so this uses a **handler**: a method of yours that the network calls for each packet.

```spin2
  net.udpHandler(net.udpOpen(5568), @onE131)

PUB onE131(p, n, fromIp, fromPort)
  ' p points at the packet: copy what you need, now
```

The handler runs in the network cog. It must be short, and must not wait or call `TASKNEXT()`. `udpSend()` is allowed.

[e131_buffer.spin2](examples/e131_buffer.spin2) checks each packet and keeps the latest levels of 8 universes in hub
RAM, where any cog can read them.

- It expects one sender per universe. It does not compare priorities.
- It writes a universe while your lighting code may be reading it. If you need whole frames, copy the levels at a
  moment that suits you.
- With multicast, a switch that does IGMP snooping may not pass the packets on. Use unicast then.

## Keep your application apart from the chip

Put your application in an object of its own that declares only the stack. The top program chooses the chip, starts the
network and then calls the application:

```spin2
{ top program }
OBJ
  eth : "../eth_lan8720"                ' the only lines about the chip: this one ...
  net : "../p2_tcpip"
  web : "web_server"

  eth.setPins(0)                        ' ... and this one
  net.start(eth.driver(), @netMem, ...)
  web.run(80)
```

[web_page.spin2](examples/web_page.spin2), [web_page_enc624.spin2](examples/web_page_enc624.spin2),
[web_page_w6100.spin2](examples/web_page_w6100.spin2), [web_page_w6300.spin2](examples/web_page_w6300.spin2) and
[web_page_w5500.spin2](examples/web_page_w5500.spin2) do this for five chips with the same [web_server.spin2](examples/web_server.spin2).

**Keep the application file in the same folder as the top program, and write the path of `p2_tcpip` the same way in
both.** Otherwise the compiler can give the application a second copy of the stack, which is not running, without a
warning. The program is then about 8 KB larger than it should be, and `tcpListen()` returns false.

## Another Ethernet chip

Only the driver line and its settings change. For an ENC624J600 or ENC424J600 on SPI:

```spin2
OBJ
  eth : "eth_enc624j600"

  eth.setPins(cs, sck, si, so)                          ' any four pins; si and so are the chip's names
  net.start(eth.driver(), @netMem, ...)                 ' as before
```

It also uses one cog, takes 12 KB for its buffers, and is slower than the LAN8720: a TCP echo runs at
about 600 KB/s. INT/SPISEL must be pulled up
to 3.3 V when the power comes on, or the chip starts with its parallel interface and `start()` returns `E_DRIVER`. 100 k is
enough for a bare chip. The mikroETH 100 board has a 100 k pull-down there, so it needs 10 k, and its jumper J4 must be off.
With long wires, call `eth.setSpeed(2_000_000)` after `setPins()`.

For a WIZnet W6100 or W5500 on SPI; the driver finds out which one it is:

```spin2
OBJ
  eth : "eth_wiznet"

DAT
myMac byte  $02, $50, $32, $61, $00, $01                ' different for each board on your network

  eth.setPins(cs, sck, mosi, miso, reset)               ' any five pins; reset = -1 if it is not connected
  net.setMac(@myMac)                                    ' needed: the chip has no MAC address of its own
  net.start(eth.driver(), @netMem, ...)                 ' as before
```

Without `setMac()`, `start()` returns `E_DRIVER`. Begin your own address with `$02`, which marks it as not given out by a
manufacturer. The driver uses one cog and 12 KB for its buffers. The chip's own TCP/IP is not used; the chip only passes whole
frames. A TCP echo runs at about 750 KB/s. A W6100 board must select SPI mode: on the Spinner Edge board that means jumper J1
removed. SPI runs at up to 22 MHz; with long wires, call `eth.setSpeed(2_000_000)` after `setPins()`.

A W6300 on quad SPI uses the same driver file and also needs `setMac()`. Only the pins differ:

```spin2
  eth.setQuadPins(cs, sck, d0, reset)                   ' data on d0 to d0 + 3; d0 MUST be a multiple of 4
```

It is about twice as fast as the W6100: a TCP echo runs at about 1550 KB/s.

`eth.name()` gives the driver's name as a text, for a message or a page. The address stays valid. Every driver of this library has it.
For a WIZnet chip, call it after `start()`: only then does the driver know which of the three it is.

`DESIGN.md` describes what a driver must provide, if you want to write one for another chip.

## A serial line instead of an Ethernet chip (PPP)

A computer can also reach the P2 over a serial line, without any Ethernet chip. The USB cable that loads your programs is enough. Only the
driver lines change:

```spin2
OBJ
  ppp : "ppp_serial"

  ppp.setPins(63, 62, 2_000_000)                        ' receive, transmit, baud: here the programming port
  ppp.setDialUp(true)                                   ' for Windows; leave this out for Linux
  ppp.setAddresses(net.ip4(192,168,7,1), net.ip4(192,168,7,2))  ' ours, and the one for the computer
  net.start(ppp.driver(), @netMem, 0, 0, 0)
  net.addService(ppp.service())                         ' gives the stack its address when the line is up
```

The complete program is [web_page_ppp.spin2](examples/web_page_ppp.spin2).

- On the programming port, compile **without debug** and close the terminal: they use the same pins. Any other two pins work too, with a USB
  serial adapter (3.3 V) or wires to a Raspberry Pi: each side's transmit goes to the other's receive, and GND to GND.
- **Both sides must use the same speed.** At 2,000,000 baud a file arrives at up to 180 KB/s, at 115,200 baud at about 10 KB/s. If your serial
  adapter or long wires cannot do 2,000,000, choose less on both sides. The driver uses one cog.
- There is no password, and one computer per line. The other devices on your network do not see the P2.

### Windows

Windows offers PPP only for ports that have a modem entry. There is no modem: `tools\windows\p2ppp.inf` makes such an entry for the cable.
Tested with Windows 11 on ARM, which installed it without a prompt. The file is **not signed**, so another PC may warn you or refuse it.

1. Run `control telephon.cpl`. On the tab "Modems" choose "Add", and tick "Don't detect my modem; I will select it from a list".
2. Choose "Have Disk" and the file `p2ppp.inf`, then "P2 serial cable (PPP)" and the COM port of the P2.
3. In PowerShell, in the folder `tools\windows`, run `.\New-P2Connection.ps1`. It makes the connection `P2`. If Windows does not allow scripts:
   `powershell -ExecutionPolicy Bypass -File New-P2Connection.ps1`.
4. Load the program into the P2, connect with `rasdial P2` or in the network settings, and open http://192.168.7.1/. Connecting takes about 7
   seconds. `rasdial P2 /disconnect` hangs up.

You can also make the connection by hand: device "P2 serial cable (PPP)", number `1`, no user name, speed 2,000,000, no hardware flow control. Then
change two defaults of Windows. Under IPv4, "Advanced", turn off "Use default gateway on remote network", or your internet traffic goes to the
P2. And set "Idle time before hanging up" to "never": Windows hangs up after 20 minutes without traffic.

**Hanging up resets the P2** when the line is its programming port, because Windows switches the DTR line. No program can prevent that.

- A program in RAM is then gone. Windows cannot connect again until you load it again: error 692.
- To connect again without loading, put the program into the flash memory: `spinc -D PPP -f -p COM6 sd_web_server.spin2`. This
  replaces what is there. The P2 then starts it after each reset, and Windows can connect again at once. Or use a separate USB
  serial adapter on two other pins, which does not reset the P2.

While Windows is connected, the COM port is in use and you cannot load.

| Windows says | Meaning |
|---|---|
| Error 633 | The COM port is in use, for example by a terminal, or the modem entry is wrong |
| Error 692 | The P2 does not answer: no program in it, `setDialUp(true)` is missing, or the two speeds differ |

### Linux

Not tested yet. Leave out `setDialUp()`. This should connect, with the port's own name:

    sudo pppd /dev/ttyUSB0 2000000 noauth local nocrtscts nodetach

## Using more than one cog

Any object, in any cog, can use the same running network. It declares the library and makes calls. Only the main program
calls `start()`.

```spin2
{ clock.spin2: answers on port 13, in its own cog }
OBJ
  net : "p2_tcpip"

VAR
  long  stack[200]

PUB start()
  cogspin(NEWCOG, run(), @stack)

PRI run() | s
  net.tcpListen(13)
  repeat
    s := net.tcpAccept(13, net.FOREVER)
    net.tcpSendStr(s, @"Hello from another cog")
    net.tcpClose(s)
```

**The one rule: at any moment, one reader and one writer per socket.** They may be different cogs. Different sockets
need no care at all. After `tcpClose()`, `tcpAbort()` or `udpClose()`, do not use that socket any more.

You can also use Spin2 tasks: calls that wait let the other tasks in the same cog go on.

**To save a cog,** call `net.runAsTask()` before `start()`. The network then shares your cog. It is slower, and your
program must keep calling `TASKNEXT()` or a call that waits, or the network stops.

## Memory and number of sockets

| You need | How |
|---|---|
| 4 TCP and 4 UDP sockets | `start()` with `long netMem[net.DEFAULT_LONGS]`, about 55 KB |
| Another number | `startSized()`, see `tcpip_demo.spin2` |

A TCP socket takes 8.2 KB and a UDP socket 4 KB. The LAN8720 driver takes 24 KB, or 12 KB with
`RX_BUFS = 8`: `eth : "eth_lan8720" | RX_BUFS = 8`. Then about 1% of E1.31 packets can be lost while TCP is busy.

**Do not write** `net : "p2_tcpip" | ...` to change a size. That gives you a second, separate network without a warning.

## Error numbers

| Value | Name | Meaning |
|---|---|---|
| -1 | `E_TIMEOUT` | Nothing happened in the time you gave |
| -2 | `E_CLOSED` | The connection is closed or was refused, or the UDP socket is not open |
| -3 | `E_NOSOCK` | All sockets are in use |
| -4 | `E_NOROUTE` | `tcpConnect()`: nobody has that address, or there is no link |
| -5 | `E_SIZE` | The datagram is too large |
| -6 | `E_DRIVER` | The board does not answer: check the pins |
| -7 | `E_NOCOG` | No free cog, task or lock |
| -8 | `E_MEMORY` | Too little memory for this number of sockets |
| -9 | `E_FULL` | The UDP send queue is full: try again |
| -10 | `E_STATE` | `start()` has not succeeded yet, or was called twice |
| -11 | `E_NOADDR` | The P2 has no IP address yet: use `waitReady()` |

Use `net.FOREVER` as the time to wait without a limit.

## All calls

Times are in ms. `s` is a TCP socket, `u` a UDP socket.

| Call | Does |
|---|---|
| `ip4(a, b, c, d)` | Makes an address |
| `setMac(pMac)` | Before `start()`: use these 6 bytes, not the address stored on the board |
| `runAsTask()` | Before `start()`: share your cog |
| `start(driver, pMem, ip, mask, gateway)` | Starts the network; 0 or an error |
| `startSized(driver, pMem, longs, tcpSocks, udpSocks, ip, mask, gateway)` | The same, with your own number of sockets |
| `waitReady(ms)` | Waits for link and address; 0 or an error |
| `address()`, `setAddress(ip, mask, gateway)` | Our address, mask and router; changes them while running |
| `addService(pTable)` | Adds a background job such as DHCP; 0 or an error, at most 4 |
| `serviceSend(sport, ip, port, p, n, hops)`, `serviceMax()` | For writing services: send; longest call so far in us |
| `version()` | Version of the library as text, such as `20261227.1.1` |
| `linkUp()`, `macAddr()` | Link state; address of the 6 byte MAC address |
| `tcpListen(port)` | Allows connections to a port, at most 4 ports; false if there is no room or the port is 0 |
| `tcpAccept(port, ms)` | Waits for a connection; a socket or an error |
| `tcpConnect(ip, port, ms)` | Connects; a socket or an error |
| `tcpSend(s, p, n)`, `tcpSendStr(s, pz)` | Sends bytes or a string; the number of bytes or an error |
| `tcpRecv(s, p, max, ms)` | Receives; the number of bytes, 0 at the end, or an error |
| `tcpRecvLine(s, p, max, ms)` | Receives a line of text; its length, or an error |
| `tcpAvailable(s)`, `tcpUnsent(s)` | Bytes waiting to be read; bytes not yet confirmed by the other side |
| `tcpConnected(s)`, `tcpPeer(s)` | Whether you can send; the other side's address and port |
| `tcpClose(s)`, `tcpAbort(s)` | Sends the rest and closes; drops the connection at once |
| `udpOpen(port)` | Opens a port, or any free one for 0; a socket or an error |
| `udpRecv(u, p, max, ms)` | Receives; length (or an error), address, port |
| `udpSend(u, ip, port, p, n)` | Queues a datagram; `n` or an error |
| `udpHandler(u, method)`, `udpClose(u)` | Sets a handler; closes the socket |
| `udpDropped(u)`, `udpNoRoute()` | Datagrams lost: receive buffer full; address did not answer |
| `stats()`, `rxStats()` | Counters for finding faults |

## When it does not work

| What you see | Look at |
|---|---|
| Error -6 | `PHY_BASE`, and whether the board is seated well |
| It starts, but ping gets no answer | Cable, `net.linkUp()`, and whether the PC is on the same network: `192.168.1.x` here |
| Ping works, but a program on the PC gets nothing | The port number, and `tcpListen()` or `udpOpen()` |
| `tcpConnect()` gives -1, but ping works | A firewall on the other computer |
| Now and then `tcpAccept()` gets no more connections | A socket that is not closed after an error |
| UDP packets are missing | `udpDropped(u)`: read faster. `rxStats()`: "full" counts up: more `RX_BUFS` (LAN8720) |
| It works, but nothing happens for long times after `runAsTask()` | A loop without `TASKNEXT()` |
