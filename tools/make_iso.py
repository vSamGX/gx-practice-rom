"""make_iso.py [out.iso] [original.iso]   the practice ISO: a copy of the player's own disc with a new race program, fz.practice.rel and fz.brave.pak (Brave's replays) added.
Only reads the original. The result holds game data: for the user alone, never to be shared."""
import sys,os,shutil,struct,hashlib
H=os.path.dirname(os.path.abspath(__file__));P=os.path.dirname(H);sys.path.insert(0,H)
from disc import Disc
from region import *
def make(out,iso=ISO):
    if os.path.abspath(out).lower().startswith('f:'):raise SystemExit('never on F:')
    d=Disc(iso)
    if d.id!=ID:raise SystemExit('this is not the %s F-Zero GX'%NAME)
    if d.read('enemy_line/line__.bin')!=open(GAME+'/line__.bin','rb').read():raise SystemExit('this F-Zero GX was changed before: use the original')
    line,mod=[open(B+'/'+n,'rb').read() for n in('line__.bin','fz.practice.rel')];new=[(b'fz.practice.rel',mod),(b'fz.brave.pak',open(P+'/assets/brave.pak','rb').read())]
    at,old=d.files['enemy_line/line__.bin']
    h=bytearray(d.at(0,0x440));dol,fst,n,most=struct.unpack('>4I',h[0x420:0x430]);t=bytearray(d.at(fst,n));cnt=struct.unpack('>I',t[8:12])[0]
    if len(line)>old:raise SystemExit('the race program became too long')
    used=sorted([(o,o+l) for o,l in d.files.values() if l and o!=at]+[(at,at+len(line)),(0,0x2440),(fst,fst+n)]);size=os.path.getsize(iso)
    used.append((size,size))
    def room(l,al,near):
        best=None;end=0
        for a,b in used:
            q=(end+al-1)//al*al
            if end and q+l<=a and (best is None or abs(q-near)<abs(best-near)):best=q
            end=max(end,b)
        if best is None:raise SystemExit('no room on the disc')
        used.append((best,best+l));used.sort();return best
    pos=[room(len(b),32,at) for _,b in new]
    # the list of files: two more at its end, in the main folder; line__.bin has a new length. The list keeps its length: it lies at the top of
    # the memory, and cheat codes such as "Debug menu" write to fixed places in it. Room comes from names that are the end of another name.
    names=bytes(t[cnt*12:]);e=bytearray(t[:cnt*12]);found=0;row=[]
    for i in range(1,cnt):
        a,o,l=struct.unpack_from('>3I',e,12*i);q=a&0xffffff;row.append((i,a>>24,names[q:names.index(b'\0',q)]))
        if not a>>24 and o==at and l==old:struct.pack_into('>I',e,12*i+8,len(line));found+=1
    if found!=1:raise SystemExit('line__.bin not found once')
    have={x for _,_,x in row};host={}
    for x in sorted(have,key=len):
        for k in range(1,len(x)):
            if x[k:] in have:host.setdefault(x[k:],x)
    gone={};need=sum(12+len(n)+1 for n,_ in new)
    for x in sorted(host,key=len,reverse=True):
        if need<=0:break
        if x not in gone.values() and host[x] not in gone:gone[x]=host[x];need-=len(x)+1
    if need>0:raise SystemExit('no room in the list of files')
    pool=b'';where={}
    for _,_,x in row:
        if x not in gone and x not in where:where[x]=len(pool);pool+=x+b'\0'
    for x,y in gone.items():where[x]=where[y]+len(y)-len(x)
    for i,d1,x in row:struct.pack_into('>I',e,12*i,d1<<24|where[x])
    struct.pack_into('>I',e,8,cnt+len(new))
    for (x,b),o in zip(new,pos):e+=struct.pack('>3I',len(pool),o,len(b));pool+=x+b'\0'
    t=bytes(e)+pool
    if len(t)>n:raise SystemExit('the list of files became too long')
    t+=bytes(n-len(t))
    print('list of files unchanged in place and length, %d; shared names: %s; new files at %s; line__.bin at %X'%(n,b' '.join(gone).decode('shift-jis'),' '.join('%X'%x for x in pos),at))
    shutil.copyfile(iso,out+'.part');os.replace(out+'.part',out)  # always afresh: an older one may have left something in other places
    os.chmod(out,0o666)
    with open(out,'r+b') as f:
        for o,b in[(fst,t),(at,line+bytes(old-len(line)))]+[(o,b) for (_,b),o in zip(new,pos)]:f.seek(o);f.write(b)
    # look again: every file but the changed ones must be the same place and length, and the new ones readable
    g=Disc(out);bad=[k for k,v in d.files.items() if g.files.get(k)!=v]
    if bad!=['enemy_line/line__.bin'] or g.read('enemy_line/line__.bin')!=line or any(g.read(x.decode())!=b for x,b in new):raise SystemExit('the check failed: %s'%bad)
    print(out,os.path.getsize(out)>>20,'MB, checked')
if __name__=='__main__':make(sys.argv[1] if len(sys.argv)>1 else P+'/build/F-Zero GX Practice %s.iso'%NAME.replace('Japanese','JP'),*sys.argv[2:3])
