"""Costruisce l'APK senza Android SDK: manifest binario (AXML), resources.arsc minimo con
l'icona adattiva, zip e firma APK Signature Scheme v2.

Scelte rispetto all'app originale (iSmartPhoneClient, target SDK 18, librerie solo armeabi):
- targetSdkVersion 29: supera il blocco di installazione di Android 14+ (target < 23/24)
  e resta sotto la soglia del permesso "rete locale" di Android 17 (target 37+);
- minSdkVersion 24: necessario per getifaddrs() e per la sola firma v2;
- hasCode=false e android.app.NativeActivity: nessun classes.dex;
- solo lib/arm64-v8a.
Uso: mkapk.py libremote.so output.apk chiave.pem (la chiave viene creata se manca)."""
import struct, zipfile, io, hashlib, sys, os, datetime
from cryptography import x509
from cryptography.x509.oid import NameOID
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import rsa, padding

PKG = 'it.piloda.tvremote'
LABEL = 'Changhong TV remote controller'
VCODE, VNAME = 3, '1.2'
ANDROID_NS = 'http://schemas.android.com/apk/res/android'

A = {  # attributi framework -> id risorsa
    'label': 0x01010001, 'icon': 0x01010002, 'name': 0x01010003, 'theme': 0x01010000,
    'hasCode': 0x0101000c, 'exported': 0x01010010, 'screenOrientation': 0x0101001e,
    'configChanges': 0x0101001f, 'value': 0x01010024, 'minSdkVersion': 0x0101020c,
    'versionCode': 0x0101021b, 'drawable': 0x01010199, 'versionName': 0x0101021c, 'targetSdkVersion': 0x01010270,
}
T_REF, T_STR, T_DEC, T_HEX, T_BOOL = 0x01, 0x03, 0x10, 0x11, 0x12

cfg = 0x0080 | 0x0020 | 0x0400 | 0x0100 | 0x0200 | 0x0800 | 0x1000 | 0x0004 | 0x0008
# (tag, [(ns?, attr, type, value)], children)
tree = ('manifest', [(0, 'package', T_STR, PKG), (1, 'versionCode', T_DEC, VCODE), (1, 'versionName', T_STR, VNAME)], [
    ('uses-sdk', [(1, 'minSdkVersion', T_DEC, 24), (1, 'targetSdkVersion', T_DEC, 29)], []),
    ('uses-permission', [(1, 'name', T_STR, 'android.permission.INTERNET')], []),
    ('uses-permission', [(1, 'name', T_STR, 'android.permission.ACCESS_NETWORK_STATE')], []),
    ('uses-permission', [(1, 'name', T_STR, 'android.permission.ACCESS_WIFI_STATE')], []),
    ('uses-permission', [(1, 'name', T_STR, 'android.permission.CHANGE_WIFI_MULTICAST_STATE')], []),
    ('application', [(1, 'label', T_STR, LABEL), (1, 'icon', T_REF, 0x7f010000), (1, 'hasCode', T_BOOL, 0),
                     (1, 'theme', T_REF, 0x01030009)], [
        ('activity', [(1, 'name', T_STR, 'android.app.NativeActivity'), (1, 'label', T_STR, LABEL),
                      (1, 'exported', T_BOOL, 1), (1, 'screenOrientation', T_DEC, 1),
                      (1, 'configChanges', T_HEX, cfg)], [
            ('meta-data', [(1, 'name', T_STR, 'android.app.lib_name'), (1, 'value', T_STR, 'remote')], []),
            ('intent-filter', [], [
                ('action', [(1, 'name', T_STR, 'android.intent.action.MAIN')], []),
                ('category', [(1, 'name', T_STR, 'android.intent.category.LAUNCHER')], []),
            ]),
        ]),
    ]),
])

def strpool(strings):
    data = b''; offs = []
    for x in strings:
        offs.append(len(data))
        data += struct.pack('<H', len(x)) + x.encode('utf-16-le') + b'\0\0'
    while len(data) % 4: data += b'\0'
    hdr = 28; start = hdr + 4 * len(strings)
    return struct.pack('<HHIIIIII', 1, hdr, start + len(data), len(strings), 0, 0, start, 0) + b''.join(struct.pack('<I', o) for o in offs) + data

