"""RPC 129/52 integration with independent bits and synthetic loopback peers."""
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import threading
import time

from legacy_handshake_integration import free_port, open_socket, query, quiet, send, start, raw, append_frame
from legacy_auth_integration import ack, frame
from legacy_join_integration import count, emit
from legacy_init_integration import enter, preview, class_req, response, stop

ROOT = pathlib.Path(__file__).resolve().parents[1]
HOST = "NEXUS RC24 spawn"
VALID = (1, 15, (150.0, 250.0, 20.0), 90.0)
DENIED = (0, 0, (0.0, 0.0, 0.0), 0.0)
COMMON = (f"hostname={HOST}\nlegacy_handshake=true\nlegacy_auth=true\n"
          "legacy_join=true\nlegacy_init=true\nlegacy_spawn=true\ntimeout_seconds=10\n")

# Purpose-built fixtures verify that explicit gamemode spawns still override defaults.
PAWN = r"""
#include <engine>
#include <float>
forward OnPlayerRequestSpawn(playerid);
main(){}
public OnGameModeInit(){
    CreateVehicle(400, 1.0, 2.0, 3.0, 0.0, 1, 1);
    return 1;
}
public OnPlayerConnect(playerid){
    EngineSetSpawn(playerid, 15, 150.0, 250.0, 20.0, 90.0);
    SetPlayerPos(playerid, 1.0, 2.0, 3.0);
    return 1;
}
public OnPlayerRequestSpawn(playerid){
    new name[25];
    GetPlayerName(playerid, name, sizeof(name));
    EngineLog("PAWN_REQUEST_SPAWN");
    if(name[0]=='D') return 0;
    if(name[0]=='M'){
        EngineSetSpawn(playerid, 16, 151.0, 250.0, 20.0, 90.0);
        return 1;
    }
    return 1;
}
public OnPlayerSpawn(playerid){
    new Float:x, Float:y, Float:z;
    GetPlayerPos(playerid, x, y, z);
    if(x==150.0 && y==250.0 && z==20.0 && GetPlayerSkin(playerid)==15)
        EngineLog("PAWN_SPAWN_VALID");
    else EngineLog("PAWN_SPAWN_BAD");
    return 1;
}
public OnPlayerPosition(playerid, Float:x, Float:y, Float:z){
    new Float:px, Float:py, Float:pz;
    GetPlayerPos(playerid, px, py, pz);
    if(x==px && y==py && z==pz && y==250.0 && z==20.0 && (x==151.0 || x==152.0))
        EngineLog("PAWN_FOOT_VALID");
    else EngineLog("PAWN_FOOT_BAD");
    return 1;
}
"""
LUA = """
function OnGameModeInit()
    CreateVehicle(400, 1, 2, 3, 0, 1, 1)
end
function OnPlayerConnect(id, name)
    EngineSetSpawn(id,15,150,250,20,90)
    SetPlayerPos(id,1,2,3)
end
function OnPlayerRequestSpawn(id)
    EngineLog("LUA_REQUEST_SPAWN")
    local name = GetPlayerName(id)
    if name == "DeniedLua" then return false end
    if name == "ErrorLua" then return nil end
    return 1
end
function OnPlayerSpawn(id)
    local x,y,z=GetPlayerPos(id)
    if x==150 and y==250 and z==20 and GetPlayerSkin(id)==15 then
        EngineLog("LUA_SPAWN_VALID")
    else
        EngineLog("LUA_SPAWN_BAD")
    end
end
"""

def decision(wire, sequence, order, allowed):
    r = response(wire, sequence, order, 129)
    assert r.le(4) == int(allowed) and r.remaining() == 0

def legacy_empty(s, port, seq, rpcid, marker=0xf0, suffix=b""):
    # SA-MP-compatible 32-bit wire form: header (20, RPC id), compressed
    # zero bit count, and the extra compressed zero marker (0xf0).
    # Test independently from the generic compact32() fixture.
    send(s,frame(seq,bytes((20,rpcid,0xf0,marker))+suffix),port)
    assert s.recv(1232)==ack(seq)

def quit_peer(s, port, seq):
    send(s, frame(seq, b"\x20"), port)
    assert s.recv(1232) == ack(seq)

def server(cfg, script_config):
    port = free_port()
    cfg.write_text(f"port={port}\n" + COMMON + script_config)
    p = start(cfg)
    output = []
    reader = threading.Thread(target=lambda: output.extend(p.stdout), daemon=True)
    reader.start()
    return p, reader, output, port

