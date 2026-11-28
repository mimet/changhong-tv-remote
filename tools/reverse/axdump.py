# Stampa leggibile di un XML binario Android (AndroidManifest.xml, ic_launcher.xml).
# Uso: python3 axdump.py file.bin
import sys,struct
d=open(sys.argv[1],'rb').read()
t,h,sz=struct.unpack_from('<HHI',d,0); assert t==3 and sz==len(d),(t,sz,len(d))
o=8;S=[];ids=[];depth=0
while o<len(d):
    t,h,sz=struct.unpack_from('<HHI',d,o)
    if t==1:
        n=struct.unpack_from('<I',d,o+8)[0];ss=struct.unpack_from('<I',d,o+20)[0]
        for i in range(n):
            p=o+ss+struct.unpack_from('<I',d,o+28+4*i)[0];l=struct.unpack_from('<H',d,p)[0];S.append(d[p+2:p+2+2*l].decode('utf-16-le'))
    elif t==0x180: ids=list(struct.unpack_from('<%dI'%((sz-8)//4),d,o+8))
    elif t==0x102:
        ns,name,ast,asz,cnt=struct.unpack_from('<iIHHH',d,o+16)
        at=[]
        for i in range(cnt):
            a=o+16+ast+i*asz;ans,an,raw,_,_,dt,dv=struct.unpack_from('<iIIHBBI',d,a)
            at.append('%s%s=%s'%('android:' if ans>=0 else '',S[an]+('(%x)'%ids[an] if an<len(ids) else ''),S[dv] if dt==3 else '%#x/t%d'%(dv,dt)))
        print('  '*depth+'<'+S[name]+' '+' '.join(at)+'>');depth+=1
    elif t==0x103: depth-=1
    o+=sz
