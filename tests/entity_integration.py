#!/usr/bin/env python3
"""Two actual scripting runtimes, live UDP and entity visibility/ownership tests."""
import contextlib
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
BIN=Path(sys.argv[1]).resolve()
COMPILER=Path(sys.argv[2]).resolve()
LUA_LIB=os.environ.get("ENGINE_TEST_LUA_LIBRARY","")
lua=r'''
local v1,v2,v3,first,hidden
function OnGameModeInit()
    v1=CreateVehicle(400,2,0,0,90,1,2)
    v2=CreateVehicle(411,1000,0,0,0,1,2)
    v3=CreateVehicle(420,0,0,0,0,1,2)
    assert(v1==1 and v2==2 and v3==3)
    assert(CreateVehicle(-1,0,0,0,0,1,2)==0)
    assert(CreateVehicle(400,99999,0,0,0,1,2)==0)
    assert(IsValidVehicle(v1) and not IsValidVehicle(12345))
    assert(SetVehicleVirtualWorld(v3,7) and LinkVehicleToInterior(v3,3))
    assert(GetVehicleVirtualWorld(v3)==7 and GetVehicleInterior(v3)==3)
    for i=1,36 do
        local o=CreateObject(1257,i,1,0,0,0,0)
        assert(o>0 and IsValidObject(o))
        if i==1 then first=o end
    end
    hidden=CreateObject(1257,0,0,0,0,0,0)
    assert(SetObjectVirtualWorld(hidden,7) and SetObjectInterior(hidden,3))
    assert(GetObjectVirtualWorld(hidden)==7 and GetObjectInterior(hidden)==3)
    assert(not SetObjectInterior(first,256))
    assert(CreateObject(1,0,0,0,999,0,0)==0)
    local x,y,z=GetObjectPos(first);assert(x==1 and y==1 and z==0)
end
function OnPlayerConnect(id,name)
    assert(SetPlayerPos(id,0,0,0))
    if name=="Private" then
        assert(SetPlayerVirtualWorld(id,7) and SetPlayerInterior(id,3))
        assert(GetPlayerVirtualWorld(id)==7 and GetPlayerInterior(id)==3)
    end
end
function OnPlayerEnterVehicle(id,vid)
    assert(GetPlayerVehicleID(id)==vid and GetVehicleDriver(vid)==id)
    EngineLog("ENTER_EVENT")
end
function OnPlayerExitVehicle(id,vid)
    assert(GetPlayerVehicleID(id)==0 and GetVehicleDriver(vid)==-1)
    EngineLog("EXIT_EVENT")
end
function OnPlayerText(id,text)
    if text=="move" then
        assert(SetVehiclePos(v1,4,5,6))
        local x,y,z=GetVehiclePos(v1);assert(x==4 and y==5 and z==6)
        x,y,z=GetPlayerPos(id);assert(x==4 and y==5 and z==6)
    elseif text=="destroy" then
        assert(DestroyVehicle(v1) and not IsValidVehicle(v1) and GetPlayerVehicleID(id)==0)
        assert(DestroyObject(first) and not IsValidObject(first))
        assert(CreateVehicle(400,0,0,0,0,1,2)>v3)
        assert(SetObjectPos(hidden,10,0,0))
    elseif text=="dimension" then
        assert(SetPlayerVirtualWorld(id,7) and SetPlayerInterior(id,3))
        assert(PutPlayerInVehicle(id,v3,0))
        assert(RemovePlayerFromVehicle(id))
        EngineLog("DIMENSION_OK")
    end
end
'''
pawn=r'''
#include <engine>
#include <float>
new v1,v2,v3,first,hidden;
main() {}
public OnGameModeInit()
{
    v1=CreateVehicle(400,2.0,0.0,0.0,90.0,1,2);
    v2=CreateVehicle(411,1000.0,0.0,0.0,0.0,1,2);
    v3=CreateVehicle(420,0.0,0.0,0.0,0.0,1,2);
    assert(v1==1 && v2==2 && v3==3);
    assert(CreateVehicle(-1,0.0,0.0,0.0,0.0,1,2)==0);
    assert(CreateVehicle(400,99999.0,0.0,0.0,0.0,1,2)==0);
    assert(IsValidVehicle(v1) && !IsValidVehicle(12345));
    assert(SetVehicleVirtualWorld(v3,7) && LinkVehicleToInterior(v3,3));
    assert(GetVehicleVirtualWorld(v3)==7 && GetVehicleInterior(v3)==3);
    for(new i=1;i<=36;i++)
    {
        new o=CreateObject(1257,float(i),1.0,0.0,0.0,0.0,0.0);
        assert(o>0 && IsValidObject(o));
        if(i==1) first=o;
    }
    hidden=CreateObject(1257,0.0,0.0,0.0,0.0,0.0,0.0);
    assert(SetObjectVirtualWorld(hidden,7) && SetObjectInterior(hidden,3));
    assert(GetObjectVirtualWorld(hidden)==7 && GetObjectInterior(hidden)==3);
    assert(!SetObjectInterior(first,256));
    assert(CreateObject(1,0.0,0.0,0.0,999.0,0.0,0.0)==0);
    new Float:x,Float:y,Float:z;
    assert(GetObjectPos(first,x,y,z) && x==1.0 && y==1.0 && z==0.0);
    return 1;
}
public OnPlayerConnect(playerid)
{
    new name[25];
    GetPlayerName(playerid,name,sizeof(name));
    assert(SetPlayerPos(playerid,0.0,0.0,0.0));
    if(name[0]=='P')
    {
        assert(SetPlayerVirtualWorld(playerid,7) && SetPlayerInterior(playerid,3));
        assert(GetPlayerVirtualWorld(playerid)==7 && GetPlayerInterior(playerid)==3);
    }
    return 1;
}
public OnPlayerEnterVehicle(playerid,vehicleid,ispassenger)
{
    assert(!ispassenger && GetPlayerVehicleID(playerid)==vehicleid && GetVehicleDriver(vehicleid)==playerid);
    EngineLog("ENTER_EVENT");
    return 1;
}
public OnPlayerExitVehicle(playerid,vehicleid)
{
    assert(GetPlayerVehicleID(playerid)==0 && GetVehicleDriver(vehicleid)==-1);
    EngineLog("EXIT_EVENT");
    return 1;
}
public OnPlayerText(playerid,const text[])
{
    if(text[0]=='m')
    {
        assert(SetVehiclePos(v1,4.0,5.0,6.0));
        new Float:x,Float:y,Float:z;
        assert(GetVehiclePos(v1,x,y,z) && x==4.0 && y==5.0 && z==6.0);
        assert(GetPlayerPos(playerid,x,y,z) && x==4.0 && y==5.0 && z==6.0);
    }
    else if(text[0]=='d' && text[1]=='e')
    {
        assert(DestroyVehicle(v1) && !IsValidVehicle(v1) && GetPlayerVehicleID(playerid)==0);
        assert(DestroyObject(first) && !IsValidObject(first));
        assert(CreateVehicle(400,0.0,0.0,0.0,0.0,1,2)>v3);
        assert(SetObjectPos(hidden,10.0,0.0,0.0));
    }
    else if(text[0]=='d' && text[1]=='i')
    {
        assert(SetPlayerVirtualWorld(playerid,7) && SetPlayerInterior(playerid,3));
        assert(PutPlayerInVehicle(playerid,v3,0));
        assert(RemovePlayerFromVehicle(playerid));
        EngineLog("DIMENSION_OK");
    }
    return 1;
}
'''
def free_port():
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1",0));return s.getsockname()[1]
def ask(s,msg):
    s.send(("ME1 "+msg).encode("ascii"));raw=s.recv(1201)
    assert len(raw)<=1200
    return raw.decode("ascii")
