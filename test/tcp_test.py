# Copyright (c) 2026 Terry E. Trapp, KE4PJW.  MIT License: see the file LICENSE.
import socket,threading,time,os,sys,hashlib
IP='10.9.0.2'; T=float(sys.argv[1]) if len(sys.argv)>1 else 20; SZ=int(sys.argv[2]) if len(sys.argv)>2 else 100000
res={}
def srv():
    s=socket.socket(); s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1); s.bind(('10.9.0.1',9000)); s.listen(1); s.settimeout(T)
    try:
        c,a=s.accept(); c.settimeout(T); d=b''; t=time.time()
        while True:
            b=c.recv(65536)
            if not b: break
            d+=b
        exp=b''.join(bytes([i])*4 for i in range(256))*100+b'END'
        res['P2 connects out, sends 102 KB']=('ok' if d==exp else 'BAD len %d'%len(d))+' %.2fs'%(time.time()-t)
    except Exception as e: res['P2 connects out, sends 102 KB']='FAIL %r'%e
def echo(n):
    k='echo #%d %d KB'%(n,SZ//1000)
    try:
        s=socket.create_connection((IP,7),timeout=T); s.settimeout(T); d=os.urandom(SZ); r=b''; t=time.time()
        def tx(): s.sendall(d); s.shutdown(socket.SHUT_WR)
        th=threading.Thread(target=tx); th.start()
        while True:
            b=s.recv(65536)
            if not b: break
            r+=b
        th.join(); res[k]=('ok' if r==d else 'BAD %d/%d'%(len(r),len(d)))+' %.2fs'%(time.time()-t); s.close()
    except Exception as e: res[k]='FAIL %r'%e
def web(n):
    ok=0;t=time.time()
    for i in range(10):
        try:
            s=socket.create_connection((IP,80),timeout=T); s.sendall(b'GET / HTTP/1.1\r\nHost: x\r\n\r\n'); r=b''
            while True:
                b=s.recv(65536)
                if not b:break
                r+=b
            s.close(); ok+= r.startswith(b'HTTP/1.0 200 OK\r\n') and len(r.split(b'\r\n\r\n',1)[1])==19+400*33
        except Exception as e: res['web err']=repr(e)
    res['web #%d 10 pages of 13 KB'%n]='%d/10 %.2fs'%(ok,time.time()-t)
def udp():
    s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.settimeout(.5); ok=0
    for i in range(50):
        d=os.urandom([1,2,3,18,500,1000][i%6]); s.sendto(d,(IP,7))
        try: ok+= s.recv(3000)==d
        except Exception: pass
    res['udp echo']='%d/50'%ok
    for i in range(200): s.sendto(b'x'*638,(IP,5568)); time.sleep(.0002)
def refused():
    s=socket.socket(); s.settimeout(5)
    try: s.connect((IP,81)); res['closed port']='CONNECTED?'
    except ConnectionRefusedError: res['closed port']='refused ok'
    except Exception as e: res['closed port']='FAIL %r'%e
th=[threading.Thread(target=f,args=a) for f,a in[(srv,()),(echo,(1,)),(echo,(2,)),(web,(1,)),(web,(2,)),(udp,()),(refused,())]]
[x.start() for x in th];[x.join() for x in th]
for k in sorted(res): print('%-32s %s'%(k,res[k]))