ICON_XML = ('adaptive-icon', [], [
    ('background', [(1, 'drawable', T_REF, 0x7f010002)], []),
    ('foreground', [(1, 'drawable', T_REF, 0x7f010001)], []),
])
PATHS = ['res/drawable-nodpi-v4/ic_launcher.png', 'res/drawable-nodpi-v4/ic_fg.png',
         'res/drawable-nodpi-v4/ic_bg.png', 'res/drawable-anydpi-v26/ic_launcher.xml']

def arsc():
    def config(density, sdk):
        c = bytearray(64); struct.pack_into('<I', c, 0, 64)
        struct.pack_into('<H', c, 14, density); struct.pack_into('<H', c, 24, sdk)
        return bytes(c)
    keys = ['ic_launcher', 'ic_fg', 'ic_bg']
    # costruzione esplicita
    def tchunk(cfg, entries):
        n = len(keys); hs = 20 + 64
        offs = b''; ent = b''
        for k in range(n):
            if k not in entries: offs += struct.pack('<I', 0xffffffff); continue
            offs += struct.pack('<I', len(ent))
            ent += struct.pack('<HHI', 8, 0, k) + struct.pack('<HBBI', 8, 0, T_STR, entries[k])
        start = hs + len(offs)
        return struct.pack('<HHIBBHII', 0x201, hs, start + len(ent), 1, 0, 0, n, start) + cfg + offs + ent
    spec = struct.pack('<HHIBBHI', 0x202, 16, 16 + 4 * len(keys), 1, 0, 0, len(keys)) + struct.pack('<III', 0x0500, 0x0100, 0x0100)
    t1 = tchunk(config(0xffff, 4), {0: 0, 1: 1, 2: 2})
    t2 = tchunk(config(0xfffe, 26), {0: 3})
    tsp = strpool(['drawable']); ksp = strpool(keys)
    name = PKG.encode('utf-16-le').ljust(256, b'\0')
    ph = 288
    body = tsp + ksp + spec + t1 + t2
    pkg = struct.pack('<HHII', 0x200, ph, ph + len(body), 0x7f) + name + struct.pack('<IIIII', ph, 1, ph + len(tsp), len(keys), 0) + body
    gsp = strpool(PATHS)
    return struct.pack('<HHII', 2, 12, 12 + len(gsp) + len(pkg), 1) + gsp + pkg

def axml(tree):
    res_names = sorted(A, key=lambda k: A[k])
    strings = list(res_names)
    def s(x):
        if x not in strings: strings.append(x)
        return strings.index(x)
    s('android'); s(ANDROID_NS)
    def collect(n):
        s(n[0])
        for ns, k, t, v in n[1]:
            s(k)
            if t == T_STR: s(v)
        for c in n[2]: collect(c)
    collect(tree)
    # string pool UTF-16
    data = b''; offs = []
    for x in strings:
        offs.append(len(data))
        e = x.encode('utf-16-le')
        data += struct.pack('<H', len(x)) + e + b'\0\0'
    while len(data) % 4: data += b'\0'
    hdr = 28; start = hdr + 4 * len(strings)
    sp = struct.pack('<HHIIIIII', 1, hdr, start + len(data), len(strings), 0, 0, start, 0) + b''.join(struct.pack('<I', o) for o in offs) + data
    rm = struct.pack('<HHI', 0x180, 8, 8 + 4 * len(res_names)) + b''.join(struct.pack('<I', A[k]) for k in res_names)
    NS, URI = s('android'), s(ANDROID_NS)
    body = struct.pack('<HHIIiII', 0x100, 16, 24, 1, -1, NS, URI)
    def elem(n):
        out = b''
        attrs = sorted(n[1], key=lambda a: A.get(a[1], 0) if a[0] else -1)
        ab = b''
        for ns, k, t, v in attrs:
            raw = s(v) if t == T_STR else 0xffffffff
            data = s(v) if t == T_STR else (0xffffffff if (t == T_BOOL and v) else v)
            ab += struct.pack('<iIIHBBI', URI if ns else -1, s(k), raw, 8, 0, t, data & 0xffffffff)
        out += struct.pack('<HHIIiiIHHHHHH', 0x102, 16, 36 + len(ab), 1, -1, -1, s(n[0]), 20, 20, len(attrs), 0, 0, 0) + ab
        for c in n[2]: out += elem(c)
        out += struct.pack('<HHIIiiI', 0x103, 16, 24, 1, -1, -1, s(n[0]))
        return out
    body += elem(tree)
    body += struct.pack('<HHIIiII', 0x101, 16, 24, 1, -1, NS, URI)
    assert len(strings) == len(set(strings))
    content = sp + rm + body
    return struct.pack('<HHI', 3, 8, 8 + len(content)) + content

