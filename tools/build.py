"""build.py   compiles src/practice.c to build/<game id>/fz.practice.rel and adds its loader to the race program: line__.bin there. REGION=E (US) or J (Japan)
Needs zig (a C compiler): the ZIG variable, or the copy found below."""
import os,sys,struct,subprocess,glob
H=os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,H);from rel import syms
from region import *
os.makedirs(B,exist_ok=True)
ZIG=os.environ.get('ZIG') or next(iter(glob.glob(os.path.expanduser('~/Downloads/*/*/toolchain/zig-*/zig.exe'))),'zig')
C=CFG;K=P+'/build/cache'
def cc(src,o):
    env=dict(os.environ,ZIG_GLOBAL_CACHE_DIR=K,ZIG_LOCAL_CACHE_DIR=K)
    subprocess.run([ZIG,'cc','-target','powerpc-freestanding-eabihf','-mcpu=750','-Os','-ffreestanding','-fno-builtin','-fno-stack-protector','-fno-pic','-fno-unwind-tables','-fno-asynchronous-unwind-tables','-fno-sanitize=all','-g0','-fno-jump-tables','-Wall','-DREGION_'+R,'-c',src,'-o',o],check=True,env=env)
def link(obj,out,modid):
    d=open(obj,'rb').read();so=struct.unpack('>I',d[32:36])[0];n,si=struct.unpack('>HH',d[48:52]);S=[list(struct.unpack('>10I',d[so+40*i:so+40*i+40])) for i in range(n)]
    st=S[si][4];nm=lambda b,o:d[b+o:d.index(b'\0',b+o)].decode()
    kind=lambda s:None if not s[2]&2 else 6 if s[1]==8 else 1 if s[2]&4 else 5 if s[2]&1 else 4
    body={1:bytearray(),4:bytearray(),5:bytearray()};bss=0;at={}
    for i,s in enumerate(S):
        k=kind(s)
        if not k or s[1] not in(1,8) or not s[5]:continue
        al=max(s[8],4)
        if k==6:bss=-(-bss//al)*al;at[i]=(6,bss);bss+=s[5]
        else:
            b=body[k];b+=b'\0'*(-len(b)%al);at[i]=(k,len(b));b+=d[s[4]:s[4]+s[5]]
    main={nn:({'.text':1,'.rodata':4,'.data':5,'.bss':6}.get(k),a) for k,v in syms(C+'main_rel/symbols.txt').items() for a,nn in v};dol={nn:a for k,v in syms(C+'symbols.txt').items() for a,nn in v}
    sy=next(s for s in S if s[1]==2);strs=S[sy[6]][4];Y=[struct.unpack('>IIIBBH',d[sy[4]+16*i:sy[4]+16*i+16]) for i in range(sy[5]//16)];own={}
    def where(i):
        o,v,_,info,_,sec=Y[i];name=nm(strs,o)
        if sec and sec<0xff00:k,b=at[sec];return modid,k,b+v
        if name in main and main[name][0]:return (1,)+main[name]
        if name in dol:return 0,0,dol[name]
        raise SystemExit('not found in the game: '+name)
    for i,(o,v,_,info,_,sec) in enumerate(Y):
        if info>>4==1 and sec and sec<0xff00:own[nm(strs,o)]=where(i)
    open(out[:-4]+'.sym','w').write(''.join('%s %d %X\n'%((nm(strs,y[0]),)+where(i)[1:]) for i,y in enumerate(Y) if y[5] and y[5]<0xff00 and y[5] in at and nm(strs,y[0])))
    R={1:[],modid:[],0:[]}
    for s in S:
        if s[1]!=4 or s[7] not in at:continue
        k,b=at[s[7]]
        for j in range(s[5]//12):
            o,inf,ad=struct.unpack('>IIi',d[s[4]+12*j:s[4]+12*j+12]);t=inf&255
            if t not in(1,4,5,6,10):raise SystemExit('link type %d'%t)
            m,ts,a=where(inf>>8);R[m].append((k,b+o,t,ts,a+ad))
    f=bytearray(0x4c+7*8);sec=[(0,0)]*7
    for k in(1,2,3,4,5):
        x=body.get(k,b'\0\0\0\0') or b'\0\0\0\0';f+=b'\0'*(-len(f)%32);sec[k]=(len(f)|(k==1),len(x));f+=x
    sec[6]=(0,bss);f+=b'\0'*(-len(f)%8);imp=len(f);f+=bytes(24);tab=[]
    for m in(1,modid,0):
        if m==modid:fix=len(f)
        tab.append((m,len(f)));cur=None
        for k,o,t,ts,a in sorted(R[m]):
            if k!=cur:f+=struct.pack('>HBBI',0,202,k,0);cur=k;p=0
            while o-p>0xffff:f+=struct.pack('>HBBI',0xffff,201,0,0);p+=0xffff
            f+=struct.pack('>HBBI',o-p,t,ts,a&0xffffffff);p=o
        f+=struct.pack('>HBBI',0,203,0,0)
    for i,x in enumerate(tab):struct.pack_into('>II',f,imp+8*i,*x)
    e=[own[x][2] for x in('_prolog','_epilog','_unresolved')]
    struct.pack_into('>12I',f,0,modid,0,0,7,0x4c,0,0,3,bss,tab[0][1],imp,24);f[0x30:0x34]=bytes((1,1,1,0));struct.pack_into('>5I',f,0x34,*e,32,32);struct.pack_into('>I',f,0x48,fix)
    for i,x in enumerate(sec):struct.pack_into('>II',f,0x4c+8*i,*x)
    open(out,'wb').write(f)
    if len(f)+bss+64>0x1C000:raise SystemExit('the module is too big for the 112 KB the loader takes: %d + %d'%(len(f),bss))
    print(os.path.basename(out),len(f),'bytes, working memory',bss)
CALL=0x3A0  # STUB: a function nothing calls (0xA0 bytes), and the last call before the main loop
def race(out):
    """main.rel with the loader of fz.practice.rel in it, packed as the disc has it. The loader takes 112 KB off the top of the memory before the game shares it out, so nothing else moves."""
    from rel import Rel
    from disc import crypt,unlz
    M={n:a for a,n in syms(C+'main_rel/symbols.txt')['.text']};D={n:a for l in syms(C+'symbols.txt').values() for a,n in l}
    STUB,PRINT,UNPACK,FILM=[M[n] for n in('fn_1_1528D0','fn_1_107900','fn_1_A5AA0','fn_1_105724')];COUNT=M['start_countdown']+0x108
    dol=open(GAME+'/main.dol','rb').read();i=next(i for i in range(0x100,len(dol)-8,4) if dol[i:i+2]==b'\x3d\xa0' and dol[i+4:i+6]==b'\x61\xad')  # lis r13; ori r13: where its small variables are
    ARENA=(D['__OSArenaHi']-struct.unpack('>I',dol[i+2:i+4]+dol[i+6:i+8])[0])&0xffff;HEAP=D['OSSetCurrentHeap'];NEW=D['OSCreateHeap']-HEAP
    d=bytearray(open(GAME+'/main.rel','rb').read());r=Rel(GAME+'/main.rel');T=r.sec[1][0];w=lambda a:struct.unpack_from('>I',d,T+a)[0]
    def put(a,old,new):
        if old is not None and w(a)!=old:raise SystemExit('main.rel is not the one expected at %X: %08X'%(a,w(a)))
        struct.pack_into('>I',d,T+a,new)
    bl=lambda a,to:0x48000001|(to-a)&0x3fffffc
    put(CALL,bl(CALL,PRINT),bl(CALL,STUB))
    put(COUNT,bl(COUNT,FILM),0x60000000)  # start_countdown keeps the film of the starting signal (see raceExit)
    if w(STUB+0x9C)!=0x4E800020:raise SystemExit('the free place is not free')
    name=b'fz.practice.rel\0';c=[0x7C0802A6,0x9421FFF0,0x90010014,0x93E1000C,0x93C10008,('bl',PRINT),
       0x3FE00000|HEAP>>16,0x63FF0000|HEAP&0xffff,                       # r31 = OSSetCurrentHeap
       0x808D0000|ARENA,0x3C64FFFE,0x38634000,0x906D0000|ARENA, # __OSArenaHi 0x1C000 lower
       0x399F0000|NEW,0x7D8903A6,0x4E800421,            # OSCreateHeap(new top, old top)
       0x7FE903A6,0x4E800421,0x7C7E1B78,            # work in it, remember the heap before
       0x429F0005,0x7C6802A6,('name',3),('obj',4),('bl',UNPACK),0x7FC3F378,0x7FE903A6,0x4E800421,
       0x83C10008,0x83E1000C,0x80010014,0x7C0803A6,0x38210010,0x4E800020]
    at=STUB+4*len(c);here=STUB+4*(c.index(0x429F0005)+1)
    if len(c)*4+24>0xA0:raise SystemExit('the loader is too long')
    for i,x in enumerate(c):
        a=STUB+4*i
        if type(x)==tuple:x=bl(a,x[1]) if x[0]=='bl' else 0x38630000|(at-here) if x[0]=='name' else 0x38830010
        put(a,None,x)
    d[T+at:T+at+24]=name+bytes(8)
    # the two links into the old function do nothing from now on
    n=0
    for m,o in struct.iter_unpack('>II',r.d[r.imp:r.imp+r.impn]):
        sec=p=0
        while 1:
            df,t,ts,ad=struct.unpack('>HBBI',d[o:o+8]);p+=df
            if t==203:break
            if t==202:sec,p=ts,0
            elif t!=201 and sec==1 and STUB<=p<STUB+0xA0:d[o+2]=0;n+=1
            o+=8
    if n!=2:raise SystemExit('expected 2 links in the free place, found %d'%n)
    open(B+'/main.rel','wb').write(d);x=P+'/build/squash.exe'
    if not os.path.exists(x):subprocess.run([ZIG,'cc','-O2',H+'/squash.c','-o',x],check=True,env=dict(os.environ,ZIG_GLOBAL_CACHE_DIR=K,ZIG_LOCAL_CACHE_DIR=K))
    subprocess.run([x,B+'/main.rel',B+'/main.lz'],check=True);z=open(B+'/main.lz','rb').read()
    if unlz(z)!=bytes(d):raise SystemExit('packing went wrong')
    open(out,'wb').write(crypt(z,R));print(os.path.basename(out),len(z),'bytes, the original has',os.path.getsize(GAME+'/line__.bin'))
def dev():
    """dev.json: Dolphin lays the two files over the disc, for quick tests"""
    import json,shutil;shutil.copyfile(P+'/assets/brave.pak',B+'/fz.brave.pak')
    b=B.replace('\\','/');open(B+'/dev.xml','w').write('<wiidisc version="1"><id game="'+ID+'"/><options><section name="P"><option name="P" id="p" default="1"><choice name="On"><patch id="p"/></choice></option></section></options><patch id="p" root="/"><file disc="/fz.practice.rel" external="fz.practice.rel" resize="true" create="true"/><file disc="/fz.brave.pak" external="fz.brave.pak" resize="true" create="true"/><file disc="/enemy_line/line__.bin" external="line__.bin" resize="true"/></patch></wiidisc>')
    json.dump({'type':'dolphin-game-mod-descriptor','version':1,'display-name':'GX Practice','base-file':ISO,'riivolution':{'patches':[{'xml':b+'/dev.xml','root':b,'options':[{'section-name':'P','option-id':'p','choice':1}]}]}},open(B+'/dev.json','w'))
if __name__=='__main__':
    cc(P+'/src/practice.c',B+'/practice.o');link(B+'/practice.o',B+'/fz.practice.rel',77)
    if '-m' not in sys.argv or not os.path.exists(B+'/line__.bin'):race(B+'/line__.bin')  # -m: only the module changed
    if os.path.exists(H+'/live.py'):dev()  # only where the tests are
