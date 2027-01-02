"""make_brave.py <folder of .gci> <ghosts...>   assets/brave.pak, which the disc has as fz.brave.pak: replays of the player Brave, each with its ghost.
Only buttons, machine and track of a replay are kept (from 0x20A0 of the file), none of its pictures. Japanese files are changed to the US layout (replays.py).
The ghosts come from the mod itself: tools/try_36.py PART=0 lets it learn each replay from a memory card and writes out/ghost_<course>.bin.
The file: 0x400 bytes of list (at, size, course, machine, parts, time), then the ghosts, 0x3EC0 bytes each, then the replays."""
import sys,glob,struct,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)));from replays import Replay
SIZE=0x3EC0;L=[]
for f in glob.glob(sys.argv[1]+'/*.gci'):
    r=Replay(open(f,'rb').read());c=r.racers[0];g=open('out/ghost_%d.bin'%r.course,'rb').read()[:SIZE].ljust(SIZE,b'\0')
    n=struct.unpack('>H',g[0x18:0x1A])[0];own=g[4];p=g[5:8];ms=g[0x24]*60000+g[0x25]*1000+struct.unpack('>H',g[0x26:0x28])[0]
    if g[1]!=r.course or (c['machine']<41)!=(own==0) or r.count!=1:raise SystemExit('ghost and replay do not belong together: '+f)
    if c['custom'] and p!=bytes(c['record'][0x81A4+8*i] for i in range(3)):raise SystemExit('another machine: '+f)
    L.append((r.course,ms,c['machine'],p[0]<<10|p[1]-25<<5|p[2]-50 if own else 0,g[:0x28+16*n].ljust(SIZE,b'\0'),r.american()));print(os.path.basename(f),'course',r.course,'machine',c['machine'],'parts',list(p) if own else '','time %d.%03d'%divmod(ms,1000),'notes',n,'bytes',len(L[-1][5]))
ORDER=[1,16,26,8,5,14,7,11,13,3,15,10,29,9,27,24,25,17,21,28,31,32,33,34,35,36];L.sort(key=lambda x:(ORDER.index(x[0]) if x[0] in ORDER else 99,x[1]))
at=0x400+SIZE*len(L);head=b'';tail=b''
for c,ms,car,parts,g,d in L:head+=struct.pack('>IIBBHI',at+len(tail),len(d),c,car,parts,ms);tail+=d
if len(head)>0x3F0:raise SystemExit('too many')
os.makedirs('assets',exist_ok=True);open('assets/brave.pak','wb').write(head.ljust(0x400,b'\0')+b''.join(x[4] for x in L)+tail);print('assets/brave.pak',os.path.getsize('assets/brave.pak'))
