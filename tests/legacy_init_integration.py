"""Independent loopback decoder for RPC 139 / 128; no graphical client."""
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import threading
import time

from legacy_handshake_integration import free_port, open_socket, query, quiet, send, start
from legacy_join_integration import accepted, arrival, emit, ident, count
from legacy_auth_integration import ack, frame

ROOT=pathlib.Path(__file__).resolve().parents[1]

class Reader:
    """Decode without importing the engine encoder; consume in wire order."""
    def __init__(self, data):
        self.bits=data if isinstance(data,str) else "".join(f"{v:08b}" for v in data)
        self.at=0
    def get(self,n):
        assert n>=0 and self.at+n<=len(self.bits),(n,self.at,len(self.bits))
        out=self.bits[self.at:self.at+n]
        self.at+=n
        return out
    def num(self,n):
        return int(self.get(n),2)
    def le(self,n):
        return int.from_bytes(self.bytes(n),"little")
    def bytes(self,n):
        return bytes(self.num(8) for _ in range(n))
    def compact(self,n):
        for size in range(n,1,-1):
            if self.num(1)==0:
                return self.le(size)
        return self.num(4 if self.num(1) else 8)
    def float(self):
        return struct.unpack("<f",self.bytes(4))[0]
    def remaining(self):
        return len(self.bits)-self.at
    def padding(self):
        assert self.remaining()<8 and not any(c=="1" for c in self.get(self.remaining()))

def response(wire,sequence,order,rpcid):
    r=Reader(wire)
    assert r.num(1)==0
    assert r.le(2)==sequence
    assert r.num(4)==9 and r.num(5)==2 and r.le(2)==order and r.num(1)==0
    length=r.compact(2)
    padding=(-r.at)%8
    if padding:assert r.num(padding)==0
    payload=Reader(r.get(length))
    r.padding()
    assert payload.num(8)==20 and payload.num(8)==rpcid
    bitcount=payload.compact(4)
    assert bitcount==payload.remaining()
    return Reader(payload.get(bitcount))

def init(wire,player,hostname):
    r=response(wire,2,0,139)
    assert r.num(4)==0 and r.float()==0
    assert r.num(1)==0 and r.float()==70
    assert r.num(3)==0
    assert r.le(4)==1 and r.le(2)==player
    assert r.num(1)==1 and r.le(4)==0
    assert r.le(1)==12 and r.le(1)==0 and abs(r.float()-0.008)<0.0000001
    assert r.num(1)==1 and r.le(4)==0 and r.num(1)==0
    assert [r.le(4) for _ in range(5)]==[33,33,33,1,0]
    name=r.bytes(r.le(1));assert name==hostname.encode()[:63]
    models=r.bytes(212);assert models==b"\x01"+b"\0"*211
    assert r.le(4)==0 and not r.remaining()

def preview(wire,sequence,order,expected):
    r=response(wire,sequence,order,128)
    selectable,skin,position,angle=expected
    assert r.le(1)==selectable and r.le(1)==255 and r.le(4)==skin and r.le(1)==0
    assert tuple(r.float() for _ in range(3))==position and r.float()==angle
    assert [r.le(4) for _ in range(6)]==[0]*6 and not r.remaining()

def enter(s,port,name,player,hostname):
    token=accepted(s,port)
    arrival(s,port)
    emit(s,port,3,ident(token,name))
    first=s.recv(1232)
    init(first,player,hostname)
    return first

def class_req(s,port,seq,index,width=2):
    emit(s,port,seq,index.to_bytes(width,"little"),id=128)

def stop(p,reader,output):
    p.terminate()
    p.wait(timeout=5)
    reader.join(timeout=5)
    assert not reader.is_alive()
    logs="".join(output)
    if sys.exc_info()[0] is not None:
        print(logs,file=sys.stderr)
    return logs

