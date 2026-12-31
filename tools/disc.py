"""disc.py <iso> list [text]          files on the disc
disc.py <iso> get <out folder>       the programs (main.dol, all .rel, line__.bin) and the decoded main.rel
Only ever reads the ISO."""
import sys,os,struct
KEYS={'E':(0xCD8F3,0x9B36BB94,0xAF8910BE),'P':(0xCD8F3,0x9B36BB94,0xAF8910BE),'J':(0x4F107,0xB5FB6483,0xDEADDEAD)}
def crypt(b,reg):
    a,m,s=KEYS[reg];n=(len(b)+3)//4;w=struct.unpack('>%dI'%n,b+b'\0'*(n*4-len(b)));o=[]
    for x in w: s=(s*m+a)&0xffffffff;o.append(x^s)
    return struct.pack('>%dI'%n,*o)[:len(b)]
def unlz(b):
    """AV's LZ: little-endian packed size (without the 8 header bytes), then plain size; 4096-byte ring starting at 0xFEE"""
    size,out=struct.unpack('<II',b[:8]);r=bytearray(4096);p=0xFEE;i=8;o=bytearray()
    while len(o)<out:
        f=b[i];i+=1
        for k in range(8):
            if len(o)>=out:break
            if f>>k&1: c=b[i];i+=1;o.append(c);r[p]=c;p=p+1&4095
            else:
                a,l=b[i],b[i+1];i+=2;q=a|(l&0xF0)<<4
                for j in range((l&15)+3):
                    c=r[q+j&4095];o.append(c);r[p]=c;p=p+1&4095
                    if len(o)>=out:break
    return bytes(o)
class Disc:
    def __init__(s,p):
        s.f=open(p,'rb');h=s.at(0,0x440);s.id=h[:6].decode();dol,fst,n=struct.unpack('>3I',h[0x420:0x42c]);t=s.at(fst,n);c=struct.unpack('>I',t[8:12])[0];s.files={};d=[(c,'')]
        for i in range(1,c):
            while i>=d[-1][0]:d.pop()
            a,o,l=struct.unpack('>3I',t[i*12:i*12+12]);q=c*12+(a&0xffffff);m=t[q:t.index(b'\0',q)].decode('shift-jis')
            if a>>24:d.append((l,d[-1][1]+m+'/'))
            else:s.files[d[-1][1]+m]=(o,l)
        h=s.at(dol,0x100);s.files['sys/main.dol']=(dol,max(struct.unpack('>I',h[i*4:i*4+4])[0]+struct.unpack('>I',h[0x90+i*4:0x94+i*4])[0] for i in range(18)))
    def at(s,o,n):s.f.seek(o);return s.f.read(n)
    def read(s,n):return s.at(*s.files[n])
if __name__=='__main__':
    d=Disc(sys.argv[1])
    if sys.argv[2]=='list':
        for n,(o,l) in sorted(d.files.items()):
            if len(sys.argv)<4 or sys.argv[3] in n:print('%9d %s'%(l,n))
    else:
        o=sys.argv[3];os.makedirs(o,exist_ok=True)
        for n in d.files:
            if n.endswith(('.rel','.dol','line__.bin','.str')):open(os.path.join(o,os.path.basename(n)),'wb').write(d.read(n))
        open(os.path.join(o,'main.rel'),'wb').write(unlz(crypt(d.read('enemy_line/line__.bin'),d.id[3])));print(d.id,sorted(os.listdir(o)))
