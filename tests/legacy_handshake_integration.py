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
            send(a, b"\x80\x01\x02\x03", port); quiet(a)
            assert query("127.0.0.1",port,"i")["players"]==0
            rules=query("127.0.0.1",port,"r")
            assert rules["legacy_gameplay"]=="unsupported"
            assert rules["legacy_handshake"]=="experimental"
            assert query("127.0.0.1",port,"r")["engine_version"]=="1.0.0-rc16"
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
    port=free_port()
    cfg.write_text(f"port={port}\nlegacy_handshake=false\n")
    p=start(cfg)
    try:
        with open_socket(port) as a:
            send(a,initial,port); quiet(a)
            assert query("127.0.0.1",port,"r")["legacy_handshake"]=="disabled"
    finally:
        p.terminate(); p.communicate(timeout=5)
    cfg.write_text("bind=0.0.0.0\nallow_remote_development=true\nlegacy_handshake=true\n")
    check=subprocess.run([sys.argv[1],"--check-config","--config",str(cfg)],
                         capture_output=True,text=True,timeout=5)
    assert check.returncode!=0 and "legacy_handshake requires bind=127.0.0.1" in check.stdout+check.stderr
print("PASS legacy opening: checksum, cookie, endpoint, retry, expiry, isolation, native/query coexistence and loopback restriction")
