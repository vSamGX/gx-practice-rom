"""rel.py <file.rel> info                    sections, imports from other modules
rel.py <file.rel> strings [min]            readable text (Shift-JIS too) with section offsets
rel.py <file.rel> refs <sec|name> <hex>    code/data that points at an address of this module
rel.py <file.rel> uses <symbols.txt> [text] what this module takes from main.rel, by the decomp's names
Sections of main.rel: 1 .text 4 .rodata 5 .data 6 .bss (see info)."""
import sys,struct,re,bisect
class Rel:
    def __init__(s,p):
        d=s.d=open(p,'rb').read();h=struct.unpack('>12I',d[:48]);s.id,_,_,s.n,so=h[:5];s.ver=h[7];s.bss=h[8];s.rel,s.imp,s.impn=struct.unpack('>3I',d[0x24:0x30])
        s.sec=[(a&~1,l) for a,l in struct.iter_unpack('>II',d[so:so+s.n*8])];s.rl=[]
        for m,o in struct.iter_unpack('>II',d[s.imp:s.imp+s.impn]):
            sec=at=0
            while 1:
                df,t,ts,ad=struct.unpack('>HBBI',d[o:o+8]);o+=8
                if t==203:break
                at+=df
                if t==202:sec,at=ts,0;continue
                if t==201:continue
                s.rl.append((sec,at,t,m,ts,ad))
def syms(p):
    r={}
    for l in open(p,encoding='utf8'):
        m=re.match(r'(\S+) = (\.\w+):0x([0-9A-F]+);.*?(?:size:0x([0-9A-Fa-f]+))?',l)
        if m:r.setdefault(m[2],[]).append((int(m[3],16),m[1]))
    for k in r:r[k].sort()
    return r
def name(S,sec,a):
    v=S.get(sec,[]);i=bisect.bisect_right(v,(a,'~'))-1
    if i<0:return '%s:%X'%(sec,a)
    return v[i][1]+('+%X'%(a-v[i][0]) if a>v[i][0] else '')
SEC={1:'.text',4:'.rodata',5:'.data',6:'.bss'}
if __name__=='__main__':
    sys.stdout.reconfigure(encoding='utf8');r=Rel(sys.argv[1]);c=sys.argv[2]
    if c=='info':
        print('module',r.id,'version',r.ver);[print(i,'file 0x%X size 0x%X'%x) for i,x in enumerate(r.sec) if x[1]];import collections;print('links',collections.Counter(x[3] for x in r.rl))
    elif c=='strings':
        n=int(sys.argv[3]) if len(sys.argv)>3 else 5
        for i,(o,l) in enumerate(r.sec):
            if not o:continue
            for m in re.finditer(rb'(?:[\x20-\x7e\n\t]|[\x81-\x9f\xe0-\xef][\x40-\x7e\x80-\xfc]){%d,}'%n,r.d[o:o+l]):
                try:t=m[0].decode('shift-jis')
                except Exception:continue
                if i!=1:print(i,'%X'%m.start(),repr(t))
    elif c=='refs':
        a=int(sys.argv[4],16);b=int(sys.argv[3])
        for x in r.rl:
            if x[3]==r.id and x[4]==b and x[5]==a:print('section',x[0],'at 0x%X'%x[1],'type',x[2])
    elif c=='uses':
        S=syms(sys.argv[3]);u={}
        for sec,at,t,m,ts,ad in r.rl:
            if m==1:u.setdefault((SEC.get(ts,str(ts)),ad),[]).append(at)
        for (sc,ad),w in sorted(u.items()):
            q=name(S,sc,ad)
            if len(sys.argv)<5 or re.search(sys.argv[4],q):print(sc,'%X'%ad,q,'used at',' '.join('%X'%x for x in w[:8]))
