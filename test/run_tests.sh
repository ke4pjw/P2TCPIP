#!/bin/bash
# Copyright (c) 2026 Terry E. Trapp, KE4PJW.  MIT License: see the file LICENSE.
# Run the stack in the P2 emulator against this machine's TCP/IP.  Linux or WSL2, as root:
#   sudo bash run_tests.sh [test_net.bin]
# Build test_net.bin first (see TESTING.md).  Needs gcc, python3 and /dev/net/tun.
cd "$(dirname "$0")"
BIN=${1:-test_net.bin}
[ -f "$BIN" ] || { echo "$BIN not found - compile test_net.spin2 first"; exit 1; }
gcc -O2 -w -fwrapv -o /tmp/p2emu p2emu.c -lm || exit 1
start() { ( DROPRX=$1 DROPTX=$1 /tmp/p2emu "$BIN" 120 >/tmp/p2emu.log 2>&1 & ); python3 ifup.py; sleep 1.5; }
stop()  { pkill -INT p2emu; sleep 1; tail -2 /tmp/p2emu.log; }
echo "== ping";                    start 0;   python3 ping.py;       stop
echo "== everything at once";      start 0;   python3 tcp_test.py 15; stop
echo "== stalled reader, resets";  start 0;   python3 stall_test.py; stop
echo "== 10% loss each way";       start 100; python3 tcp_test.py 60; stop
