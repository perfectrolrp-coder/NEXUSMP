#!/usr/bin/env python3
"""Exercise frozen scenes over UDP with real Pawn and Lua gamemodes."""
import contextlib
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from scene_client import Scene, SceneError, fetch_scene, parse_page
BIN, CC = (Path(p).resolve() for p in sys.argv[1:3])

PAWN = r'''
#include <nexus>
new car, Text3D:label;
main(){}
public OnGameModeInit()
{
    car=CreateVehicle(400,0.0,0.0,0.0,30.0,1,2,-1,true);
    assert(car==1 && NexusSetVehicleSeatCount(car,2));
    assert(SetVehicleParamsEx(car,1,1,0,0,0,1,-1));
    assert(SetVehicleHealth(car,888.0));
    new bytes[3];bytes[0]=233;bytes[1]=241;
    assert(SetVehicleNumberPlate(car,bytes));
    for(new i=1;i<=40;i++) assert(CreateObject(1000,Float:i,0.0,0.0,0.0,0.0,0.0)==i);
    assert(CreateObject(1000,1000.0,0.0,0.0,0.0,0.0,0.0)==41);
    assert(CreateObject(1000,5.0,0.0,0.0,0.0,0.0,0.0,1.0)==42);
    assert(CreateObject(1000,0.0,0.0,0.0,0.0,0.0,0.0)==43 && SetObjectVirtualWorld(43,42));
    label=CreateDynamic3DTextLabel(bytes,0xAABBCCDD,0.0,0.0,0.0,20.0);
    assert(_:label==1);
    assert(CreateDynamicPickup(1240,1,0.0,0.0,0.0,-1,-1,1)==2);
    assert(CreateDynamicObject(1000,0.0,0.0,0.0,0.0,0.0,0.0,42)==3);
    EngineLog("SNAP_INIT");return 1;
}
public OnPlayerConnect(playerid)
{
    assert(SetPlayerHealth(playerid,91.0) && SetPlayerArmour(playerid,22.0));
    assert(SetPlayerSpecialAction(playerid,10) && SetPlayerSkin(playerid,12));
    assert(SetPlayerColor(playerid,0xAABBCCDD) && GivePlayerMoney(playerid,123456789));
    assert(GivePlayerWeapon(playerid,22,90000));return 1;
}
public OnPlayerCommandText(playerid,const cmdtext[])
{
    if(!strcmp(cmdtext,"/mutate")){
        assert(DestroyObject(3) && CreateObject(1000,0.0,0.0,0.0,0.0,0.0,0.0)==44);
        assert(SetVehiclePos(car,9.0,0.0,0.0));
        assert(UpdateDynamic3DTextLabelText(label,0x01020304,"changed"));
        EngineLog("SNAP_MUTATE");
    }
    if(!strcmp(cmdtext,"/roundtrip")){
        assert(SetPlayerVirtualWorld(playerid,42)&&SetPlayerVirtualWorld(playerid,0));
        EngineLog("SNAP_ROUNDTRIP");
    }
    return 1;
}
'''
# Pawn float conversion is float(i), not tag override Float:i (bit reinterpretation).
PAWN = PAWN.replace("Float:i,","float(i),")

LUA = r'''
local car,label
function OnGameModeInit()
    car=CreateVehicle(400,0,0,0,30,1,2,-1,true)
    assert(car==1 and NexusSetVehicleSeatCount(car,2))
    assert(SetVehicleParamsEx(car,1,1,0,0,0,1,-1) and SetVehicleHealth(car,888))
    assert(SetVehicleNumberPlate(car,string.char(233,241)))
    for i=1,40 do assert(CreateObject(1000,i,0,0,0,0,0)==i) end
    assert(CreateObject(1000,1000,0,0,0,0,0)==41)
    assert(CreateObject(1000,5,0,0,0,0,0,1)==42)
    assert(CreateObject(1000,0,0,0,0,0,0)==43 and SetObjectVirtualWorld(43,42))
    label=CreateDynamic3DTextLabel(string.char(233,241),0xAABBCCDD,0,0,0,20)
    assert(label==1)
    assert(CreateDynamicPickup(1240,1,0,0,0,-1,-1,1)==2)
    assert(CreateDynamicObject(1000,0,0,0,0,0,0,42)==3)
    EngineLog("SNAP_INIT")
end
function OnPlayerConnect(id)
    assert(SetPlayerHealth(id,91) and SetPlayerArmour(id,22))
    assert(SetPlayerSpecialAction(id,10) and SetPlayerSkin(id,12))
    assert(SetPlayerColor(id,0xAABBCCDD) and GivePlayerMoney(id,123456789))
    assert(GivePlayerWeapon(id,22,90000))
end
function OnPlayerCommandText(id,c)
    if c=="/mutate" then
        assert(DestroyObject(3) and CreateObject(1000,0,0,0,0,0,0)==44)
        assert(SetVehiclePos(car,9,0,0))
        assert(UpdateDynamic3DTextLabelText(label,0x01020304,"changed"))
        EngineLog("SNAP_MUTATE")
    end
    if c=="/roundtrip" then
        assert(SetPlayerVirtualWorld(id,42) and SetPlayerVirtualWorld(id,0))
        EngineLog("SNAP_ROUNDTRIP")
    end
end
'''

