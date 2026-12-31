"""Independent UDP chat / command / message fixture, not a graphical client."""
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import threading
import time

from legacy_handshake_integration import free_port, open_socket, quiet, send, start
from legacy_auth_integration import ack, frame
from legacy_join_integration import count, emit
from legacy_init_integration import enter, preview, class_req, response, stop
from legacy_spawn_integration import decision, foot

ROOT=pathlib.Path(__file__).resolve().parents[1]
HOST="NEXUS RC25 chat"
VALID=(1,188,struct.unpack("<3f",struct.pack("<3f",1263.2261,-1563.6696,13.6910)),90.0)
WHITE=0xffffffff
GREEN=0x11aa22ff
BLUE=0x3344ffff
PAWN=r'''
#include <engine_compat>
main(){}
public OnGameModeInit(){
    CreateVehicle(400, 1.0, 2.0, 3.0, 0.0, 1, 1);
    return 1;
}
public OnPlayerConnect(playerid){
    EngineMessage(playerid,"Welcome");
    return 1;
}
public OnPlayerSpawn(playerid){
    SendClientMessage(playerid,0x11aa22ff,"Spawned");
    return 1;
}
public OnPlayerText(playerid, const text[]){
    EngineLog("CHAT_CALLBACK");
    if(text[0]=='!'){
        SendClientMessage(playerid,0x3344ffff,"Private");
        return 0;
    }
    return 1;
}
public OnPlayerCommandText(playerid, const cmdtext[]){
    EngineLog("COMMAND_CALLBACK");
    if(!strcmp(cmdtext,"/help")){
        SendClientMessage(playerid,0x11aa22ff,"Help");
        return 1;
    }
    if(!strcmp(cmdtext,"/long")){
        SendClientMessage(playerid,0x11aa22ff,"LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL");
        return 1;
    }
    if(!strcmp(cmdtext,"/all")){
        SendClientMessageToAll(0x3344ffff,"Everyone");
        return 1;
    }
    return 0;
}
'''
LUA='''
function OnGameModeInit() CreateVehicle(400,1,2,3,0,1,1) end
function OnPlayerConnect(id,name) EngineMessage(id,"Welcome") end
function OnPlayerSpawn(id) SendClientMessage(id,0x11aa22ff,"Spawned") end
function OnPlayerText(id,text)
    EngineLog("CHAT_CALLBACK")
    if text:sub(1,1)=="!" then
        SendClientMessage(id,0x3344ffff,"Private")
        return false
    end
    -- Missing return is allowed for existing Lua notifications.
end
function OnPlayerCommandText(id,cmd)
    EngineLog("COMMAND_CALLBACK")
    if cmd=="/help" then SendClientMessage(id,0x11aa22ff,"Help");return end
    if cmd=="/long" then SendClientMessage(id,0x11aa22ff,string.rep("L",160));return true end
    if cmd=="/all" then SendClientMessageToAll(0x3344ffff,"Everyone");return 1 end
    return false
end
'''

class Peer:
    def __init__(self,s,port,name,id):
        self.s=s;self.port=port;self.name=name;self.out=5;self.seq=7
        enter(s,port,name,id,HOST);send(s,ack(2),port)
        # An admitted but unspawned client cannot chat or receive script messages.
        emit(s,port,19,b"\x01X",id=101);quiet(s)
        class_req(s,port,4,0);preview(s.recv(1232),3,1,VALID);send(s,ack(3),port)
        emit(s,port,5,b"",id=129);decision(s.recv(1232),4,2,True);send(s,ack(4),port)
        emit(s,port,6,b"",id=52)
        self.message(b"Welcome")
        self.message(b"Spawned",GREEN)
    def message(self,expected,color=WHITE,retry=False):
        wire=self.s.recv(1232)
        r=response(wire,self.out,self.out-2,93)
        assert r.le(4)==color
        assert r.bytes(r.le(4))==expected and not r.remaining()
        if retry:assert self.s.recv(1232)==wire
        send(self.s,ack(self.out),self.port);self.out+=1
    def text(self,text,command=False,seq=None,body=None,delta=0):
        if seq is None:seq=self.seq;self.seq=(self.seq+1)%65536
        if body is None:body=len(text).to_bytes(4 if command else 1,"little")+text
        emit(self.s,self.port,seq,body,id=50 if command else 101,delta=delta)
        return seq

