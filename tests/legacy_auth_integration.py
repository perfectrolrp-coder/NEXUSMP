"""Local wire fixture for legacy compatibility proof and outbound reliability.
Uses a synthetic peer; never contacts any third-party server.
"""
import hashlib
import pathlib
import socket
import subprocess
import sys
import tempfile
from legacy_handshake_integration import (
    ACK_ZERO,REQUEST,append_frame,encode,free_port,open_socket,quiet,query,ranges,raw,send,start,
)

# Independent server-side compatibility proof fixture, derived from public
# wire vectors. SHA1 implementation is Python's standard library.
MASK=bytes.fromhex("73a9b8b5c18c1c1c1c1cdadbdc07c8a89801800c")
def test_proof(challenge):
    h=hashlib.sha1(challenge).digest()
    little=b"".join(h[i:i+4][::-1] for i in range(0,20,4))
    return bytes(a^b for a,b in zip(little,MASK)).hex().upper().encode()

def frame(seq,body):
    return raw(append_frame("0",seq,body))
def ack(seq):
    return raw(ranges([(seq,seq)]))
def opened(s,port):
    send(s,b"\x18\x69\x69",port)
    cookie=s.recv(1232)
    assert len(cookie)==3 and cookie[0]==0x1a
    send(s,b"\x18"+(int.from_bytes(cookie[1:],"little")^0x6969).to_bytes(2,"little"),port)
    assert s.recv(1232)==b"\x19\0"
def challenge(s,port):
    send(s,REQUEST,port)
    assert s.recv(1232)==ACK_ZERO
    wire=s.recv(1232)
    data=wire[-19:]
    assert data[:2]==b"\x0c\x11" and data[-1:]==b"\0"
    nonce=data[2:-1]
    assert len(nonce)==16 and all(x in b"0123456789ABCDEF" for x in nonce)
    assert wire==frame(0,data)
    return nonce,wire
def proof_packet(response):
    assert len(response)==40
    return b"\x0c\x28"+response
def no_more(s,seconds=1.2):
    s.settimeout(seconds)
    try:
        actual=s.recv(1232)
    except socket.timeout:
        pass
    else:
        raise AssertionError("unexpected retransmission: "+actual.hex())
    finally:
        s.settimeout(1)

if __name__=="__main__":
    assert test_proof(b"6C407EC29DE59E2")==b"D9412F235647BAA582089C6F66817F8B8811C057"
    with tempfile.TemporaryDirectory() as tmp:
        cfg=pathlib.Path(tmp)/"server.cfg"
        port=free_port()
        cfg.write_text(f"port={port}\nlegacy_handshake=true\nlegacy_auth=true\n")
        p=start(cfg)
        try:
            with open_socket(port) as a,open_socket(port) as b:
                # Pre-cookie proof cannot initiate a session.
                send(a,frame(1,proof_packet(b"0"*40)),port);quiet(a)
                opened(a,port)
                nonce,wire=challenge(a,port)
                # An incorrect ACK must not clear the queue.
                send(a,ack(1),port)
                assert a.recv(1232)==wire
                send(a,ack(0),port)
                no_more(a)
                # Another verified endpoint gets an independent challenge.
                opened(b,port)
                other,_=challenge(b,port)
                assert other!=nonce
                send(b,ack(0),port)
                send(b,frame(1,proof_packet(test_proof(nonce))),port)
                assert b.recv(1232)==ack(1)
                quiet(b) # cross-endpoint replay rejected
                send(a,frame(1,proof_packet(test_proof(nonce))),port)
                assert a.recv(1232)==ack(1)
                accepted=a.recv(1232)
                body=accepted[-13:]
                assert body[0]==0x22 and body[1:5]==socket.inet_aton("127.0.0.1")
                assert int.from_bytes(body[5:7],"little")==a.getsockname()[1]
                assert int.from_bytes(body[7:9],"little")<128
                assert int.from_bytes(body[9:13],"little")!=0
                assert accepted==frame(1,body)
                assert a.recv(1232)==accepted # first acceptance retransmission
                send(a,ack(1),port)
                no_more(a)
                # Duplicate proof receives only its transport ACK, no second acceptance.
                send(a,frame(1,proof_packet(test_proof(nonce))),port)
                assert a.recv(1232)==ack(1)
                quiet(a)
                send(a,frame(2,b"\x1e"+socket.inet_aton("127.0.0.1")+a.getsockname()[1].to_bytes(2,"little")),port)
                assert a.recv(1232)==ack(2)
                assert query("127.0.0.1",port,"i")["players"]==0
                r=query("127.0.0.1",port,"r")
                assert r["legacy_auth"]=="experimental-proof" and r["legacy_gameplay"]=="unsupported"
        finally:
            p.terminate();logs,_=p.communicate(timeout=5)
        for message in ("Compatibility challenge queued","Client ACK confirmed server sequence=0",
                        "Compatibility proof rejected","Compatibility proof verified",
                        "Client ACK confirmed server sequence=1","Client reported transport arrival",
                        "Reliable outbound frame retransmitted"):
            assert message in logs,logs
        assert logs.count("Compatibility proof verified")==1,logs
        cfg.write_text("legacy_auth=true\n")
        check=subprocess.run([sys.argv[1],"--check-config","--config",str(cfg)],capture_output=True,text=True,timeout=5)
        assert check.returncode!=0 and "legacy_auth requires legacy_handshake=true" in check.stdout+check.stderr
    print("PASS legacy proof: fresh challenge, reliable send/retry/ACK, wrong endpoint replay rejected, transport acceptance, no World player")