class Session:
    def __init__(self, stack, port, name, reliable):
        self.sock=stack.enter_context(socket.socket(socket.AF_INET,socket.SOCK_DGRAM))
        self.sock.settimeout(2)
        self.sock.connect(("127.0.0.1",port))
        self.seq=0;self.reliable=reliable
        challenge=self.exchange("HELLO "+name).split()
        assert challenge[:2]==["ME1","CHALLENGE"],challenge
        welcome=self.exchange("JOIN "+challenge[2]).split()
        assert welcome[:2]==["ME1","WELCOME"],welcome
        self.id=int(welcome[2]);self.token=welcome[3]

    def receive(self):
        raw=self.sock.recv(1233).decode("ascii")
        assert len(raw)<=1232
        if self.reliable:
            prefix=f"ME2 {self.seq} "
            assert raw.startswith(prefix),raw
            raw=raw[len(prefix):]
        assert len(raw)<=1200
        return raw

    def exchange(self,cmd):
        self.seq+=1
        self.last=(f"ME2 {self.seq} " if self.reliable else "ME1 ")+cmd
        self.sock.send(self.last.encode("ascii"))
        return self.receive()

    def replay(self):
        self.sock.send(self.last.encode("ascii"))
        return self.receive()

    def req(self,cmd,tail=""):
        return self.exchange(f"{cmd} {self.token}"+(" "+tail if tail else ""))

def rows_by_id(rows):
    return {(r[0],int(r[1])):r for r in rows}