def run_case(cfg,script,is_lua=False):
    port=free_port()
    library=os.environ.get("ENGINE_TEST_LUA_LIBRARY","")
    cfg.write_text(f"port={port}\nhostname={HOST}\nlegacy_handshake=true\nlegacy_auth=true\n"
                   f"legacy_join=true\nlegacy_init=true\nlegacy_spawn=true\ntimeout_seconds=30\n"
                   + (f"lua_script={script}\n"+(f"lua_library={library}\n" if library else "") if is_lua else f"pawn_script={script}\n"))
    if is_lua:
        p=subprocess.Popen([sys.argv[1],"--config",str(cfg),"--duration","26"],
                           stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
        initial=[]
        for line in p.stdout:
            initial.append(line)
            if "[core] Ready." in line:break
        else:
            p.wait(timeout=5)
            if not library and "Lua 5.4 runtime library not found" in "".join(initial):
                print("SKIP optional Lua chat: runtime unavailable");return
            raise AssertionError("".join(initial))
    else:
        p=subprocess.Popen([sys.argv[1],"--config",str(cfg),"--duration","45"],
                           stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
        for line in p.stdout:
            if "[core] Ready." in line:break
        else:raise AssertionError("server not ready")
    output=[];reader=threading.Thread(target=lambda:output.extend(p.stdout),daemon=True);reader.start()
    try:
        with open_socket(port) as a,open_socket(port) as b:
            first=Peer(a,port,b"ChatAlpha",0)
            second=Peer(b,port,b"ChatBravo",1)
            count(port,2)
            # Exact byte-preserving delivery even for extended ASCII.
            seq=first.text(b"hola \xe9")
            second.message(b"ChatAlpha: hola \xe9")
            first.message(b"ChatAlpha: hola \xe9",retry=True)
            first.text(b"hola \xe9",seq=seq) # replay
            quiet(a);quiet(b)
            # Stage gate, malformed length fields, non-text controls and bad RPC bit counts.
            first.text(b"",body=b"\x04bad");quiet(a)
            first.text(b"bad\x00");quiet(a)
            first.text(b"bad",delta=8);quiet(a)
            first.text(b"help",command=True);quiet(a)
            first.text(b"!private")
            first.message(b"Private",BLUE);quiet(b)
            first.text(b"/help",command=True);first.message(b"Help",GREEN);quiet(b)
            first.text(b"/all",command=True)
            first.message(b"Everyone",BLUE);second.message(b"Everyone",BLUE)
            first.text(b"/missing",command=True);first.message(b"Comando desconocido.");quiet(b)
            time.sleep(1.05)
            first.text(b"/long",command=True)
            first.message(b"L"*144,GREEN);first.message(b"L"*16,GREEN);quiet(b)
            first.text(b"x")
            first.message(b"ChatAlpha: x");second.message(b"ChatAlpha: x")
            # Verify incoming client 101 and server 93 on the second endpoint too.
            second.text(b"X"*120)
            expected=b"ChatBravo: "+b"X"*120
            first.message(expected);second.message(expected)
            # 16-bit replay window advances with position traffic.
            # At 1000, the old seq 7 is outside the window and cannot replay.
            foot(a,port,1000,x=1264,y=-1563.6696,z=13.6910);quiet(a)
            first.text(b"stale",seq=seq);quiet(a);quiet(b)
            first.text(b"fresh",seq=1001)
            first.message(b"ChatAlpha: fresh");second.message(b"ChatAlpha: fresh")
            # Send well over 64 text RPCs over time (no permanent handshake cap),
            # staying under the per-peer 8/sec guard. Alternate ACKs for two peers.
            # 65 short messages in batches; use one peer to avoid IP bursts.
            if not is_lua:
                for i in range(65):
                    if i%6==0:time.sleep(1.05)
                    msg=("msg%02d"%i).encode()
                    first.text(msg,seq=1002+i)
                    first.message(b"ChatAlpha: "+msg)
                    second.message(b"ChatAlpha: "+msg)
            count(port,2)
    finally:
        logs=stop(p,reader,output)
    assert logs.count("CHAT_CALLBACK")==5+(0 if is_lua else 65),logs
    assert logs.count("COMMAND_CALLBACK")==4,logs
    assert "default broadcast=no" in logs,logs
    print("PASS legacy chat "+("Lua" if is_lua else "Pawn")+": RPC 101/50/93, spawn gate, extended bytes, global names, veto, command, script delivery, retry, replay window")

def run():
    with tempfile.TemporaryDirectory() as t:
        d=pathlib.Path(t);cfg=d/"server.cfg";src=d/"chat.pwn";amx=d/"chat.amx"
        src.write_text(PAWN,encoding="ascii")
        subprocess.run([sys.argv[2],str(src),"-i"+str(ROOT/"sdk/pawn/include"),
                        "-i"+str(ROOT/"third_party/pawn/include"),"-p"+str(ROOT/"sdk/pawn/include/engine_prefix.inc"),
                        "-d1","-O2","-o"+str(amx)],check=True,capture_output=True,timeout=20)
        run_case(cfg,amx)
        if os.environ.get("NEXUS_TEST_PAWN_ONLY")=="1":
            print("SKIP optional Lua chat: Windows fixture is Pawn-only");return
        script=d/"chat.lua";script.write_text(LUA,encoding="ascii")
        run_case(cfg,script,True)
if __name__=="__main__":run()
