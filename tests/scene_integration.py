#!/usr/bin/env python3
"""Real AMX and Lua execution, UDP streaming, validation, legacy-byte preservation."""
import os, socket, subprocess, sys, tempfile, time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
BIN,CC=map(lambda p:Path(p).resolve(),sys.argv[1:3])
PAWN=r'''
#include <nexus>
new pickup,Text3D:label;
main(){}
public OnGameModeInit()
{
    pickup=CreatePickup(1240,1,8.0,0.0,0.0);
    new bytes[3];bytes[0]=233;bytes[1]=241;
    label=Create3DTextLabel("initial",0x11223344,0.0,0.0,0.0,25.0,0);
    assert(pickup>0 && _:label!=65535);
    assert(Update3DTextLabelText(label,0x55667788,bytes));
    assert(CreatePickup(0,1,0.0,0.0,0.0)==-1);
    assert(Create3DTextLabel("bad",0,0.0,0.0,0.0,30.0,0,1)==INVALID_3DTEXT_ID);
    assert(!DestroyDynamicPickup(pickup) && !DestroyDynamic3DTextLabel(label));
    EngineLog("SCENE_INIT");return 1;
}
public OnPlayerConnect(playerid)
{
    assert(SetPlayerCheckpoint(playerid,5.0,0.0,0.0,1.0));
    assert(!SetPlayerCheckpoint(playerid,5.0,0.0,0.0,-1.0));
    assert(SetPlayerMapIcon(playerid,9,3.0,4.0,0.0,12,0xAABBCCDD,MAPICON_GLOBAL));
    assert(SetPlayerMapIcon(playerid,0,2.0,3.0,0.0,5,0x11223344));
    assert(!SetPlayerMapIcon(playerid,100,0.0,0.0,0.0,0,0));
    assert(GameTextForAll("welcome",200,3));
    assert(GameTextForPlayer(playerid,"welcome",1200,3));
    return 1;
}
public OnPlayerEnterCheckpoint(playerid)
{
    assert(IsPlayerInCheckpoint(playerid));EngineLog("LEGACY_CP_IN");return 1;
}
public OnPlayerLeaveCheckpoint(playerid)
{
    assert(!IsPlayerInCheckpoint(playerid));EngineLog("LEGACY_CP_OUT");return 1;
}
public OnPlayerPickUpPickup(playerid,pickupid)
{
    assert(pickupid==pickup && IsPlayerConnected(playerid));EngineLog("STATIC_PICKUP");return 1;
}
public OnPlayerCommandText(playerid,const cmdtext[])
{
    if(!strcmp(cmdtext,"/clear")){
        assert(RemovePlayerMapIcon(playerid,0) && RemovePlayerMapIcon(playerid,9));
        assert(DisablePlayerCheckpoint(playerid));
        assert(DestroyPickup(pickup) && Delete3DTextLabel(label));
        assert(!DestroyPickup(pickup));
    }
    return 1;
}
'''
LUA=r'''
local pickup,label
function OnGameModeInit()
    pickup=CreatePickup(1240,1,8,0,0)
    label=Create3DTextLabel("initial",0x11223344,0,0,0,25,0)
    assert(pickup>0 and label~=65535 and Update3DTextLabelText(label,0x55667788,string.char(233,241)))
    assert(CreatePickup(0,1,0,0,0)==-1 and Create3DTextLabel("bad",0,0,0,0,30,0,1)==65535)
    assert(not DestroyDynamicPickup(pickup) and not DestroyDynamic3DTextLabel(label))
    EngineLog("SCENE_INIT")
end
function OnPlayerConnect(id)
    assert(SetPlayerCheckpoint(id,5,0,0,1) and not SetPlayerCheckpoint(id,5,0,0,-1))
    assert(SetPlayerMapIcon(id,9,3,4,0,12,0xAABBCCDD,1) and SetPlayerMapIcon(id,0,2,3,0,5,0x11223344))
    assert(not SetPlayerMapIcon(id,100,0,0,0,0,0))
    assert(GameTextForAll("welcome",200,3) and GameTextForPlayer(id,"welcome",1200,3))
end
function OnPlayerEnterCheckpoint(id) assert(IsPlayerInCheckpoint(id));EngineLog("LEGACY_CP_IN") end
function OnPlayerLeaveCheckpoint(id) assert(not IsPlayerInCheckpoint(id));EngineLog("LEGACY_CP_OUT") end
function OnPlayerPickUpPickup(id,p) assert(p==pickup and IsPlayerConnected(id));EngineLog("STATIC_PICKUP") end
function OnPlayerCommandText(id,c)
    if c=="/clear" then
        assert(RemovePlayerMapIcon(id,0) and RemovePlayerMapIcon(id,9) and DisablePlayerCheckpoint(id))
        assert(DestroyPickup(pickup) and Delete3DTextLabel(label) and not DestroyPickup(pickup))
    end
end
'''
def ask(sock,cmd):
    sock.send(("ME1 "+cmd).encode("ascii"));raw=sock.recv(1201)
    assert len(raw)<=1200,raw
    return raw.decode("ascii")