def run(folder,kind):
    folder.mkdir()
    src=folder/("test.pwn" if kind=="pawn" else "test.lua")
    src.write_text(PAWN if kind=="pawn" else LUA,encoding="ascii")
    script=src
    if kind=="pawn":
        script=src.with_suffix(".amx")
        r=subprocess.run([str(CC),str(src),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",
                          f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-O2","-d1",f"-o{script}"],capture_output=True,text=True)
        assert r.returncode==0 and script.is_file() and "warning " not in r.stdout+r.stderr,r.stdout+r.stderr
    cfg=folder/"server.cfg"
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1",0));port=s.getsockname()[1]
    cfg.write_text(f"port={port}\n{kind}_script={script}\n"+
                   (f"lua_library={os.environ['ENGINE_TEST_LUA_LIBRARY']}\n" if kind=="lua" and os.environ.get("ENGINE_TEST_LUA_LIBRARY") else ""))
    proc=subprocess.Popen([str(BIN),"--config",str(cfg),"--duration","8"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    prefix=[]
    try:
        while True:
            line=proc.stdout.readline();prefix.append(line)
            assert line,"".join(prefix)
            if "[core] Ready." in line:break
        with contextlib.ExitStack() as stack:
            a=Session(stack,port,"Alpha",True);b=Session(stack,port,"Bravo",False)
            assert a.req("ENTER","1 0")=="ME1 OK" and b.req("ENTER","1 1")=="ME1 OK"
            assert a.req("SCENE","-1 0")=="ME1 ERR BAD_CURSOR"
            assert a.req("SCENE","0 1")=="ME1 ERR BAD_CURSOR"
            first=a.req("SCENE","0 0")
            assert a.replay()==first
            h,first_rows=parse_page(first);sid,index,nxt,world,interior,total=h
            assert index==0 and nxt==1 and (world,interior)==(0,0) and total==44,h
            assert a.token not in first and b.token not in first and "123456789" not in first and "90000" not in first
            assert b.req("SCENE",f"{sid} 0")=="ME1 ERR SCENE_STALE"
            assert a.req("SCENE","0 0")=="ME1 ERR SCENE_RATE"
            assert a.req("SCENE",f"{sid} 4294967295")=="ME1 ERR BAD_CURSOR"
            # Another ME1 session can take its own capture.
            own=fetch_scene(b.exchange,b.token)
            assert ("D",2) in rows_by_id(own.rows)
            assert b.req("COMMAND","/mutate")=="ME1 OK"
            assert b.req("QUIT")=="ME1 BYE"
            c=Session(stack,port,"Charlie",False)
            assert c.id==b.id
            # Current world changed after page zero; all later pages must be frozen.
            old_rows=list(first_rows)
            while nxt:
                raw=a.req("SCENE",f"{sid} {nxt}")
                part,rows=parse_page(raw)
                assert part[0]==sid and part[1]==nxt and part[3:]==h[3:]
                assert a.replay()==raw
                old_rows.extend(rows);nxt=part[2]
            assert len(old_rows)==total and len(rows_by_id(old_rows))==total
            old=Scene(sid,0,0,tuple(old_rows));r=rows_by_id(old.rows)
            assert r[("P",b.id)][3]=="Bravo" and r[("P",b.id)][15:17]==("1","1")
            assert r[("P",a.id)][8:11]==("12","91","22")
            v=r[("V",1)]
            assert v[3:6]==("0","0","0") and v[9:12]==("888","1","2") and v[15:17]==("0","1"),v
            assert v[23:30]==("1","1","0","0","0","1","-1") and v[-1]=="e9f1"
            assert ("O",3) in r and ("O",44) not in r and all(("O",i) not in r for i in (41,42,43))
            assert r[("D",1)][-1]=="e9f1" and ("D",2) not in r and ("D",3) not in r
            assert a.req("SCENEEND",str(sid))=="ME1 OK"
            assert a.replay()=="ME1 OK" and a.req("SCENE",f"{sid} 0")=="ME1 ERR SCENE_STALE"
            time.sleep(1.05)
            new=fetch_scene(a.exchange,a.token);nr=rows_by_id(new.rows)
            assert nr[("P",c.id)][3]=="Charlie" and nr[("P",c.id)][2]!=r[("P",b.id)][2]
            assert nr[("V",1)][3]=="9" and nr[("V",1)][16]=="-1"
            assert ("O",3) not in nr and ("O",44) in nr and nr[("D",1)][-1]=="6368616e676564"
            added,removed,changed=new.delta(old)
            assert ("P",str(c.id)) in [i[:2] for i in added] and ("P",str(b.id)) in [i[:2] for i in removed]
            assert ("O","44") in [i[:2] for i in added] and ("O","3") in [i[:2] for i in removed] and ("V","1") in [i[:2] for i in changed]
            time.sleep(1.05)
            sid=parse_page(a.req("SCENE","0 0"))[0][0]
            assert a.req("COMMAND","/roundtrip")=="ME1 OK"
            assert a.req("SCENE",f"{sid} 1")=="ME1 ERR SCENE_STALE"
            assert a.req("QUIT")=="ME1 BYE" and c.req("QUIT")=="ME1 BYE"
        proc.wait(timeout=12);log="".join(prefix)+proc.stdout.read()
        assert proc.returncode==0 and all(t in log for t in ("SNAP_INIT","SNAP_MUTATE","SNAP_ROUNDTRIP")),log
        assert "Gamemode disabled" not in log and "runtime error" not in log.lower(),log
        print("PASS",kind,"frozen pages, ME2 replay, seat state, visibility, byte strings, generation and reconciliation")
    finally:
        if proc.poll() is None:proc.kill();proc.wait()

def malformed_client_pages():
    good="ME1 SCENE 5 0 0 0 0 1 1\nO 77 100 0 0 0 0 0 0 0"
    parse_page(good)
    for bad in (good.replace(" 1 1\n"," 2 2\n"),good.replace("O 77","X 77"),
                good.replace("100 0","100 nan"),good.replace("5 0 0","5 0 9"),
                good.replace("O 77","O 0"),good+"\n",good.replace("0 0 0 0 0 0 0","0 0 0 0 0 0 0\x00")):
        try:parse_page(bad)
        except SceneError:pass
        else:raise AssertionError(bad)
    duplicate="ME1 SCENE 5 0 0 0 0 2 2\nO 1 100 0 0 0 0 0 0 0\nO 1 100 0 0 0 0 0 0 0"
    mixed=iter(["ME1 SCENE 5 0 1 0 0 2 1\nO 1 100 0 0 0 0 0 0 0",
                "ME1 SCENE 6 1 0 0 0 2 1\nO 2 100 0 0 0 0 0 0 0"])
    for exchange in (lambda _:duplicate,lambda _:next(mixed)):
        try:fetch_scene(exchange,"abc")
        except SceneError:pass
        else:raise AssertionError("invalid capture accepted")

malformed_client_pages()
with tempfile.TemporaryDirectory() as tmp:
    for runtime in ("pawn","lua") if os.environ.get("NEXUS_TEST_PAWN_ONLY")!="1" else ("pawn",):
        run(Path(tmp)/runtime,runtime)
