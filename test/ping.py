# Copyright (c) 2026 Terry E. Trapp, KE4PJW.  MIT License: see the file LICENSE.
import socket,struct,time,os
def ck(b):
    if len(b)&1:b+=b'\0'
    t=sum(struct.unpack('!%dH'%(len(b)//2),b)); t=(t>>16)+(t&65535); t+=t>>16; return ~t&65535
s=socket.socket(socket.AF_INET,socket.SOCK_RAW,1); s.settimeout(3)
for q,n in enumerate([8,56,57,333,1400]):
    d=os.urandom(n); h=struct.pack('!BBHHH',8,0,0,77,q); p=struct.pack('!BBHHH',8,0,ck(h+d),77,q)+d
    t=time.time(); s.sendto(p,('10.9.0.2',0))
    try:
        while 1:
            r=s.recv(4000)
            if r[20]==0 and r[28:]==d: print('ping',n,'ok %.1f ms'%((time.time()-t)*1e3)); break
    except Exception as e: print('ping',n,'FAIL',e)