def join(s,name):
    r=ask(s,"HELLO "+name).split();assert r[:2]==["ME1","CHALLENGE"],r
    r=ask(s,"JOIN "+r[2]).split();assert r[:2]==["ME1","WELCOME"],r
    return int(r[2]),r[3]
def socket_for(port):
    s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(2);s.connect(("127.0.0.1",port));return s
def view(s,t):
    rows=[];cursor=0
    for _ in range(400):
        message=ask(s,f"VIEW {t} {cursor}").splitlines()
        header=message[0].split();assert header[:2]==["ME1","VIEW"] and len(header)==6,header
        assert int(header[5])==len(message)-1 and int(header[5])<=16
        rows += [line.split() for line in message[1:]]
        nxt=int(header[2])
        if nxt==0:
            assert len({(r[0],r[1]) for r in rows})==len(rows)
            return (int(header[3]),int(header[4])),rows
        assert nxt>cursor;cursor=nxt
    raise AssertionError("pagination did not finish")
def by_kind(rows,kind):return {int(r[1]):r for r in rows if r[0]==kind}
def state(s,t):
    r=ask(s,"STATE "+t).split();assert r[:2]==["ME1","STATE"];return [int(n) for n in r[2:]]
def pos(s,t):
    r=ask(s,"GETPOS "+t).split();assert r[:2]==["ME1","POSITION"];return list(map(float,r[2:]))
