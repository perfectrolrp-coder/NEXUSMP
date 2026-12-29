#!/usr/bin/env python3
"""Compile real Pawn and run AMX callbacks against the live native test protocol."""
import contextlib
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BINARY = Path(sys.argv[1]).resolve()
PAWNCC = Path(sys.argv[2]).resolve()
def build(folder, source, options=("-O2", "-C+", "-d1")):
    pwn=folder/"test.pwn"
    amx=folder/"test.amx"
    pwn.write_text(source,encoding="utf-8")
    cmd=[str(PAWNCC),str(pwn),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",
         f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}",*options,f"-o{amx}"]
    result=subprocess.run(cmd,capture_output=True,text=True,timeout=10)
    assert result.returncode==0 and amx.exists(),result.stdout+result.stderr
    return amx
def config(folder, amx):
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1",0));port=probe.getsockname()[1]
    cfg=folder/"test.cfg"
    cfg.write_text(f"port={port}\ntick_rate=40\nmax_players=4\npawn_script={amx}\n",encoding="utf-8")
    return cfg,port
def start(cfg,duration=3):
    proc=subprocess.Popen([str(BINARY),"--config",str(cfg),"--duration",str(duration)],
                          stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    startup=[]
    while True:
        line=proc.stdout.readline()
        if not line:
            proc.wait(timeout=5)
            raise AssertionError("Server not ready: "+"".join(startup))
        startup.append(line)
        if "[core] Ready." in line:return proc,"".join(startup)
def finish(proc,startup):
    proc.wait(timeout=8)
    out=startup+proc.stdout.read()
    assert proc.returncode==0 and "Stopped cleanly" in out,out
    return out
def cleanup(proc):
    if proc.poll() is None:
        proc.kill();proc.wait()
def connect(port):
    sock=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
    sock.settimeout(2);sock.connect(("127.0.0.1",port));return sock
def ask(sock,message):
    sock.send(("ME1 "+message).encode("ascii"))
    return sock.recv(1200).decode("ascii")
def join(sock,name):
    r=ask(sock,"HELLO "+name).split()
    assert r[:2]==["ME1","CHALLENGE"],r
    r=ask(sock,"JOIN "+r[2]).split()
    assert r[:2]==["ME1","WELCOME"],r
    return r[3]
def pos(sock,token):
    r=ask(sock,"GETPOS "+token).split()
    assert r[:2]==["ME1","POSITION"],r
    return list(map(float,r[2:]))
def reject(cfg,reason):
    r=subprocess.run([str(BINARY),"--config",str(cfg),"--duration","1"],capture_output=True,text=True,timeout=5)
    assert r.returncode!=0 and reason in (r.stderr+r.stdout),r.stderr+r.stdout

source=r'''
#include <engine>
#include <float>
new gTimer, gCount;
main() { print("MAIN"); }
public OnGameModeInit()
{
    assert(GetPlayerCount()==0);
    assert(GetMaxPlayers()==4);
    assert(SetTimer("DoesNotExist", 50, false)==0);
    assert(SetTimer("Once", 20, false)==0);
    new canceled=SetTimer("Canceled", 50, false);
    assert(canceled>0);
    assert(KillTimer(canceled));
    assert(!KillTimer(canceled));
    assert(SetTimer("Once", 75, false)>0);
    gTimer=SetTimer("Repeat", 100, true);
    assert(gTimer>0);
    EngineLog("INIT");
    return 1;
}
forward Canceled();
public Canceled() { EngineLog("UNEXPECTED"); return 1; }
forward Once();
public Once() { EngineLog("ONCE"); return 1; }
forward Repeat();
public Repeat()
{
    gCount++;
    EngineLog("REPEAT");
    if(gCount==3) assert(KillTimer(gTimer));
    return 1;
}
public OnPlayerConnect(playerid)
{
    assert(GetPlayerCount()>0);
    assert(IsPlayerConnected(playerid));
    assert(!IsPlayerConnected(9999));
    assert(!SetPlayerPos(playerid, 99999.0, 0.0, 0.0));
    new name[25];
    assert(GetPlayerName(playerid,name,sizeof(name))>0);
    EngineLog(name);
    assert(SetPlayerPos(playerid, 42.0, 43.0, 44.0));
    new Float:x, Float:y, Float:z;
    assert(GetPlayerPos(playerid,x,y,z));
    assert(x+1.0==43.0 && y==43.0 && z==44.0);
    return 1;
}
public OnPlayerPosition(playerid, Float:x, Float:y, Float:z)
{
    assert(playerid>=0);
    assert(x==1.0 && y==2.0 && z==3.0);
    EngineLog("POSITION");
    return 1;
}
public OnPlayerText(playerid, const text[])
{
    assert(text[0]=='h');
    EngineLog(text);
    assert(SetPlayerPos(playerid, 9.0, 8.0, 7.0));
    return 1;
}
public OnPlayerDisconnect(playerid,reason)
{
    assert(!IsPlayerConnected(playerid));
    if(reason==ENGINE_DISCONNECT_QUIT) EngineLog("QUIT");
    if(reason==ENGINE_DISCONNECT_SHUTDOWN) EngineLog("SHUTDOWN");
    return 1;
}
public OnGameModeExit() { EngineLog("EXIT"); return 1; }
'''
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)
    for flags in [("-O2","-C+","-d1"),("-O1","-C-","-d2")]:
        amx=build(p,source,flags)
        cfg,port=config(p,amx);proc,startup=start(cfg)
        try:
            with contextlib.closing(connect(port)) as sock:
                token=join(sock,"Alpha")
                assert pos(sock,token)==[42,43,44]
                assert ask(sock,"POS "+token+" 1 2 3")=="ME1 OK"
                assert ask(sock,"SAY "+token+" hello Pawn")=="ME1 OK"
                assert pos(sock,token)==[9,8,7]
                assert ask(sock,"QUIT "+token)=="ME1 BYE"
                token=join(sock,"Beta")
                assert pos(sock,token)==[42,43,44]
            out=finish(proc,startup)
            for tag in ["MAIN","INIT","Alpha","POSITION","hello Pawn","QUIT","Beta","SHUTDOWN","EXIT","ONCE"]:
                assert "[pawn] "+tag in out,out
            assert out.count("[pawn] REPEAT")==3 and out.count("[pawn] ONCE")==1 and "UNEXPECTED" not in out,out
            assert "Gamemode disabled" not in out,out
        finally:cleanup(proc)

    amx=build(p,r'''
#include <engine>
main() {}
public OnPlayerText(playerid, const text[])
{
    #pragma unused playerid,text
    new i=0;
    while (true) { i++; }
}
''')
    cfg,port=config(p,amx);proc,startup=start(cfg,2)
    try:
        with contextlib.closing(connect(port)) as sock:
            token=join(sock,"LoopTest")
            assert ask(sock,"SAY "+token+" loop")=="ME1 OK"
            assert ask(sock,"PING "+token)=="ME1 PONG"
        out=finish(proc,startup)
        assert "instruction budget exceeded" in out and "Gamemode disabled" in out,out
    finally:cleanup(proc)

    amx=build(p,r'''
#include <engine>
native MissingNativeTest();
main() { MissingNativeTest(); }
''')
    cfg,_=config(p,amx)
    reject(cfg,"Unsupported Pawn native: MissingNativeTest")
    amx.write_bytes(b"not an amx")
    reject(cfg,"Invalid/unsupported AMX")
    cfg.write_text(f"pawn_script={amx}\nlua_script=demo.lua\n",encoding="utf-8")
    reject(cfg,"Choose one gamemode")
print("PASS: compiled Pawn 3.10.11, AMX O2 compact/O1 uncompressed, main, callbacks, strings, float math, player natives, timers, cleanup, opcode budget, unsupported native and malformed file checks.")
