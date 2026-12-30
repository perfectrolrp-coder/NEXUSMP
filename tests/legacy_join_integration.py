"""Independent loopback RPC fixture; not the real game client."""
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading
import time
from legacy_handshake_integration import (
    append_frame, compact, free_port, open_socket, pad, query, quiet, raw, send, start, u16bits,
)
from legacy_auth_integration import ack, challenge, frame, opened, proof_packet, test_proof

ROOT=pathlib.Path(__file__).resolve().parents[1]

def compact32(n):
    return "11"+compact(n) if n<65536 else "0"+"".join(f"{b:08b}" for b in n.to_bytes(4,"little"))

def string8(data):
    return bytes([len(data)])+data

def ident(token,name=b"Legacy_Test",version=4057,serial=b"3E9",versionname=b"0.3.7-R2",extra=b""):
    return (version.to_bytes(4,"little")+b"\x01"+string8(name)+
            (token^version).to_bytes(4,"little")+string8(serial)+string8(versionname)+extra)

def rpc(seq,body,id=25,delta=0):
    # The body begins on a bit boundary, not necessarily a byte boundary.
    packet=f"00010100{id:08b}"+compact32(len(body)*8+delta)+"".join(f"{b:08b}" for b in body)
    header="0"+u16bits(seq)+"1000"+"0"+compact(len(packet))
    return raw(pad(header)+pad(packet))

def accepted(s,port):
    opened(s,port);nonce,_=challenge(s,port)
    send(s,ack(0),port)
    send(s,frame(1,proof_packet(test_proof(nonce))),port)
    assert s.recv(1232)==ack(1)
    data=s.recv(1232)[-13:]
    assert data[0]==0x22
    send(s,ack(1),port)
    return int.from_bytes(data[9:13],"little")

def arrival(s,port,seq=2):
    send(s,frame(seq,b"\x1e"+socket.inet_aton("127.0.0.1")+port.to_bytes(2,"little")),port)
    assert s.recv(1232)==ack(seq)

def emit(s,port,seq,body,**kwargs):
    send(s,rpc(seq,body,**kwargs),port)
    assert s.recv(1232)==ack(seq)

def count(port,n):
    assert query("127.0.0.1",port,"i")["players"]==n

if __name__=="__main__":
    with tempfile.TemporaryDirectory() as temp:
        directory=pathlib.Path(temp)
        cfg=directory/"server.cfg"
        demo=directory/"demo.amx"
        subprocess.run([sys.argv[2],str(ROOT/"gamemodes/demo.pwn"),
                        "-i"+str(ROOT/"sdk/pawn/include"),"-i"+str(ROOT/"third_party/pawn/include"),
                        "-p"+str(ROOT/"sdk/pawn/include/engine_prefix.inc"),"-d1","-O2","-o"+str(demo)],
                       check=True,capture_output=True,timeout=20)
        port=free_port()
        cfg.write_text(f"port={port}\nlegacy_handshake=true\nlegacy_auth=true\nlegacy_join=true\n"
                       f"legacy_player_queries=true\nmax_players=2\npawn_script={demo}\n")
        p=start(cfg)
        # Keep draining the server even after its ready line. A small Windows
        # stdout pipe fills during multiple handshakes and can block socket writes.
        output=[]
        reader=threading.Thread(target=lambda: output.extend(p.stdout),daemon=True)
        reader.start()
        try:
            with open_socket(port) as a,open_socket(port) as b,open_socket(port) as c:
                # No access before cookie, proof or acceptance.
                send(a,rpc(3,ident(42)),port);quiet(a);count(port,0)
                token=accepted(a,port)
                # Reordered or forged RPC is not enough without valid proof + arrival.
                emit(a,port,3,ident(token^1));count(port,0)
                emit(a,port,4,ident(token,version=4062));count(port,0)
                emit(a,port,5,ident(token,serial=b"SECRET_NOT_HEX"));count(port,0)
                emit(a,port,6,ident(token,name=b"Bad Name"));count(port,0)
                emit(a,port,7,ident(token),delta=8);count(port,0)
                emit(a,port,8,ident(token,extra=b"xx"));count(port,0)
                emit(a,port,9,ident(token),id=26);count(port,0)
                emit(a,port,10,ident(token)[:-1]);count(port,0)
                emit(a,port,11,ident(token,extra=b"\x00"*4));count(port,0)
                arrival(a,port);count(port,1) # valid join delivered before arrival
                emit(a,port,12,ident(token));count(port,1) # repeated RPC idempotent
                # Cross-protocol access must not be possible with the legacy join token.
                a.send(f"ME1 PING {token}".encode());assert a.recv(1232)==b"ME1 ERR SESSION"
                a.send(b"ME1 HELLO NativeTest");assert a.recv(1232)==b"ME1 ERR ALREADY_CONNECTED"
                other=accepted(b,port);arrival(b,port)
                emit(b,port,3,ident(token,b"Other_Test"));count(port,1)
                emit(b,port,4,ident(other,b"legacy_test"));count(port,1) # duplicate case-insensitive
                # A native peer and a legacy peer can coexist, respecting capacity.
                c.send(b"ME1 HELLO NativeTest");native=c.recv(1232).split()[2]
                c.send(b"ME1 JOIN "+native);assert c.recv(1232).startswith(b"ME1 WELCOME");count(port,2)
                with open_socket(port) as d:
                    t=accepted(d,port);arrival(d,port);emit(d,port,3,ident(t,b"Too_Many"));count(port,2)
                send(a,frame(13,b"\x20"),port);assert a.recv(1232)==ack(13);count(port,1)
                # The old state cannot recreate a player after disconnect.
                emit(a,port,14,ident(token));count(port,1)
                with open_socket(port) as e:
                    t=accepted(e,port);arrival(e,port);emit(e,port,3,ident(t,b"Expires"));count(port,2)
                    time.sleep(10.3);count(port,1)
                assert query("127.0.0.1",port,"r")["legacy_join"]=="experimental-rpc25"
        finally:
            p.terminate()
            p.wait(timeout=5)
            reader.join(timeout=5)
            assert not reader.is_alive()
            logs="".join(output)
            if sys.exc_info()[0] is not None:
                print(logs,file=sys.stderr)
        assert logs.count("RPC 25 validated; World player created")==2,logs
        assert logs.count("Application join refused")==2,logs
        assert "Jugador conectado:" in logs and "Legacy_Test" in logs and "Expires" in logs,logs
        assert "Jugador desconectado por timeout" in logs,logs
        assert "SECRET_NOT_HEX" not in logs,logs
        for contents,error in (
            ("legacy_join=true\n","legacy_join requires legacy_auth=true"),
            ("legacy_handshake=true\nlegacy_auth=true\nlegacy_join=true\nstorage_path=demo.sqlite\n","legacy_join is experimental"),
        ):
            cfg.write_text(contents)
            check=subprocess.run([sys.argv[1],"--check-config","--config",str(cfg)],capture_output=True,text=True,timeout=5)
            assert check.returncode!=0 and error in check.stdout+check.stderr
    print("PASS legacy RPC 25: proof/token, malformed lengths, version/nickname/serial, arrival ordering, duplicate/capacity/native isolation, Pawn connect and timeout")