def run(folder,mode):
    if mode=="pawn":
        script=folder/"test.pwn";script.write_text(pawn,encoding="utf-8")
        amx=folder/"test.amx"
        proc=subprocess.run([str(COMPILER),str(script),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-d1","-O2",f"-o{amx}"],capture_output=True,text=True,timeout=10)
        assert proc.returncode==0 and amx.exists(),proc.stdout+proc.stderr
        script=amx
    else:
        script=folder/"test.lua";script.write_text(lua,encoding="utf-8")
    port=free_port();cfg=folder/"test.cfg"
    cfg.write_text(f"port={port}\ntick_rate=40\nmax_players=4\nstream_distance=50\n{mode}_script={script}\n"+(f"lua_library={LUA_LIB}\n" if mode=="lua" and LUA_LIB else ""))
    proc=subprocess.Popen([str(BIN),"--config",str(cfg),"--duration","5"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    before=[]
    try:
        while True:
            line=proc.stdout.readline()
            if not line:
                if mode=="lua" and "Lua 5.4 runtime library not found" in "".join(before) and not LUA_LIB:
                    print("SKIP Lua entity tests: library unavailable");return
                raise AssertionError("Startup failed: "+"".join(before))
            before.append(line)
            if "[core] Ready." in line:break
        with contextlib.closing(socket_for(port)) as a, contextlib.closing(socket_for(port)) as b, contextlib.closing(socket_for(port)) as c:
            aid,at=join(a,"Alpha");bid,bt=join(b,"Beta");cid,ct=join(c,"Private")
            assert state(a,at)==[0,0,0] and state(c,ct)==[7,3,0]
            dim,rows=view(a,at)
            assert dim==(0,0) and set(by_kind(rows,"P"))=={bid}
            assert set(by_kind(rows,"V"))=={1} and len(by_kind(rows,"O"))==36
            dim,rows=view(c,ct)
            assert dim==(7,3) and not by_kind(rows,"P") and set(by_kind(rows,"V"))=={3} and set(by_kind(rows,"O"))=={37}
            assert ask(a,"ENTER "+at+" 2")=="ME1 ERR VEHICLE_UNAVAILABLE"
            assert ask(a,"ENTER "+at+" 3")=="ME1 ERR VEHICLE_UNAVAILABLE"
            assert ask(a,"ENTER "+at+" 1")=="ME1 OK" and state(a,at)==[0,0,1]
            assert ask(b,"ENTER "+bt+" 1")=="ME1 ERR VEHICLE_UNAVAILABLE"
            assert ask(a,"POS "+at+" 3 0 0")=="ME1 OK"
            v=by_kind(view(b,bt)[1],"V")[1]
            assert float(v[3])==3 and int(v[-1])==aid
            assert ask(a,"SAY "+at+" move")=="ME1 OK" and pos(a,at)==[4,5,6]
            assert ask(a,"EXIT "+at)=="ME1 OK" and state(a,at)==[0,0,0]
            assert ask(a,"EXIT "+at)=="ME1 ERR NOT_IN_VEHICLE"
            assert ask(a,"ENTER "+at+" 1")=="ME1 OK"
            assert ask(a,"SAY "+at+" destroy")=="ME1 OK" and state(a,at)==[0,0,0]
            _,rows=view(b,bt);assert 1 not in by_kind(rows,"V") and 4 in by_kind(rows,"V") and 1 not in by_kind(rows,"O")
            assert ask(a,"SAY "+at+" dimension")=="ME1 OK" and state(a,at)==[7,3,0]
            assert set(by_kind(view(a,at)[1],"P"))=={cid}
            assert ask(b,"VIEW "+bt+" 99999999")=="ME1 ERR BAD_CURSOR"
            assert ask(c,"ENTER "+ct+" 3")=="ME1 OK"
            assert ask(c,"QUIT "+ct)=="ME1 BYE"
            assert ask(a,"ENTER "+at+" 3")=="ME1 OK" # disconnect releases ownership
            assert ask(a,"QUIT "+at)=="ME1 BYE"
            assert ask(b,"QUIT "+bt)=="ME1 BYE"
        proc.wait(timeout=8)
        out="".join(before)+proc.stdout.read()
        assert proc.returncode==0 and "Stopped cleanly" in out and "Gamemode disabled" not in out,out
        for marker in ("ENTER_EVENT","EXIT_EVENT","DIMENSION_OK"):assert marker in out,out
        print("PASS",mode,"entity natives, peers, radius, dimensions, pagination, vehicle ownership, movement, disconnect, destroy and callbacks")
    finally:
        if proc.poll() is None:proc.kill();proc.wait()
with tempfile.TemporaryDirectory() as temp:
    folder=Path(temp);run(folder,"pawn")
    if os.environ.get("NEXUS_TEST_PAWN_ONLY")!="1":run(folder,"lua")
