# Copyright (c) 2026 Terry E. Trapp, KE4PJW.  MIT License: see the file LICENSE.
import socket,time,sys
IP='10.9.0.2'
# closed window: tiny receive buffer, do not read for 4 s
s=socket.socket(); s.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,2048); s.settimeout(20); s.connect((IP,80)); s.sendall(b'GET /\r\n\r\n'); time.sleep(4); r=b''
while True:
    b=s.recv(700)
    if not b: break
    r+=b
print('stalled reader:', 'ok' if len(r.split(b'\r\n\r\n',1)[1])==19+400*33 else 'BAD',len(r))
# client vanishes with RST, then service still works
import struct
for i in range(12):
    c=socket.create_connection((IP,7),timeout=5); c.sendall(b'abc'); c.setsockopt(socket.SOL_SOCKET,socket.SO_LINGER,struct.pack('ii',1,0)); c.close()
c=socket.create_connection((IP,7),timeout=8); c.sendall(b'still here'); print('after 12 resets:',c.recv(100)); c.close()