def with_pawn(cfg, demo):
    p, reader, output, port = server(cfg, f"pawn_script={demo}\n")
    try:
        with open_socket(port) as a, open_socket(port) as b:
            enter(a,port,b"AllowedA",0,HOST);send(a,ack(2),port)
            # A valid but premature confirmation is never reused after authorization.
            legacy_empty(a,port,4,52);quiet(a)
            # Empty request without selected class must be explicitly denied.
            emit(a,port,5,b"",id=129);decision(a.recv(1232),3,1,False);send(a,ack(3),port)
            class_req(a,port,6,8);preview(a.recv(1232),4,2,DENIED);send(a,ack(4),port)
            emit(a,port,7,b"",id=129);decision(a.recv(1232),5,3,False);send(a,ack(5),port)
            class_req(a,port,8,0,width=4);preview(a.recv(1232),6,4,VALID)
            # The next valid request proves receipt of a sent preview without an ACK.
            legacy_empty(a,port,9,129)
            grant=a.recv(1232);decision(grant,7,5,True)
            # Duplicate request must not dispatch a second callback; exact retry.
            legacy_empty(a,port,9,129);assert a.recv(1232)==grant
            send(a,ack(7),port)
            legacy_empty(a,port,4,52);quiet(a)  # replay pre-authorization
            emit(a,port,10,b"\0",id=52);quiet(a) # malformed nonempty RPC (also 32 bits)
            legacy_empty(a,port,10,52,marker=0xf1);quiet(a) # nonzero marker rejected
            legacy_empty(a,port,10,52,suffix=b"\0");quiet(a) # extra data rejected
            legacy_empty(a,port,11,52);quiet(a)
            legacy_empty(a,port,11,52);quiet(a)
            emit(a,port,12,b"",id=52);quiet(a) # fresh sequence does not respawn
            class_req(a,port,13,0);quiet(a)
            count(port,1)
            a.send(b"ME1 HELLO Native");assert a.recv(1232)==b"ME1 ERR ALREADY_CONNECTED"
            quit_peer(a,port,14);count(port,0)
            # ID reuse and independent sequence state: script vetoes spawn.
            enter(b,port,b"DeniedB",0,HOST);send(b,ack(2),port)
            class_req(b,port,4,0);preview(b.recv(1232),3,1,VALID);send(b,ack(3),port)
            emit(b,port,5,b"\0",id=129);quiet(b)
            legacy_empty(b,port,5,129,marker=0);quiet(b)
            legacy_empty(b,port,5,129,marker=0xf1);quiet(b)
            legacy_empty(b,port,5,129,suffix=b"\0");quiet(b)
            legacy_empty(b,port,6,129);decision(b.recv(1232),4,2,False);send(b,ack(4),port)
            emit(b,port,7,b"",id=52);quiet(b);quit_peer(b,port,8);count(port,0)

        with open_socket(port) as c:
            enter(c,port,b"MutatesC",0,HOST);send(c,ack(2),port)
            class_req(c,port,4,0);preview(c.recv(1232),3,1,VALID);send(c,ack(3),port)
            # Callback rewrote spawn: cannot authorize the stale preview.
            emit(c,port,5,b"",id=129);decision(c.recv(1232),4,2,False);send(c,ack(4),port)
            emit(c,port,6,b"",id=129);decision(c.recv(1232),5,3,False);send(c,ack(5),port)
            quit_peer(c,port,7)
        with open_socket(port) as d:
            enter(d,port,b"AllowedD",0,HOST);send(d,ack(2),port)
            class_req(d,port,4,0);preview(d.recv(1232),3,1,VALID);send(d,ack(3),port)
            emit(d,port,5,b"",id=129);decision(d.recv(1232),4,2,True)
            # RPC 52 can imply the grant was received, only after it was sent.
            emit(d,port,6,b"",id=52);quiet(d)
            # A spawned player without valid activity still expires.
            time.sleep(10.3);count(port,0)
        assert query("127.0.0.1",port,"r")["legacy_spawn"]=="experimental-rpc129-52"
    finally:
        logs=stop(p,reader,output)
    assert logs.count("PAWN_REQUEST_SPAWN")==4,logs
    assert logs.count("PAWN_SPAWN_VALID")==2 and "PAWN_SPAWN_BAD" not in logs,logs
    assert logs.count("RPC 52 initial World spawn completed")==2,logs
    assert "Class preview progress inferred from spawn request" in logs,logs
    assert "Spawn decision progress inferred from RPC 52" in logs,logs
    assert "Post-join RPC 129; frame bits=32" in logs and "Post-join RPC 52; frame bits=32" in logs,logs
    assert "RPC 129 rejected: invalid empty RPC envelope" in logs and "RPC 52 rejected: invalid empty RPC envelope" in logs,logs
    print("PASS legacy Spawn: 24/32-bit empty RPC, nonzero/trailing rejection, class/gate, early/replayed RPC, retry/ACK, Pawn veto, stale class, generation and timeout")

def foot(s,port,seq,x=151.0,*,bad=None,y=250,z=20):
    # Independent raw incoming packet 207, public on-foot data layout.
    data=struct.pack("<B3H3f4f4B6f3H",207,0,0,0,x,y,z,
                     1,0,0,0,100,0,0,0,0,0,0,0,0,0,65535,0,0)
    assert len(data)==69
    if bad=="short": data=data[:-1]
    if bad=="extra": data+=b"\x00"
    if bad=="quat": data=data[:19]+struct.pack("<f",float("nan"))+data[23:]
    send(s,raw(append_frame("0",seq,data,reliability=7,channel=0,order=seq)),port)

