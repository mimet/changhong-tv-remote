# Decodifica le tabelle packed/sparse-switch di un metodo (es. id pulsante -> codice tasto).
# Uso: python3 sw.py classes.dex dex.pkl "Lclasse;" metodo
import sys,struct,pickle,re
d=open(sys.argv[1],'rb').read()
S,T,M,codes=pickle.load(open(sys.argv[2],'rb'))
U=lambda o:struct.unpack_from('<I',d,o)[0];H=lambda o:struct.unpack_from('<H',d,o)[0]
I=lambda o:struct.unpack_from('<i',d,o)[0]
for (cls,name),c in codes:
    if cls!=sys.argv[3] or name!=sys.argv[4]: continue
    n=U(c+12);base=c+16
    for i in range(n):
        w=H(base+2*i)
        if w==0x0100:  # packed
            sz=H(base+2*i+2);first=I(base+2*i+4)
            print('packed',[(first+k,I(base+2*i+8+4*k)) for k in range(sz)])
        if w==0x0200:
            sz=H(base+2*i+2)
            keys=[I(base+2*i+4+4*k) for k in range(sz)];tg=[I(base+2*i+4+4*sz+4*k) for k in range(sz)]
            print('sparse',[(hex(a),b) for a,b in zip(keys,tg)])
    # also find switch op location
    for i in range(n):
        w=H(base+2*i)
        if w&0xff in (0x2b,0x2c) and i<n-2: print('switch at %04x off %d'%(i,I(base+2*i+2)))
