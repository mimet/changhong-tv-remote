# Verifica indipendente della firma APK Signature Scheme v2 (digest a blocchi, firma RSA, certificato).
# Uso: python3 v2verify.py file.apk
# verifica indipendente secondo la specifica APK Signature Scheme v2
import sys,struct,hashlib,zipfile
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding
d=open(sys.argv[1],'rb').read()
eocd=d.rindex(b'PK\x05\x06'); cdo=struct.unpack_from('<I',d,eocd+16)[0]
assert d[cdo-16:cdo]==b'APK Sig Block 42'
sz=struct.unpack_from('<Q',d,cdo-24)[0]; bs=cdo-sz-8
assert struct.unpack_from('<Q',d,bs)[0]==sz
p=bs+8; v=None
while p<cdo-24:
    l=struct.unpack_from('<Q',d,p)[0]; i=struct.unpack_from('<I',d,p+8)[0]
    if i==0x7109871a: v=d[p+12:p+8+l]
    p+=8+l
def rd(b,o): n=struct.unpack_from('<I',b,o)[0]; return b[o+4:o+4+n],o+4+n
signers,_=rd(v,0); signer,_=rd(signers,0)
signed,o=rd(signer,0); sigs,o=rd(signer,o); pub,o=rd(signer,o)
dg,o2=rd(signed,0); certs,o2=rd(signed,o2)
s1,_=rd(sigs,0); alg=struct.unpack_from('<I',s1,0)[0]; sig,_=rd(s1,4)
k=serialization.load_der_public_key(pub); k.verify(sig,signed,padding.PKCS1v15(),hashes.SHA256())
c1,_=rd(certs,0); cert=x509.load_der_x509_certificate(c1)
assert cert.public_key().public_bytes(serialization.Encoding.DER,serialization.PublicFormat.SubjectPublicKeyInfo)==pub
d1,_=rd(dg,0); dig,_=rd(d1,4)
eo=bytearray(d[eocd:]); struct.pack_into('<I',eo,16,bs)
cds=[]
for sec in (d[:bs],d[cdo:eocd],bytes(eo)):
    for i in range(0,len(sec),1<<20):
        c=sec[i:i+(1<<20)]; cds.append(hashlib.sha256(b'\xa5'+struct.pack('<I',len(c))+c).digest())
top=hashlib.sha256(b'\x5a'+struct.pack('<I',len(cds))+b''.join(cds)).digest()
assert top==dig, 'digest mismatch'
z=zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None
print('v2 OK alg %#x, cert %s, sha256 cert %s'%(alg,cert.subject.rfc4514_string(),hashlib.sha256(c1).hexdigest()[:16]))
