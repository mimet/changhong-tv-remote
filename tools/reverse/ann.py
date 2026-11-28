# Risolve i caricamenti PC-relative (ldr rX,[pc,#n] + add rX,pc) e stampa costanti e stringhe puntate.
# Uso: python3 ann.py libIppCore.so ipp2.s ipp3.s
import sys,re,struct
lib,asm,out=sys.argv[1:4]
d=open(lib,'rb').read()
def w(a): return struct.unpack('<I',d[a:a+4])[0]
def s(a):
    if a<0 or a>=len(d): return None
    e=d.find(b'\0',a); t=d[a:e]
    if 2<=len(t)<200 and all(32<=c<127 or c in (9,10) for c in t): return t.decode()
    return None
lit={}
o=[]
for line in open(asm):
    m=re.match(r'\s+([0-9a-f]+):\s+\S+(?: \S+)?\s+\t(\w+)\t(.*)',line)
    if m:
        a=int(m.group(1),16);op=m.group(2);args=m.group(3)
        mm=re.match(r'(r\d+), \[pc, #(0x[0-9a-f]+)\]',args)
        if op=='ldr' and mm:
            la=((a+4)&~3)+int(mm.group(2),16); v=w(la); lit[mm.group(1)]=v
            line=line.rstrip('\n')+'   ; =0x%x\n'%v
        mm=re.match(r'(r\d+), pc$',args)
        if op=='add' and mm and mm.group(1) in lit:
            v=(lit[mm.group(1)]+a+4)&0xffffffff; st=s(v)
            line=line.rstrip('\n')+'   ; ->0x%x %s\n'%(v,repr(st) if st else '')
    o.append(line)
open(out,'w').writelines(o)
