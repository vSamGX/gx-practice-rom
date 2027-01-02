"""make_patcher.py <version>   build/patcher/GX-Practice-Patcher.exe and latest.txt, which older patchers look at. Run tools/build.py first.
The program makes the practice ISO from the player's own disc. It holds fz.practice.rel (ours), the replays of Brave (assets/brave.pak), our changes to the race program as place and new bytes, and
checksums: nothing of the game. Compiled with the C# compiler that is part of Windows."""
import sys,os,struct,hashlib,subprocess,zlib
H=os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,H)
from region import P,GAME,B,ID
V=sys.argv[1].lstrip('v');OUT=os.environ.get('OUT') or P+'/build/patcher';EXE=OUT+'/GX-Practice-Patcher.exe';S=P+'/patcher/'
REPO='vSamGX/gx-practice-rom'  # where the patchers look for a newer one: this repository must be public for that
CSC=os.environ.get('CSC') or os.environ['WINDIR']+'/Microsoft.NET/Framework64/v4.0.30319/csc.exe'
if ID!='GFZE01':raise SystemExit('only for the US version')
def icon(out):
    """own-made: a slanted play sign and a bar, blue to cyan"""
    n=64;k=4;px=bytearray()
    for y in range(n):
        for x in range(n):
            r=g=b=a=0
            for j in range(k):
                for i in range(k):
                    u=(x+(i+.5)/k)/n;v=(y+(j+.5)/k)/n;q=max(abs(u-.5),abs(v-.5));e=max(abs(u-.5)-.36,0)**2+max(abs(v-.5)-.36,0)**2
                    if e>.12**2:continue
                    s=u+.22*(v-.5);t=(s-.42)/.38;c=(18,26,56)
                    if .2<=v<=.8 and .18<=s<=.31:c=(255,214,40)
                    elif 0<=t<=1 and abs(v-.5)<=.3*(1-t):c=(int(20+90*v),int(110+115*v),255)
                    r+=c[0];g+=c[1];b+=c[2];a+=1
            px+=bytes((r//a,g//a,b//a,a*255//(k*k))) if a else bytes(4)
    ch=lambda t,d:struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
    png=b'\x89PNG\r\n\x1a\n'+ch(b'IHDR',struct.pack('>IIBBBBB',n,n,8,6,0,0,0))+ch(b'IDAT',zlib.compress(b''.join(b'\0'+px[4*n*y:4*n*y+4*n] for y in range(n)),9))+ch(b'IEND',b'')
    dib=struct.pack('<IiiHHIIiiII',40,n,2*n,1,32,0,0,0,0,0,0)+b''.join(bytes((px[i+2],px[i+1],px[i],px[i+3])) for y in range(n-1,-1,-1) for i in range(4*n*y,4*n*y+4*n,4))+bytes(n*n//8)
    open(out,'wb').write(struct.pack('<HHH',0,1,1)+struct.pack('<BBBBHHII',n,n,0,0,1,32,len(dib),22)+dib)
rd=lambda p:open(p,'rb').read();sha=lambda b:hashlib.sha256(b).hexdigest()
os.makedirs(OUT,exist_ok=True);a,b=rd(GAME+'/main.rel'),rd(B+'/main.rel')
if len(a)!=len(b):raise SystemExit('the race program changed its length')
edits=[];i=0
while i<len(a):
    if a[i:i+4096]==b[i:i+4096]:i+=4096;continue
    if a[i]!=b[i]:
        j=i
        while j<len(a) and a[j]!=b[j]:j+=1
        edits.append((i,b[i:j]));i=j
    else:i+=1
if sum(len(x) for _,x in edits)>400:raise SystemExit('more was changed than the loader: look before giving this to anybody')
raw='https://raw.githubusercontent.com/%s/main/patcher/'%REPO
t=['version '+V,'id '+ID,'line '+sha(rd(GAME+'/line__.bin')),'main '+sha(b),'packed '+sha(rd(B+'/line__.bin')),'update '+raw,'page https://github.com/%s'%REPO]+['edit %X %s'%(o,x.hex()) for o,x in edits]
open(OUT+'/patch.txt','w',newline='\n').write('\n'.join(t)+'\n');icon(OUT+'/app.ico')
open(OUT+'/Version.cs','w').write('[assembly: System.Reflection.AssemblyTitle("GX Practice Patcher")]\n[assembly: System.Reflection.AssemblyProduct("GX Practice ROM")]\n[assembly: System.Reflection.AssemblyVersion("%s")]\n'%V)
w=lambda p:p.replace('/','\\')
subprocess.run([w(CSC),'/nologo','/target:winexe','/optimize+','/warn:4','/out:'+w(EXE),'/win32icon:'+w(OUT+'/app.ico'),'/win32manifest:'+w(S+'app.manifest'),'/resource:%s,patch'%w(OUT+'/patch.txt'),'/resource:%s,module'%w(B+'/fz.practice.rel'),'/resource:%s,brave'%w(P+'/assets/brave.pak'),'/r:System.Windows.Forms.dll','/r:System.Drawing.dll',w(S+'Patcher.cs'),w(OUT+'/Version.cs')],check=True)
open(OUT+'/latest.txt','w',newline='\n').write('version %s\nsha256 %s\n'%(V,sha(rd(EXE))))
print(EXE,os.path.getsize(EXE),'bytes; changes to the race program:',len(edits),'places,',sum(len(x) for _,x in edits),'bytes')
