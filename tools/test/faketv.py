# TV simulata per i test su PC: risponde alla sonda UDP e registra i pacchetti TCP ricevuti,
# controllando intestazione, lunghezza e checksum. Uso: python3 faketv.py log.txt secondi
# e in parallelo: gcc -o host ../../src/host.c -lpthread && ./host n
import socket, struct, threading, sys, time
log = open(sys.argv[1], 'w', buffering=1)
def udp():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(('0.0.0.0', 12426))
    while True:
        d, a = s.recvfrom(100)
        log.write('UDP probe %s from %s\n' % (d.hex(), a))
        if d == bytes([0xA5, 0xA5, 8, 0]) + b'AIIP':
            r = bytes([0xA5, 0xA5, 12, 0]) + socket.inet_aton(a[0]) + struct.pack('<HH', 7, 0x104)
            s.sendto(r, (a[0], 9988))
def handle(c, a):
    buf = b''
    while True:
        d = c.recv(4096)
        if not d: log.write('closed\n'); return
        buf += d
        while len(buf) >= 7:
            assert buf[:3] == b'\xa5\xa5\xa5', buf[:8].hex()
            tot = struct.unpack('<I', buf[3:7])[0]
            if len(buf) < tot: break
            p, buf = buf[:tot], buf[tot:]
            ok = (sum(p[:tot-1]) & 255) == p[tot-1]
            pl = p[0x32:tot-1]
            assert p[7:0x32] == bytes(0x32-7)
            if pl[:5] == bytes([7, 9, 1, 2, 5]):
                log.write('KEY %d val %d csum %s len %d\n' % (struct.unpack('<i', pl[5:9])[0], struct.unpack('<i', pl[10:14])[0], ok, tot))
            else:
                log.write('PKT %s csum %s len %d\n' % (pl, ok, tot))
def tcp():
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(('0.0.0.0', 8801)); s.listen(5)
    while True:
        c, a = s.accept(); log.write('TCP from %s\n' % (a,))
        threading.Thread(target=handle, args=(c, a), daemon=True).start()
threading.Thread(target=udp, daemon=True).start()
threading.Thread(target=tcp, daemon=True).start()
time.sleep(float(sys.argv[2]))