def lp(b): return struct.pack('<I', len(b)) + b

def v2_sign(apk, key, cert_der):
    eocd = apk.rindex(b'PK\x05\x06')
    cd_off = struct.unpack('<I', apk[eocd + 16:eocd + 20])[0]
    cd_size = struct.unpack('<I', apk[eocd + 12:eocd + 16])[0]
    assert cd_off + cd_size == eocd
    entries, cd, eo = apk[:cd_off], apk[cd_off:eocd], bytearray(apk[eocd:])
    def chunks(b):
        return [b[i:i + 1048576] for i in range(0, len(b), 1048576)]
    cds = []
    for sec in (entries, cd, bytes(eo)):  # nel digest l'offset CD resta quello dell'inizio del blocco = cd_off
        for c in chunks(sec):
            cds.append(hashlib.sha256(b'\xa5' + struct.pack('<I', len(c)) + c).digest())
    top = hashlib.sha256(b'\x5a' + struct.pack('<I', len(cds)) + b''.join(cds)).digest()
    ALG = 0x0103
    digests = lp(struct.pack('<I', ALG) + lp(top))
    signed = lp(digests) + lp(lp(cert_der)) + lp(b'')
    sig = key.sign(signed, padding.PKCS1v15(), hashes.SHA256())
    pub = key.public_key().public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo)
    signer = lp(signed) + lp(lp(struct.pack('<I', ALG) + lp(sig))) + lp(pub)
    value = lp(lp(signer))
    pair = struct.pack('<Q', 4 + len(value)) + struct.pack('<I', 0x7109871a) + value
    size = len(pair) + 8 + 16
    block = struct.pack('<Q', size) + pair + struct.pack('<Q', size) + b'APK Sig Block 42'
    struct.pack_into('<I', eo, 16, cd_off + len(block))
    return entries + block + cd + bytes(eo)

def keypair(path):
    if os.path.exists(path):
        k = serialization.load_pem_private_key(open(path, 'rb').read(), None)
    else:
        k = rsa.generate_private_key(public_exponent=65537, key_size=2048)
        open(path, 'wb').write(k.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, 'TV Remote'), x509.NameAttribute(NameOID.ORGANIZATION_NAME, 'Piloda Group')])
    cert = (x509.CertificateBuilder().subject_name(name).issuer_name(name).public_key(k.public_key())
            .serial_number(1).not_valid_before(datetime.datetime(2026, 1, 1))
            .not_valid_after(datetime.datetime(2076, 1, 1)).sign(k, hashes.SHA256()))
    return k, cert.public_bytes(serialization.Encoding.DER)

if __name__ == '__main__':
    so, out, keyf = sys.argv[1:4]
    man = axml(tree)
    open(out + '.manifest.bin', 'wb').write(man)
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w') as z:
        def add(name, data, comp):
            zi = zipfile.ZipInfo(name, (2026, 11, 9, 0, 0, 0))
            zi.compress_type = comp
            z.writestr(zi, data)
        add('AndroidManifest.xml', man, zipfile.ZIP_DEFLATED)
        add('resources.arsc', arsc(), zipfile.ZIP_STORED)
        rd = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'res')
        for pth, f in zip(PATHS[:3], ['ic_launcher.png', 'ic_fg.png', 'ic_bg.png']):
            add(pth, open(os.path.join(rd, f), 'rb').read(), zipfile.ZIP_STORED)
        add(PATHS[3], axml(ICON_XML), zipfile.ZIP_DEFLATED)
        add('lib/arm64-v8a/libremote.so', open(so, 'rb').read(), zipfile.ZIP_DEFLATED)
    k, c = keypair(keyf)
    open(out, 'wb').write(v2_sign(buf.getvalue(), k, c))
    print('ok', out, os.path.getsize(out))
