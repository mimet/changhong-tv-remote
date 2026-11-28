# Disassembler Dalvik ridotto (costanti, campi, invoke, switch) per cercare i metodi che usano un pattern.
# Uso: python3 dis.py classes.dex dex.pkl "regex" [v]   (v = stampa anche il codice)
import sys,struct,pickle
d=open(sys.argv[1],'rb').read()
S,T,M,codes=pickle.load(open(sys.argv[2],'rb'))
U=lambda o:struct.unpack_from('<I',d,o)[0]
H=lambda o:struct.unpack_from('<H',d,o)[0]
fo=U(0x54+8)  # field_ids off? header: field_ids_size@80, off@84
fs,fo=U(80),U(84)
F=[]
for i in range(fs):
    c,t,n=struct.unpack_from('<HHI',d,fo+8*i);F.append((T[c],S[n]))
sz={}
def r(a,b,n):
    for x in range(a,b+1): sz[x]=n
r(0,0,1);r(1,1,1);r(2,2,2);r(3,3,3);r(4,4,1);r(5,5,2);r(6,6,3);r(7,7,1);r(8,8,2);r(9,9,3)
r(0xa,0xe,1);r(0xf,0x11,1);r(0x12,0x12,1);r(0x13,0x13,2);r(0x14,0x14,3);r(0x15,0x15,2);r(0x16,0x16,2);r(0x17,0x17,3);r(0x18,0x18,5);r(0x19,0x19,2)
r(0x1a,0x1a,2);r(0x1b,0x1b,3);r(0x1c,0x1c,2);r(0x1d,0x1e,1);r(0x1f,0x1f,2);r(0x20,0x20,2);r(0x21,0x21,1);r(0x22,0x22,2);r(0x23,0x23,2);r(0x24,0x24,3);r(0x25,0x25,3);r(0x26,0x26,3);r(0x27,0x27,1)
r(0x28,0x28,1);r(0x29,0x29,2);r(0x2a,0x2a,3);r(0x2b,0x2c,3);r(0x2d,0x31,2);r(0x32,0x37,2);r(0x38,0x3d,2);r(0x3e,0x43,1);r(0x44,0x51,2);r(0x52,0x5f,2);r(0x60,0x6d,2)
r(0x6e,0x72,3);r(0x73,0x73,1);r(0x74,0x78,3);r(0x79,0x7a,1);r(0x7b,0x8f,1);r(0x90,0xaf,2);r(0xb0,0xcf,1);r(0xd0,0xd7,2);r(0xd8,0xe2,2);r(0xe3,0xff,1)
def dis(c,out):
    n=U(c+12);p=c+16;e=p+2*n
    while p<e:
        w=H(p);op=w&0xff
        if op==0 and w>>8 in (1,2,3):
            k=w>>8
            if k==1: p+=(H(p+2)*2+4)*2
            elif k==2: p+=(H(p+2)*4+2)*2
            else: p+=((H(p+2)*U(p+4)+1)//2+4)*2
            continue
        A=w>>8
        s=None
        if op==0x12: s='const/4 v%d, %d'%(A&15,((A>>4)^8)-8)
        elif op==0x13: s='const/16 v%d, %d'%(A,struct.unpack_from('<h',d,p+2)[0])
        elif op==0x14: s='const v%d, %d'%(A,struct.unpack_from('<i',d,p+2)[0])
        elif op==0x15: s='const/high16 v%d, 0x%x'%(A,H(p+2)<<16)
        elif op==0x1a: s='const-string v%d, %r'%(A,S[H(p+2)])
        elif 0x60<=op<=0x6d: s='sget v%d, %s.%s'%(A,*F[H(p+2)])
        elif 0x52<=op<=0x5f: s='iget/put v%d, %s.%s'%(A&15,*F[H(p+2)])
        elif 0x6e<=op<=0x72 or 0x74<=op<=0x78:
            m=M[H(p+2)];g=H(p+4)
            s='invoke %s.%s {%s}'%(m[0],m[1],','.join('v%d'%((g>>(4*i))&15) for i in range(A>>4)) if op<0x74 else 'range v%d..'%g)
        elif op==0x2b or op==0x2c: s='switch v%d'%A
        elif 0x32<=op<=0x3d: s='if-%x v%d'%(op,A)
        if s: out.append('  %04x: %s'%((p-c-16)//2,s))
        p+=2*sz.get(op,1)
import re
pat=sys.argv[3]
for (cls,name),c in codes:
    out=[]
    try: dis(c,out)
    except Exception as ex: continue
    if any(re.search(pat,l) for l in out):
        print('==',cls,name)
        if len(sys.argv)>4: print('\n'.join(out))
