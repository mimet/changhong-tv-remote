# Parser minimo di classes.dex: stringhe, tipi, metodi e code item, salvati in un pickle.
# Uso: python3 dex.py classes.dex dex.pkl
import sys,struct
d=open(sys.argv[1],'rb').read()
U=lambda o:struct.unpack_from('<I',d,o)[0]
H=lambda o:struct.unpack_from('<H',d,o)[0]
def uleb(o):
    r=0;s=0
    while True:
        b=d[o];o+=1;r|=(b&0x7f)<<s;s+=7
        if b<0x80: return r,o
def mutf(o):
    n,o=uleb(o);e=d.index(b'\0',o);return d[o:e].decode('utf8','replace')
ss,so=U(56),U(60); ts,to=U(64),U(68); ms,mo=U(88),U(92); cs,co=U(96),U(100)
S=[mutf(U(so+4*i)) for i in range(ss)]
T=[S[U(to+4*i)] for i in range(ts)]
M=[]
for i in range(ms):
    c,p,n=struct.unpack_from('<HHI',d,mo+8*i);M.append((T[c],S[n]))
codes=[]
for i in range(cs):
    o=co+32*i;cls=T[U(o)];cd=U(o+24)
    if not cd: continue
    p=cd;sf,p=uleb(p);if_,p=uleb(p);dm,p=uleb(p);vm,p=uleb(p)
    for _ in range(sf+if_): _,p=uleb(p);_,p=uleb(p)
    for cnt in (dm,vm):
        idx=0
        for _ in range(cnt):
            di,p=uleb(p);idx+=di;_,p=uleb(p);c,p=uleb(p)
            if c: codes.append((M[idx],c))
import pickle
pickle.dump((S,T,M,codes),open(sys.argv[2],'wb'))
print(len(codes),'methods')