def run():
    with tempfile.TemporaryDirectory() as temp:
        directory=pathlib.Path(temp)
        cfg=directory/"server.cfg";demo=directory/"demo.amx"
        subprocess.run([sys.argv[2],str(ROOT/"gamemodes/demo.pwn"),
                        "-i"+str(ROOT/"sdk/pawn/include"),"-i"+str(ROOT/"third_party/pawn/include"),
                        "-p"+str(ROOT/"sdk/pawn/include/engine_prefix.inc"),"-d1","-O2","-o"+str(demo)],
                       check=True,capture_output=True,timeout=20)
        port=free_port()
        hostname="NEXUS RC20 "+("X"*70)
        common=f"hostname={hostname}\nlegacy_handshake=true\nlegacy_auth=true\nlegacy_join=true\nlegacy_init=true\n"
        cfg.write_text(f"port={port}\n"+common+f"pawn_script={demo}\n")
        p=start(cfg);output=[]
        reader=threading.Thread(target=lambda:output.extend(p.stdout),daemon=True);reader.start()
        valid=(1,188,struct.unpack("<3f",struct.pack("<3f",1263.2261,-1563.6696,13.6910)),90.0)
        denied=(0,0,(0.0,0.0,0.0),0.0)
        try:
            with open_socket(port) as a,open_socket(port) as b:
                # No class or initialization packet before actual admission.
                token=accepted(a,port);arrival(a,port)
                class_req(a,port,3,0);quiet(a);count(port,0)
                emit(a,port,4,ident(token,b"PreviewA"));first=a.recv(1232)
                init(first,0,hostname);count(port,1)
                # Exact retransmission when the client does not ACK.
                send(a,ack(3),port);assert a.recv(1232)==first
                # Valid class request is application progress even if the Init ACK was lost.
                class_req(a,port,5,0,width=4)
                selected=a.recv(1232);preview(selected,3,1,valid)
                # Repeat same reliable sequence without advancing sequence/index.
                class_req(a,port,5,0,width=4);assert a.recv(1232)==selected
                # A later request is deferred rather than replacing the outstanding frame.
                class_req(a,port,6,65536,width=4)
                send(a,ack(3),port);preview(a.recv(1232),4,2,denied)
                send(a,ack(4),port)
                class_req(a,port,6,65536,width=4);quiet(a)
                # Second endpoint has independent World ID, sequence, order and explicit ACK.
                enter(b,port,b"PreviewB",1,hostname);count(port,2)
                send(b,ack(2),port)
                emit(b,port,4,b"\0",id=128);quiet(b)
                class_req(b,port,5,0);preview(b.recv(1232),3,1,valid)
                send(b,ack(3),port)
                send(b,frame(6,b"\x20"),port);assert b.recv(1232)==ack(6);count(port,1)
                # No spawn RPC is admitted by RC20; only its transport ACK.
                emit(a,port,7,b"",id=129);quiet(a)
                send(a,frame(8,b"\x20"),port);assert a.recv(1232)==ack(8);count(port,0)
                # Init delivery failure releases the player without waiting for a client quit.
                with open_socket(port) as c:
                    initwire=enter(c,port,b"NoInitAck",0,hostname);count(port,1)
                    assert c.recv(1232)==initwire
                    time.sleep(7.6);count(port,0)
                assert query("127.0.0.1",port,"r")["legacy_init"]=="experimental-rpc139-class128"
        finally:
            logs=stop(p,reader,output)
        assert logs.count("RPC 139 InitGame queued")==3,logs
        assert "RPC 139 InitGame transport ACK confirmed" in logs and "progress inferred from class request" in logs,logs
        assert logs.count("RPC 128 class preview queued")==3,logs
        assert "requested index=65536" in logs and "RPC 128 rejected: invalid length" in logs,logs
        assert "provisional World player removed" in logs,logs
        assert "Jugador conectado:" in logs and "PreviewA" in logs,logs
        cfg.write_text("legacy_init=true\n")
        check=subprocess.run([sys.argv[1],"--check-config","--config",str(cfg)],capture_output=True,text=True,timeout=5)
        assert check.returncode!=0 and "legacy_init requires legacy_join=true" in check.stdout+check.stderr
        print("PASS legacy InitGame/Class: 16/32-bit indices without truncation, exact bits, ordered RPC, retries, implicit/explicit ACK, duplicate/deferred class, Pawn spawn preview, endpoints, failure cleanup")

        # Independent Lua runtime path, when available (Windows fixture intentionally Pawn-only).
        if os.environ.get("NEXUS_TEST_PAWN_ONLY")=="1":
            print("SKIP legacy Lua preview: optional Windows Lua DLL not bundled")
            return
        lua=ROOT/"gamemodes/demo.lua"
        library=os.environ.get("ENGINE_TEST_LUA_LIBRARY","")
        port=free_port()
        cfg.write_text(f"port={port}\n"+common+f"lua_script={lua}\n"
                       +(f"lua_library={library}\n" if library else ""))
        p=subprocess.Popen([sys.argv[1],"--config",str(cfg),"--duration","22"],
                           stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
        startup=[]
        for line in p.stdout:
            startup.append(line)
            if "[core] Ready." in line:break
        else:
            p.wait(timeout=5)
            logs="".join(startup)
            if not library and "Lua 5.4 runtime library not found" in logs:
                print("SKIP optional Lua preview: Lua 5.4 library unavailable")
                return
            raise AssertionError(logs)
        output=[]
        reader=threading.Thread(target=lambda:output.extend(p.stdout),daemon=True);reader.start()
        try:
            with open_socket(port) as a:
                enter(a,port,b"LuaPreview",0,hostname);send(a,ack(2),port)
                class_req(a,port,4,0);preview(a.recv(1232),3,1,valid)
                send(a,ack(3),port)
                send(a,frame(5,b"\x20"),port);assert a.recv(1232)==ack(5);count(port,0)
        finally:
            logs=stop(p,reader,output)
        assert "Conectado: LuaPreview" in logs,logs
        print("PASS legacy Lua preview: OnPlayerConnect spawn state exposed in RPC 128")

if __name__=="__main__":
    run()
