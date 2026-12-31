"""Loopback wire-level test; does not emulate a complete game client."""
import pathlib
import socket
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]/"tools"))
from legacy_browser import query

# Independent inverse wire alphabet (client direction).
ENC = bytes.fromhex(
    "2769fd87607d8302f23f7199a37c1b9d76302325c5829beb1efa464f98c93788"
    "18a268d6d722d1747a792ed26d480fb16297bc8b597f29b6b961bec8c1c640ef"
    "116aa5c73af44c136c2b1c54565553a8dc9c9a16ddb0f52dffde8a90fc95ec31"
    "85c20106db28d8eaa0da100ef02a6b21f186fb65e16ff6263339aebfd4e4e944"
    "753d63bdc07b9ea65c1fb2a4c48db3fe8f198c4d5e34ccf9b5f3f8a150049373"
    "e0bacb45351a49476e2f5112e24a72056670b8cd00e5bb2458eeb4808136a967"
    "5a4be8cacf9fe3acaa145b5f0a3b779209154e94ad176452d338430d0c073c1d"
    "afede708b703e68eab91893e2c9642d978dfd0575d84417ecef732c3d5200ba7"
)

def encode(body, port):
    checksum = 0
    wire = bytearray()
    for i, value in enumerate(body):
        checksum ^= value & 0xaa
        masked = ENC[value] ^ (((port & 255) ^ 0xcc) if i % 2 else 0)
        wire.append(masked)
    return bytes([checksum]) + wire

# Client fixture construction is independent of the C++ parser.
def u16bits(n):
    return "".join(f"{b:08b}" for b in n.to_bytes(2,"little"))

def compact(n):
    if n < 16:
        return "11" + f"{n:04b}"
    if n < 256:
        return "10" + f"{n:08b}"
    return "0" + u16bits(n)

def pad(bits):
    return bits + "0"*((-len(bits))%8)

def raw(bits):
    bits=pad(bits)
    return bytes(int(bits[i:i+8],2) for i in range(0,len(bits),8))

def ranges(items):
    bits="1"+compact(len(items))
    for first,last in items:
        bits+=("1" if first==last else "0")+u16bits(first)
        if first!=last:
            bits+=u16bits(last)
    return bits

def append_frame(bits,seq,data,reliability=8,channel=0,order=0):
    bits+=u16bits(seq)+f"{reliability:04b}"
    if reliability in (7,9,10):
        bits+=f"{channel:05b}"+u16bits(order)
    bits+="0"+compact(len(data)*8)
    return pad(bits)+"".join(f"{b:08b}" for b in data)

# Fixed first connection request and expected ACK wire vectors (no cipher).
REQUEST=bytes.fromhex("000043800b")
assert raw(append_frame("0",0,b"\x0b"))==REQUEST
ACK_ZERO=bytes.fromhex("e30000")
assert raw(ranges([(0,0)]))==ACK_ZERO

def open_socket(port):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(1)
    s.connect(("127.0.0.1", port))
    return s

def send(s, body, port):
    s.send(encode(body, port))

def quiet(s):
    s.settimeout(0.25)
    try:
        data = s.recv(1232)
    except socket.timeout:
        pass
    else:
        raise AssertionError("Unexpected server reply: "+data.hex())
    finally:
        s.settimeout(1)

def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]

