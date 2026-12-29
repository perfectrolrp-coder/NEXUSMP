#!/usr/bin/env python3
"""Real AMX/Lua nativas, indexed DYNAMIC/SCENE and checkpoint callbacks over UDP."""
import contextlib
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from scene_client import fetch_scene
BIN,CC=(Path(p).resolve() for p in sys.argv[1:3])

PAWN=r'''
#include <nexus>
new obj,pickup,Text3D:label,cp,legacyPickup,Text3D:legacyLabel;
main(){}
public OnGameModeInit()
{
    obj=CreateDynamicObject(1000,-8000.0,0.0,0.0,0.0,0.0,0.0,-1,-1,-1,20.0);
    pickup=CreateDynamicPickup(1240,1,0.0,0.0,0.0);
    new bytes[3];bytes[0]=233;bytes[1]=241;
    label=CreateDynamic3DTextLabel(bytes,0xAABBCCDD,-3000.0,0.0,0.0,20.0);
    cp=CreateDynamicCP(-8000.0,0.0,0.0,2.0);
    legacyPickup=CreatePickup(1240,1,0.0,0.0,0.0);
    legacyLabel=Create3DTextLabel("legacy",0x12345678,0.0,0.0,0.0,50.0,0);
    assert(obj==1&&pickup==2&&_:label==3&&cp==4&&legacyPickup==5&&_:legacyLabel==6);
    new Float:x,Float:y,Float:z,w,i,p;
    assert(NexusGetDynamicItemPosition(0,obj,x,y,z)&&x==-8000.0&&y==0.0&&z==0.0);
    assert(NexusGetDynamicItemScope(0,obj,w,i,p)&&w==-1&&i==-1&&p==-1);
    assert(NexusGetDynamicItemStreamDistance(0,obj)==20.0);
    assert(!NexusSetDynamicItemScope(0,obj,1000001,0,0));
    assert(!NexusSetDynamicItemScope(0,obj,0,256,0));
    assert(!NexusSetDynamicItemScope(0,obj,0,0,256));
    assert(!NexusSetDynamicItemStreamDistance(0,obj,0.0)&&!NexusSetDynamicItemStreamDistance(0,obj,5001.0));
    assert(!NexusSetDynamicItemPosition(0,obj,20001.0,0.0,0.0));
    assert(!NexusSetDynamicItemPosition(1,obj,0.0,0.0,0.0));
    assert(!NexusSetDynamicItemPosition(5,_:legacyLabel,0.0,0.0,0.0));
    assert(NexusGetDynamicItemStreamDistance(5,_:legacyLabel)==-1.0);
    assert(!NexusGetDynamicItemPosition(3,obj,x,y,z)&&x==-8000.0);
    assert(!NexusGetDynamicItemScope(0,999999,w,i,p)&&w==-1&&i==-1&&p==-1);
    EngineLog("INDEX_INIT");return 1;
}
public OnPlayerConnect(playerid)
{
    assert(NexusCountVisibleDynamicItems(playerid)==1);
    assert(NexusCountVisibleDynamicItems(playerid,1)==1);
    assert(NexusCountVisibleDynamicItems(playerid,3)==-1);
    assert(NexusCountVisibleDynamicItems(255)==-1);
    return 1;
}
public OnPlayerEnterDynamicCP(playerid,checkpointid)
{
    assert(playerid==0&&checkpointid==cp&&IsPlayerInDynamicCP(playerid,cp));
    EngineLog("INDEX_CP_ENTER");return 1;
}
public OnPlayerLeaveDynamicCP(playerid,checkpointid)
{
    assert(playerid==0&&checkpointid==cp&&!IsPlayerInDynamicCP(playerid,cp));
    EngineLog("INDEX_CP_LEAVE");return 1;
}
public OnPlayerCommandText(playerid,const cmdtext[])
{
    if(!strcmp(cmdtext,"/move")){
        assert(playerid==0);
        assert(SetDynamicObjectPos(obj,-4000.0,0.0,0.0));
        assert(!Streamer_IsItemVisible(playerid,0,obj));
        assert(NexusSetDynamicItemStreamDistance(0,obj,5000.0)&&Streamer_IsItemVisible(playerid,0,obj));
        assert(NexusSetDynamicItemPosition(0,obj,-5.0,0.0,0.0));
        assert(NexusSetDynamicItemStreamDistance(0,obj,100.0)&&NexusSetDynamicItemScope(0,obj,0,0,playerid));
        assert(NexusSetDynamicItemPosition(5,_:label,-2.0,0.0,0.0)&&NexusSetDynamicItemScope(5,_:label,0,0,-1));
        assert(NexusSetDynamicItemPosition(2,cp,1.0,0.0,0.0)&&NexusSetDynamicItemScope(2,cp,0,0,playerid));
        new Float:x,Float:y,Float:z,w,i,p;
        assert(GetDynamicObjectPos(obj,x,y,z)&&x==-5.0);
        assert(NexusGetDynamicItemScope(0,obj,w,i,p)&&w==0&&i==0&&p==playerid);
        assert(NexusCountVisibleDynamicItems(playerid)==4&&NexusCountVisibleDynamicItems(1)==2);
        EngineLog("INDEX_MOVE");
    }
    if(!strcmp(cmdtext,"/hide")){
        assert(NexusSetDynamicItemScope(0,obj,42,-1,-1)&&NexusSetDynamicItemStreamDistance(5,_:label,1.0));
        assert(NexusSetDynamicItemPosition(2,cp,-8000.0,0.0,0.0));
        assert(NexusCountVisibleDynamicItems(playerid)==1&&NexusCountVisibleDynamicItems(1)==1);
        EngineLog("INDEX_HIDE");
    }
    if(!strcmp(cmdtext,"/target")){
        assert(NexusSetDynamicItemStreamDistance(5,_:label,300.0)&&NexusSetDynamicItemScope(5,_:label,0,0,1));
        assert(NexusCountVisibleDynamicItems(0,5)==0&&NexusCountVisibleDynamicItems(1,5)==1);
        EngineLog("INDEX_TARGET");
    }
    if(!strcmp(cmdtext,"/cleanup")){
        assert(!IsValidDynamic3DTextLabel(label));
        assert(DestroyDynamicObject(obj)&&DestroyDynamicPickup(pickup)&&DestroyDynamicCP(cp));
        assert(NexusCountVisibleDynamicItems(playerid)==0);
        EngineLog("INDEX_CLEANUP");
    }
    return 1;
}
'''
LUA=r'''
local obj,pickup,label,cp,legacyPickup,legacyLabel
function OnGameModeInit()
    obj=CreateDynamicObject(1000,-8000,0,0,0,0,0,-1,-1,-1,20)
    pickup=CreateDynamicPickup(1240,1,0,0,0)
    label=CreateDynamic3DTextLabel(string.char(233,241),0xAABBCCDD,-3000,0,0,20)
    cp=CreateDynamicCP(-8000,0,0,2)
    legacyPickup=CreatePickup(1240,1,0,0,0)
    legacyLabel=Create3DTextLabel("legacy",0x12345678,0,0,0,50,0)
    assert(obj==1 and pickup==2 and label==3 and cp==4 and legacyPickup==5 and legacyLabel==6)
    local x,y,z=NexusGetDynamicItemPosition(0,obj);assert(x==-8000 and y==0 and z==0)
    local w,i,p=NexusGetDynamicItemScope(0,obj);assert(w==-1 and i==-1 and p==-1)
    assert(NexusGetDynamicItemStreamDistance(0,obj)==20)
    assert(not NexusSetDynamicItemScope(0,obj,1000001,0,0))
    assert(not NexusSetDynamicItemScope(0,obj,0,256,0))
    assert(not NexusSetDynamicItemScope(0,obj,0,0,256))
    assert(not NexusSetDynamicItemStreamDistance(0,obj,0) and not NexusSetDynamicItemStreamDistance(0,obj,5001))
    assert(not NexusSetDynamicItemStreamDistance(0,obj,0/0))
    assert(not NexusSetDynamicItemPosition(0,obj,20001,0,0))
    assert(not NexusSetDynamicItemPosition(1,obj,0,0,0))
    assert(not NexusSetDynamicItemPosition(5,legacyLabel,0,0,0))
    assert(NexusGetDynamicItemStreamDistance(5,legacyLabel)==-1)
    assert(NexusGetDynamicItemPosition(3,obj)==nil and NexusGetDynamicItemScope(0,999999)==nil)
    EngineLog("INDEX_INIT")
end
function OnPlayerConnect(id)
    assert(NexusCountVisibleDynamicItems(id)==1 and NexusCountVisibleDynamicItems(id,1)==1)
    assert(NexusCountVisibleDynamicItems(id,3)==-1 and NexusCountVisibleDynamicItems(255)==-1)
end
function OnPlayerEnterDynamicCP(id,c)
    assert(id==0 and c==cp and IsPlayerInDynamicCP(id,c));EngineLog("INDEX_CP_ENTER")
end
function OnPlayerLeaveDynamicCP(id,c)
    assert(id==0 and c==cp and not IsPlayerInDynamicCP(id,c));EngineLog("INDEX_CP_LEAVE")
end
function OnPlayerCommandText(id,c)
    if c=="/move" then
        assert(id==0 and SetDynamicObjectPos(obj,-4000,0,0) and not Streamer_IsItemVisible(id,0,obj))
        assert(NexusSetDynamicItemStreamDistance(0,obj,5000) and Streamer_IsItemVisible(id,0,obj))
        assert(NexusSetDynamicItemPosition(0,obj,-5,0,0))
        assert(NexusSetDynamicItemStreamDistance(0,obj,100) and NexusSetDynamicItemScope(0,obj,0,0,id))
        assert(NexusSetDynamicItemPosition(5,label,-2,0,0) and NexusSetDynamicItemScope(5,label,0,0,-1))
        assert(NexusSetDynamicItemPosition(2,cp,1,0,0) and NexusSetDynamicItemScope(2,cp,0,0,id))
        local x,y,z=GetDynamicObjectPos(obj);assert(x==-5)
        local w,i,p=NexusGetDynamicItemScope(0,obj);assert(w==0 and i==0 and p==id)
        assert(NexusCountVisibleDynamicItems(id)==4 and NexusCountVisibleDynamicItems(1)==2)
        EngineLog("INDEX_MOVE")
    elseif c=="/hide" then
        assert(NexusSetDynamicItemScope(0,obj,42,-1,-1) and NexusSetDynamicItemStreamDistance(5,label,1))
        assert(NexusSetDynamicItemPosition(2,cp,-8000,0,0))
        assert(NexusCountVisibleDynamicItems(id)==1 and NexusCountVisibleDynamicItems(1)==1)
        EngineLog("INDEX_HIDE")
    elseif c=="/target" then
        assert(NexusSetDynamicItemStreamDistance(5,label,300) and NexusSetDynamicItemScope(5,label,0,0,1))
        assert(NexusCountVisibleDynamicItems(0,5)==0 and NexusCountVisibleDynamicItems(1,5)==1)
        EngineLog("INDEX_TARGET")
    elseif c=="/cleanup" then
        assert(not IsValidDynamic3DTextLabel(label))
        assert(DestroyDynamicObject(obj) and DestroyDynamicPickup(pickup) and DestroyDynamicCP(cp))
        assert(NexusCountVisibleDynamicItems(id)==0)
        EngineLog("INDEX_CLEANUP")
    end
end
'''

