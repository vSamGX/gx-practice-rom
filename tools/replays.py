"""replays.py   reads F-Zero GX replay files (.gci). Replay(bytes): course, laps, racers, n button runs; .american() = the same replay as the US game stores it"""
import glob,os,sys
class Bits:  # the first bit is the highest of the value; the bits of a byte from the lowest
    def __init__(s,d):s.d=d;s.p=0
    def __call__(s,n):
        v=0
        for _ in range(n):v=v<<1|(s.d[s.p>>3]>>(s.p&7)&1);s.p+=1
        return v
class Replay:
    def __init__(s,g):
        s.game=g[:4].decode();s.name=g[8:40].split(b'\0')[0].decode();s.data=g[0x20A0:];s.date=g[0x64:0x84].split(b'\0')[0].decode('latin1');b=Bits(s.data)
        b(8);s.version=b(7);s.course=b(6);b(64);s.count=b(5);s.laps=b(3);s.mode=b(2);b(1);s.kind=b(7);s.racers=[]
        for i in range(s.count):
            r=dict(human=b(1),machine=b(6));b(5) if s.version>=3 else 0;r['level']=b(7) if s.version>=2 else 0
            if r['human']:
                r['colour']=b(2)
                if s.version<2:r['level']=b(7)
                r['custom']=b(1)
                if r['custom']:r['record']=bytes(b(8) for _ in range(0x81C0))
            s.racers.append(r)
        n=sum(r['human'] for r in s.racers)
        if s.version>=4:b(n)
        b(2*n)
        if s.version>=5:b(20)
        s.events=b(8);b(s.events*(14+14+4+5*5+192*n+192));s.at=b.p;s.n=b(13 if s.game[3]=='J' else 14)+1;s.frames=0
        for _ in range(s.n):q=b(8);b(22);k=b(8);b(16);s.frames+=(k+1)*(q&7==4)
        s.end=b.p
        if s.end>8*len(s.data):raise ValueError('the file ends too early')
    def american(s):  # the number of button runs has 13 bits in the Japanese game, 14 in the others
        v=int.from_bytes(s.data[:(s.end+7)//8],'little');e=s.end
        if s.game[3]=='J':v=v&((1<<s.at)-1)|v>>s.at<<(s.at+1);e+=1
        b=(v&((1<<e)-1)).to_bytes((e+7)//8,'little');return b+bytes(-len(b)%32)
if __name__=='__main__':
    for f in sorted(x for a in sys.argv[1:] for x in glob.glob(a+'/*.gci')):
        r=Replay(open(f,'rb').read());c=r.racers[0];a=Replay(b'GFZE'+bytes(4)+b'x'+bytes(0x2097)+r.american());print(os.path.basename(f),r.date,'v%d course %d laps %d racers %d kind %d machine %d level %d custom %d'%(r.version,r.course,r.laps,r.count,r.kind,c['machine'],c['level'],c['custom']),[c['record'][0x81A4+8*i:0x81A4+8*i+8].hex() for i in range(3)] if c['custom'] else '','runs',r.n,a.n,'frames',r.frames,a.frames,'events',r.events,'bytes',len(r.american()),'name',c['record'][:16] if c['custom'] else '')
