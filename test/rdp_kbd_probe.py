"""Send RDP X.224 + TLS + MCS Connect-Initial with a given keyboard layout,
so xrdp logs which XKB layout/options it would apply. No login is attempted."""
import socket, ssl, struct, sys, time

host, layout, kbtype, subtype = sys.argv[1], int(sys.argv[2], 16), int(sys.argv[3]), int(sys.argv[4])

def tpkt(payload):
    return struct.pack('>BBH', 3, 0, 4 + len(payload)) + payload

def ber_len(n):
    if n < 0x80: return bytes([n])
    if n < 0x100: return bytes([0x81, n])
    return bytes([0x82]) + struct.pack('>H', n)

def ber_int(v):
    b = v.to_bytes(2, 'big') if v > 0xff else bytes([v])
    return b'\x02' + ber_len(len(b)) + b

def domain_params(a):
    body = b''.join(ber_int(x) for x in a)
    return b'\x30' + ber_len(len(body)) + body

# TS_UD_CS_CORE
name = 'KBDPROBE'.encode('utf-16le').ljust(32, b'\0')
core = struct.pack('<IHHHHII', 0x00080004, 1024, 768, 0xCA01, 0xAA03, layout, 2600) + name
core += struct.pack('<III', kbtype, subtype, 12) + b'\0' * 64
core += struct.pack('<HHIHHH', 0xCA01, 1, 0, 24, 0x0007, 0x0001) + b'\0' * 64
core += struct.pack('<BBI', 0, 0, 1)
core = struct.pack('<HH', 0xC001, 4 + len(core)) + core
sec = struct.pack('<HHII', 0xC002, 12, 0, 0)
net = struct.pack('<HHI', 0xC003, 8, 0)
ud = core + sec + net
gcc = bytes.fromhex('000500147c0001') + struct.pack('>H', 0x8000 | (len(ud) + 14)) \
    + bytes.fromhex('000800100001c00044756361') + struct.pack('>H', 0x8000 | len(ud)) + ud

body = b'\x04\x01\x01' + b'\x04\x01\x01' + b'\x01\x01\xff'
body += domain_params([34, 2, 0, 1, 0, 1, 0xffff, 2])
body += domain_params([1, 1, 1, 1, 0, 1, 0x420, 2])
body += domain_params([0xffff, 0xfc17, 0xffff, 1, 0, 1, 0xffff, 2])
body += b'\x04' + ber_len(len(gcc)) + gcc
mcs = b'\x7f\x65' + ber_len(len(body)) + body
x224_data = b'\x02\xf0\x80'

s = socket.create_connection((host, 3389), timeout=10)
neg = struct.pack('<BBHI', 1, 0, 8, 1)  # RDP_NEG_REQ, PROTOCOL_SSL
s.sendall(tpkt(bytes([6 + len(neg), 0xe0, 0, 0, 0, 0, 0]) + neg))
cc = s.recv(1024)
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT); ctx.check_hostname = False; ctx.verify_mode = ssl.CERT_NONE
t = ctx.wrap_socket(s)
t.sendall(tpkt(x224_data + mcs))
r = t.recv(4096)  # MCS Connect-Response
t.sendall(tpkt(x224_data + bytes.fromhex('0401000100')))  # Erect Domain Request
t.sendall(tpkt(x224_data + b'\x28'))                     # Attach User Request
r = t.recv(4096)                                           # Attach User Confirm
uid = struct.unpack('>H', r[-2:])[0]
for ch in (1001 + uid, 1003):                              # Channel Join Requests
    t.sendall(tpkt(x224_data + b'\x38' + struct.pack('>HH', uid, ch)))
    t.recv(4096)
print('MCS sequence done, user id', uid)
time.sleep(0.5); t.close()
