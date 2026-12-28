# Copyright (c) 2026 Terry E. Trapp, KE4PJW.  MIT License: see the file LICENSE.
import socket,fcntl,struct,time
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); n=b'tapp2'
def sa(ip): return struct.pack('16sH2s4s8x',n,socket.AF_INET,b'\0\0',socket.inet_aton(ip))
for i in range(100):
    try: fcntl.ioctl(s,0x8916,sa('10.9.0.1')); break
    except OSError: time.sleep(.1)
fcntl.ioctl(s,0x891c,sa('255.255.255.0')); fcntl.ioctl(s,0x8914,struct.pack('16sH14x',n,0x1043))