class Peer:
    def __init__(self,stack,port,name,reliable):
        self.sock=stack.enter_context(socket.socket(socket.AF_INET,socket.SOCK_DGRAM))
        self.sock.settimeout(2);self.sock.connect(("127.0.0.1",port));self.seq=0;self.reliable=reliable
        challenge=self.exchange("HELLO "+name).split();assert challenge[:2]==["ME1","CHALLENGE"],challenge
        welcome=self.exchange("JOIN "+challenge[2]).split();assert welcome[:2]==["ME1","WELCOME"],welcome
        self.id=int(welcome[2]);self.token=welcome[3]
    def exchange(self,cmd):
        self.seq+=1
        prefix=f"ME2 {self.seq} " if self.reliable else "ME1 "
        self.sock.send((prefix+cmd).encode("ascii"));raw=self.sock.recv(1233).decode("ascii")
        assert len(raw)<=1232
        if self.reliable:
            assert raw.startswith(prefix),raw;raw=raw[len(prefix):]
        assert len(raw)<=1200,raw
        return raw
    def req(self,cmd,tail=""):
        return self.exchange(f"{cmd} {self.token}"+(" "+tail if tail else ""))
    def dynamic(self):
        out={};cursor=0
        while True:
            parts=self.req("DYNAMIC",str(cursor)).split(" | ")
            h=parts[0].split();assert h[:2]==["ME1","DYNAMIC"],parts
            for row in parts[1:]:
                fields=row.split();i=int(fields[0]);assert i not in out and i>cursor;out[i]=fields
            nxt=int(h[2])
            if not nxt:return out
            assert nxt>cursor;cursor=nxt

