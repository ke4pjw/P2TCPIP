# Copyright (c) 2026 Terry E. Trapp, KE4PJW.  MIT License: see the file LICENSE.
import socket,time
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
t=time.time(); n=0
while time.time()-t<4:
    try: s.sendto(b'x'*638,('10.9.0.2',5568)); n+=1
    except OSError: time.sleep(.0005)
print('sent',n)
