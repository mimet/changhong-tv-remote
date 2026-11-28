# Estrae da resources.arsc la mappa id risorsa -> tipo/nome (per dare un nome agli id dei pulsanti).
# Uso: python3 arsc.py resources.arsc res.pkl
import sys,struct,pickle
d=open(sys.argv[1],'rb').read()
def sp(o):
    t,h,sz,cnt,scnt,fl,so,sso=struct.unpack_from('<HHIIIIII',d,o)
    u8=fl&0x100;res=[]
    for i in range(cnt):
        p=o+so+struct.unpack_from('<I',d,o+h+4*i)[0]
        if u8:
            n=d[p];p+=1+(1 if n&0x80 else 0);n=d[p];
            if n&0x80: n=((n&0x7f)<<8)|d[p+1];p+=1
            p+=1;res.append(d[p:p+n].decode('utf8','replace'))
        else:
            n=struct.unpack_from('<H',d,p)[0];p+=2;res.append(d[p:p+2*n].decode('utf16','replace'))
    return res,o+sz
o=12;gs,o=sp(o)
names={}
t,h,sz=struct.unpack_from('<HHI',d,o);pid=struct.unpack_from('<I',d,o+8)[0]
ts=struct.unpack_from('<I',d,o+268)[0];ks=struct.unpack_from('<I',d,o+276)[0]
types,_=sp(o+ts);keys,_=sp(o+ks)
p=o+h;end=o+sz
while p<end:
    t,hh,s=struct.unpack_from('<HHI',d,p)
    if t==0x0201:
        tid=d[p+8];cnt=struct.unpack_from('<I',d,p+12)[0];es=struct.unpack_from('<I',d,p+16)[0]
        for i in range(cnt):
            eo=struct.unpack_from('<I',d,p+hh+4*i)[0]
            if eo==0xffffffff: continue
            k=struct.unpack_from('<I',d,p+es+eo+4)[0]
            names[(pid<<24)|(tid<<16)|i]=types[tid-1]+'/'+keys[k]
    p+=s
pickle.dump(names,open(sys.argv[2],'wb'));print(len(names))
