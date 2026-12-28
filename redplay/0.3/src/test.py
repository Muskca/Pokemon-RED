"""Linux: python -m pip install pyenet==1.3.17 ; python test.py"""
import subprocess as sp, tempfile, pathlib, enet, socket, threading, time, collections, os, select
clock=time.monotonic
work=tempfile.TemporaryDirectory()
root=pathlib.Path(work.name)
sp.run(['gcc','-DTEST_ROOM=24900','-O2',str(pathlib.Path(__file__).with_name('red.c')),'-o',str(root/'red')],check=True)
(root/'playit.txt').write_text('127.0.0.1 24901')
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
s.bind(('127.0.0.1',24901))
def tunnel():
    queue=collections.deque()
    host=('127.0.0.1',24872)
    while True:
        if select.select([s],[],[],.003)[0]:
            d,a=s.recvfrom(4096)
            if a!=host: guest=a
            queue.append((clock()+.09,d,guest if a==host else host))
        while queue and queue[0][0]<=clock():
            _,d,a=queue.popleft()
            s.sendto(d,a)
threading.Thread(target=tunnel,daemon=True).start()
def launch(role,name):
    return sp.Popen(['./red',role,name],cwd=root,stdin=sp.PIPE,stdout=sp.PIPE,bufsize=0)
def wait(p,msg):
    until=clock()+9
    while clock()<until and select.select([p.stdout],[],[],9)[0]:
        line=p.stdout.readline()
        print(line.decode().strip(),flush=True)
        if msg in line:return
        if not line:break
    raise RuntimeError(msg)
h=launch('host','Tomas')
g=launch('guest','Nico')
try:
    wait(h,b'PRESENTE')
    wait(g,b'PRESENTE')
    h.stdin.write(b'i')
    wait(g,b'INVITACION')
    g.stdin.write(b'a')
    wait(h,b'ENLACE ACTIVO')
    wait(g,b'ENLACE ACTIVO')
    addr=lambda p:enet.Address(b'127.0.0.1',p)
    server=enet.Host(addr(24900),2,2,0,0)
    client=enet.Host(None,1,2,0,0)
    peer=client.connect(addr(24873),2)
    payloads=[os.urandom(i) for i in (32,1024,1400,8192,32000)]
    results=[]
    end=clock()+10
    while clock()<end and len(results)<len(payloads):
        for x in (client,server):
            ev=x.service(2)
            if ev.type==enet.EVENT_TYPE_CONNECT and x==client:
                for data in payloads:peer.send(0,enet.Packet(data,enet.PACKET_FLAG_RELIABLE))
            if ev.type==enet.EVENT_TYPE_RECEIVE:
                if x==client:results.append(ev.packet.data)
                else:ev.peer.send(0,enet.Packet(ev.packet.data,enet.PACKET_FLAG_RELIABLE))
    assert results==payloads
    print('ENet OK',sum(map(len,results)),'bytes each direction',flush=True)
    wait(g,b'RTT')
    g.stdin.write(b'q')
    wait(h,b'Sin enlace')
    h.stdin.write(b'q')
    assert h.wait(timeout=2)==g.wait(timeout=2)==0
finally:
    for p in (h,g):
        if p.poll() is None:p.kill()