def run(folder,kind):
    folder.mkdir()
    path=folder/("test.pwn" if kind=="pawn" else "test.lua")
    path.write_text(PAWN if kind=="pawn" else LUA,encoding="ascii")
    script=path
    if kind=="pawn":
        script=path.with_suffix(".amx")
        r=subprocess.run([str(CC),str(path),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-O2","-d1",f"-o{script}"],capture_output=True,text=True)
        assert r.returncode==0 and script.exists(),r.stdout+r.stderr
        assert "warning " not in r.stdout+r.stderr,r.stdout+r.stderr
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1",0));port=s.getsockname()[1]
    config=folder/"server.cfg"
    config.write_text(f"port={port}\n{kind}_script={script}\n"+(f"lua_library={os.environ['ENGINE_TEST_LUA_LIBRARY']}\n" if kind=="lua" and os.environ.get("ENGINE_TEST_LUA_LIBRARY") else ""))
    proc=subprocess.Popen([str(BIN),"--config",str(config),"--duration","4"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    lines=[]
    try:
        while True:
            line=proc.stdout.readline()
            assert line,"".join(lines)
            lines.append(line)
            if "[core] Ready." in line:break
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
            s.settimeout(2);s.connect(("127.0.0.1",port))
            challenge=ask(s,"HELLO Alpha").split()[2];token=ask(s,"JOIN "+challenge).split()[3]
            raw=ask(s,f"DYNAMIC {token} 0").split(" | ")
            assert len(raw)==3 and raw[2].split()[-1]=="e9f1",raw
            assert ask(s,f"CHECKPOINT {token}")=="ME1 CHECKPOINT 5 0 0 1"
            assert ask(s,f"MAPICON {token} 0")=="ME1 MAPICON 10 0 2 3 0 5 287454020 0"
            assert ask(s,f"MAPICON {token} 10")=="ME1 MAPICON 0 9 3 4 0 12 2864434397 1"
            assert ask(s,f"MAPICON {token} 101")=="ME1 ERR BAD_CURSOR"
            gt=ask(s,f"GTEXT {token}").split()
            assert gt[:3]==["ME1","GTEXT","2"] and 0<int(gt[3])<=1200 and gt[4:]==["3","77656c636f6d65"],gt
            assert ask(s,f"PICKUP {token} 1")=="ME1 ERR PICKUP"
            assert ask(s,f"POS {token} 5 0 0")=="ME1 OK";time.sleep(.15)
            assert ask(s,f"POS {token} 8 0 0")=="ME1 OK";time.sleep(.15)
            assert ask(s,f"PICKUP {token} 1")=="ME1 OK"
            assert ask(s,f"PICKUP {token} 1")=="ME1 ERR PICKUP"
            time.sleep(1.1)
            assert ask(s,f"GTEXT {token}")=="ME1 GTEXT -"
            assert ask(s,f"COMMAND {token} /clear")=="ME1 OK"
            assert ask(s,f"CHECKPOINT {token}")=="ME1 CHECKPOINT -"
            assert ask(s,f"MAPICON {token} 0")=="ME1 MAPICON 0 -"
            assert ask(s,f"DYNAMIC {token} 0")=="ME1 DYNAMIC 0"
            ask(s,f"QUIT {token}")
        proc.wait(timeout=6);out="".join(lines)+proc.stdout.read()
        assert proc.returncode==0 and all(x in out for x in ["SCENE_INIT","LEGACY_CP_IN","LEGACY_CP_OUT","STATIC_PICKUP"]),out
        assert "Gamemode disabled" not in out and "runtime error" not in out.lower(),out
        print("PASS",kind,"classic scene, map icons, GameText expiry, checkpoints, pickup events, extended bytes")
    finally:
        if proc.poll() is None:proc.kill();proc.wait()
with tempfile.TemporaryDirectory() as tmp:
    for k in ("pawn",) if os.environ.get("NEXUS_TEST_PAWN_ONLY")=="1" else ("pawn","lua"):run(Path(tmp)/k,k)