def with_foot(cfg,demo):
    p,reader,output,port=server(cfg,f"pawn_script={demo}\n")
    try:
        with open_socket(port) as a:
            enter(a,port,b"FootActive",0,HOST);send(a,ack(2),port)
            foot(a,port,65535,999) # before spawn, must be ignored
            class_req(a,port,4,0);preview(a.recv(1232),3,1,VALID);send(a,ack(3),port)
            emit(a,port,5,b"",id=129);decision(a.recv(1232),4,2,True);send(a,ack(4),port)
            legacy_empty(a,port,6,52)
            foot(a,port,65535,151);quiet(a)
            time.sleep(5.2)
            foot(a,port,0,152);quiet(a) # wraparound accepted
            foot(a,port,1,152);quiet(a) # idle, no duplicate position callback
            foot(a,port,0,999);quiet(a) # stale
            foot(a,port,1,999);quiet(a) # duplicate
            foot(a,port,2,float("nan"));quiet(a)
            foot(a,port,2,999,bad="quat");quiet(a)
            foot(a,port,2,999,bad="short");quiet(a)
            foot(a,port,2,999,bad="extra");quiet(a)
            time.sleep(3.8);count(port,1) # >10 s after initial spawn
            foot(a,port,1,999);quiet(a) # replay can't extend lifetime
            foot(a,port,2,float("inf"));quiet(a)
            time.sleep(4.5);count(port,0) # expire from last valid packet
    finally:
        logs=stop(p,reader,output)
    assert logs.count("PAWN_FOOT_VALID")==2 and "PAWN_FOOT_BAD" not in logs,logs
    assert logs.count("Active on-foot session: packet 207 accepted")==1,logs
    print("PASS legacy on-foot: spawn gate, exact layout, World/Pawn position, idle liveness, wrap, malformed/replayed rejection, inactivity expiry")

def with_lua(cfg, lua, demo=None):
    port=free_port()
    library=os.environ.get("ENGINE_TEST_LUA_LIBRARY","")
    cfg.write_text(f"port={port}\n"+COMMON+f"lua_script={lua}\n"+
                   (f"lua_library={library}\n" if library else "")+
                   (f"dual_scripting=true\npawn_script={demo}\n" if demo else ""))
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
            print("SKIP optional Lua Spawn: Lua 5.4 library unavailable");return
        raise AssertionError(logs)
    output=[];reader=threading.Thread(target=lambda:output.extend(p.stdout),daemon=True);reader.start()
    names=[b"DeniedLua",b"ErrorLua",b"AllowedLua"] if not demo else [b"DeniedBoth",b"AllowedBoth"]
    try:
        for i,name in enumerate(names):
            with open_socket(port) as peer:
                enter(peer,port,name,0,HOST);send(peer,ack(2),port)
                class_req(peer,port,4,0);preview(peer.recv(1232),3,1,VALID);send(peer,ack(3),port)
                emit(peer,port,5,b"",id=129);allowed=name.startswith(b"Allowed")
                decision(peer.recv(1232),4,2,allowed);send(peer,ack(4),port)
                emit(peer,port,6,b"",id=52);quiet(peer)
                quit_peer(peer,port,7);count(port,0)
    finally:
        logs=stop(p,reader,output)
    assert logs.count("LUA_REQUEST_SPAWN")==len(names),logs
    assert logs.count("LUA_SPAWN_VALID")==1 and "LUA_SPAWN_BAD" not in logs,logs
    if demo:
        assert logs.count("PAWN_REQUEST_SPAWN")==len(names) and logs.count("PAWN_SPAWN_VALID")==1,logs
    print("PASS legacy Spawn: "+("dual Pawn/Lua vote and callbacks" if demo else "Lua veto/nil/allow and callback"))

def run():
    with tempfile.TemporaryDirectory() as temp:
        directory=pathlib.Path(temp)
        cfg=directory/"server.cfg";source=directory/"fixture.pwn";demo=directory/"fixture.amx"
        source.write_text(PAWN,encoding="ascii")
        subprocess.run([sys.argv[2],str(source),"-i"+str(ROOT/"sdk/pawn/include"),
                        "-i"+str(ROOT/"third_party/pawn/include"),"-p"+str(ROOT/"sdk/pawn/include/engine_prefix.inc"),
                        "-d1","-O2","-o"+str(demo)],capture_output=True,check=True,timeout=20)
        with_pawn(cfg,demo)
        with_foot(cfg,demo)
        cfg.write_text("legacy_spawn=true\n")
        result=subprocess.run([sys.argv[1],"--check-config","--config",str(cfg)],capture_output=True,text=True,timeout=5)
        assert result.returncode and "legacy_spawn requires legacy_init=true" in result.stdout+result.stderr
        if os.environ.get("NEXUS_TEST_PAWN_ONLY")=="1":
            print("SKIP optional Lua Spawn: Windows fixture is Pawn-only");return
        lua=directory/"fixture.lua";lua.write_text(LUA,encoding="ascii")
        with_lua(cfg,lua)
        with_lua(cfg,lua,demo)

if __name__=="__main__":
    run()