def start(cfg):
    p = subprocess.Popen([sys.argv[1], "--config", str(cfg), "--duration", "22"],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    for line in p.stdout:
        if "[core] Ready." in line:
            return p
    p.wait(timeout=5)
    raise AssertionError("Server never became ready")

if __name__=="__main__":
    # Known fixed encoding from the wire alphabet; include a non-default port test below.
    assert encode(bytes.fromhex("186969"),7777).hex() == "081e77da"
    with tempfile.TemporaryDirectory() as tmp:
        cfg = pathlib.Path(tmp)/"server.cfg"
        port = free_port()
        cfg.write_text(f"port={port}\nlegacy_handshake=true\nlegacy_player_queries=true\n")
        p = start(cfg)
        try:
            with open_socket(port) as a, open_socket(port) as b:
                initial = bytes.fromhex("186969")
                damaged = bytearray(encode(initial,port)); damaged[0] ^= 1
                a.send(damaged); quiet(a)
                send(a, b"\x18\x69", port); quiet(a)
                # A valid-looking reliable frame before cookie verification is silent.
                send(a, REQUEST,port); quiet(a)
                send(a, initial, port)
                challenge = a.recv(1232)
                assert len(challenge)==3 and challenge[0]==0x1a
                cookie = int.from_bytes(challenge[1:], "little")
                assert cookie not in (0,0x6969)
                send(a, initial, port); assert a.recv(1232)==challenge
                response = b"\x18"+(cookie^0x6969).to_bytes(2,"little")
                # Challenge cannot be replayed from a different UDP endpoint.
                send(b, response, port); quiet(b)
                wrong = ((cookie^0x6969)+1)&0xffff
                while wrong in (0,0x6969,cookie^0x6969):
                    wrong = (wrong+1)&0xffff
                send(a, b"\x18"+wrong.to_bytes(2,"little"), port); quiet(a)
                send(a, response, port); assert a.recv(1232)==b"\x19\x00"
                send(a, response, port); assert a.recv(1232)==b"\x19\x00"
                # Plain server-direction ACK matches wire-level vector exactly.
                send(a,REQUEST,port); assert a.recv(1232)==ACK_ZERO
                send(a,REQUEST,port); assert a.recv(1232)==ACK_ZERO  # repeat ACK
                send(b,REQUEST,port); quiet(b)  # no verified endpoint
                ordered=raw(append_frame("0",0x1234,b"\x0b\x00\x00",9,3,17))
                send(a,ordered,port); assert a.recv(1232)==bytes.fromhex("e33412")
                # Mixed ACK list + multiple frames, repeated sequence, one unreliable.
                mixed=append_frame(ranges([(1,3),(7,7)]),13,b"\x01")
                mixed=append_frame(mixed,13,b"\x01")
                mixed=append_frame(mixed,14,b"\x02",6)
                mixed=append_frame(mixed,15,b"\x03")
                send(a,raw(mixed),port)
                assert a.recv(1232)==raw(ranges([(13,13),(15,15)]))
                send(a,raw(ranges([(1,3)])),port); quiet(a) # ACK-only: no ACK loop
                send(a,raw(append_frame("0",9,b"\x01",6)),port); quiet(a)
                send(a,raw(append_frame("0",9,b"\x01",7,2,5)),port); quiet(a)
                send(a,REQUEST[:-1],port); quiet(a)
                send(a,REQUEST+b"\x00",port); quiet(a)  # malformed tail, no partial ACK
                send(a,raw("0"+u16bits(1)+"1000"+"1"+compact(8)),port); quiet(a)
                send(a,raw("0"+u16bits(1)+"1011"+"0"+compact(8)+"00000000"),port); quiet(a)
                send(a,raw(ranges([(0,2048)])),port); quiet(a)
                send(a,raw(ranges([(9,7)])),port); quiet(a)
                send(a,raw("1"+compact(33)),port); quiet(a)
                assert query("127.0.0.1",port,"i")["players"]==0
                rules=query("127.0.0.1",port,"r")
                assert rules["legacy_gameplay"]=="unsupported"
                assert rules["legacy_handshake"]=="experimental"
                assert rules["legacy_transport"]=="experimental-ack"
                assert query("127.0.0.1",port,"r")["engine_version"]=="1.0.0-rc24"
                with open_socket(port) as n:
                    n.send(b"ME1 HELLO NativeTest")
                    token=n.recv(1232).split()[2]
                    n.send(b"ME1 JOIN "+token)
                    assert n.recv(1232).startswith(b"ME1 WELCOME")
                assert query("127.0.0.1",port,"i")["players"]==1
                # A second ordinary initial request dialect is accepted.
                send(b,b"\x18\0\0",port)
                second=b.recv(1232)
                assert len(second)==3 and second[0]==0x1a and second!=challenge
                time.sleep(10.2)
                send(a,response,port); quiet(a)
        finally:
            p.terminate()
            logs,_=p.communicate(timeout=5)
        assert "Opening cookie issued." in logs, logs
        assert "Opening cookie verified;" in logs, logs
        assert "Post-open datagram observed" in logs, logs
        assert "Transport decoded:" in logs, logs
        assert "Client connection request identified;" in logs, logs
        assert "Reliable transport ACK prepared;" in logs, logs
        assert "Unsupported or malformed transport frame" in logs, logs
        port=free_port()
        cfg.write_text(f"port={port}\nlegacy_handshake=false\n")
        p=start(cfg)
        try:
            with open_socket(port) as a:
                send(a,initial,port); quiet(a)
                assert query("127.0.0.1",port,"r")["legacy_handshake"]=="disabled"
                assert query("127.0.0.1",port,"r")["legacy_transport"]=="disabled"
        finally:
            p.terminate(); p.communicate(timeout=5)
        cfg.write_text("bind=0.0.0.0\nallow_remote_development=true\nlegacy_handshake=true\n")
        check=subprocess.run([sys.argv[1],"--check-config","--config",str(cfg)],
                             capture_output=True,text=True,timeout=5)
        assert check.returncode!=0 and "legacy_handshake requires bind=127.0.0.1" in check.stdout+check.stderr
    print("PASS legacy opening and ACK: verified endpoint, sequence, ordered/mixed frames, duplicates, malformed/fragmented/ACK-only silence, expiry, isolation, native/query coexistence")