def run(folder,kind):
    folder.mkdir();src=folder/("test.pwn" if kind=="pawn" else "test.lua")
    src.write_text(PAWN if kind=="pawn" else LUA,encoding="ascii");script=src
    if kind=="pawn":
        script=src.with_suffix(".amx")
        r=subprocess.run([str(CC),str(src),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",
            f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-O2","-d1",f"-o{script}"],capture_output=True,text=True)
        assert r.returncode==0 and script.is_file() and "warning " not in r.stdout+r.stderr,r.stdout+r.stderr
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1",0));port=s.getsockname()[1]
    cfg=folder/"server.cfg"
    cfg.write_text(f"port={port}\n{kind}_script={script}\n"+(f"lua_library={os.environ['ENGINE_TEST_LUA_LIBRARY']}\n"
        if kind=="lua" and os.environ.get("ENGINE_TEST_LUA_LIBRARY") else ""))
    proc=subprocess.Popen([str(BIN),"--config",str(cfg),"--duration","5"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    lines=[]
    try:
        while True:
            line=proc.stdout.readline();lines.append(line);assert line,"".join(lines)
            if "[core] Ready." in line:break
        with contextlib.ExitStack() as stack:
            a=Peer(stack,port,"Alpha",True);b=Peer(stack,port,"Bravo",False)
            assert set(a.dynamic())==set(b.dynamic())=={2,5,6}
            assert a.req("COMMAND","/move")=="ME1 OK"
            time.sleep(.16)
            da,db=a.dynamic(),b.dynamic()
            assert set(da)=={1,2,3,4,5,6} and set(db)=={2,3,5,6},(da,db)
            assert da[1][5:8]==["-5","0","0"] and da[3][-1]=="e9f1",da
            # RC8 snapshots must use the same new index.
            scene=fetch_scene(a.exchange,a.token)
            dr={int(row[1]):row for row in scene.rows if row[0]=="D"}
            assert set(dr)==set(da) and dr[3][-1]=="e9f1",dr
            assert a.req("COMMAND","/hide")=="ME1 OK"
            time.sleep(.16)
            assert set(a.dynamic())==set(b.dynamic())=={2,5,6}
            assert a.req("COMMAND","/target")=="ME1 OK"
            assert set(a.dynamic())=={2,5,6} and set(b.dynamic())=={2,3,5,6}
            assert b.req("QUIT")=="ME1 BYE"
            assert a.req("COMMAND","/cleanup")=="ME1 OK"
            assert set(a.dynamic())=={5,6}
            assert a.req("QUIT")=="ME1 BYE"
        proc.wait(timeout=8);log="".join(lines)+proc.stdout.read()
        assert proc.returncode==0 and all(marker in log for marker in
          ("INDEX_INIT","INDEX_MOVE","INDEX_HIDE","INDEX_TARGET","INDEX_CLEANUP")),log
        assert log.count("INDEX_CP_ENTER")==1 and log.count("INDEX_CP_LEAVE")==1,log
        assert "Gamemode disabled" not in log and "runtime error" not in log.lower(),log
        print("PASS",kind,"seven nativas, cross-cell update, range band, scope, indexed snapshots, exact callbacks and disconnect cleanup")
    finally:
        if proc.poll() is None:proc.kill();proc.wait()

with tempfile.TemporaryDirectory() as tmp:
    for kind in ("pawn",) if os.environ.get("NEXUS_TEST_PAWN_ONLY")=="1" else ("pawn","lua"):
        run(Path(tmp)/kind,kind)
