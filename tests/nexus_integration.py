#!/usr/bin/env python3
"""Real AMX and Lua execution, UDP streaming, validation, legacy-byte preservation."""
import os, socket, subprocess, sys, tempfile, time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
BIN,CC=map(lambda p:Path(p).resolve(),sys.argv[1:3])
PAWN=r'''
#include <nexus>
new objectid, pickup, cp, Text3D:label;
main(){}
public OnGameModeInit()
{
    new integer, Float:decimal, text[32];
    assert(!sscanf("-42 3.25 words after", "ifs[32]",integer,decimal,text));
    assert(integer==-42 && decimal==3.25 && !strcmp(text,"words after"));
    integer=17;decimal=8.0;
    assert(sscanf("99 nope","if",integer,decimal) && integer==17 && decimal==8.0);
    assert(sscanf("2147483648","i",integer) && integer==17);
    assert(sscanf("one","s[2]",text));
    assert(sscanf("3","i{",integer) && integer==17);
    assert(sscanf("123","z",integer) && integer==17);
    assert(!sscanf("","I(7)S(default)[32]",integer,text) && integer==7 && !strcmp(text,"default"));
    assert(!sscanf("12,34","p<,>ii",integer,cp) && integer==12 && cp==34);
    assert(sscanf("12,,34","p<,>ii",integer,cp));
    new bytes[5];
    bytes[0]=233;bytes[1]=241;bytes[2]=0;
    assert(!sscanf(bytes,"s[32]",text) && text[0]==233 && text[1]==241 && text[2]==0);
    objectid=CreateDynamicObject(1234,10.0,0.0,0.0,0.0,0.0,0.0,0,-1,-1,50.0);
    pickup=CreateDynamicPickup(1240,1,8.0,0.0,0.0,0);
    cp=CreateDynamicCP(5.0,0.0,0.0,2.0,0);
    label=CreateDynamic3DTextLabel(bytes,0x11223344,0.0,0.0,0.0,25.0,65535,65535,0,1);
    assert(objectid==1 && pickup==2 && cp==3 && _:label==4);
    assert(CreateDynamicObject(0,0.0,0.0,0.0,0.0,0.0,0.0)==0);
    assert(CreateDynamicObject(1,0.0,0.0,0.0,0.0,0.0,0.0,-1,-1,-1,300.0,0.0,0)==0);
    assert(CreateDynamicCP(0.0,0.0,0.0,-2.0)==0);
    assert(!DestroyDynamicPickup(objectid) && IsValidDynamicObject(objectid));
    assert(SetDynamicObjectRot(objectid,1.0,2.0,3.0));
    new Float:x,Float:y,Float:z;
    assert(GetDynamicObjectRot(objectid,x,y,z) && x==1.0 && y==2.0 && z==3.0);
    for(new j=0;j<40;j++) assert(CreateDynamicObject(1234,0.0,0.0,0.0,0.0,0.0,0.0,0)>0);
    EngineLog("NEXUS_INIT_OK");
    return 1;
}
public OnPlayerConnect(playerid)
{
    new found;
    assert(!sscanf("alph","u",found) && found==playerid);
    assert(sscanf("missing","u",found));
    assert(Streamer_IsItemVisible(playerid,STREAMER_TYPE_OBJECT,objectid));
    assert(!Streamer_IsItemVisible(playerid,STREAMER_TYPE_3D_TEXT_LABEL,_:label));
    return 1;
}
public OnPlayerEnterDynamicCP(playerid,checkpointid)
{
    assert(checkpointid==cp && IsPlayerInDynamicCP(playerid,cp));
    EngineLog("CP_IN");return 1;
}
public OnPlayerLeaveDynamicCP(playerid,checkpointid)
{
    assert(checkpointid==cp && !IsPlayerInDynamicCP(playerid,cp));
    EngineLog("CP_OUT");return 1;
}
public OnPlayerPickUpDynamicPickup(playerid,pickupid)
{
    assert(pickupid==pickup && IsPlayerConnected(playerid));
    EngineLog("PICKUP_OK");return 1;
}
public OnPlayerCommandText(playerid, const cmdtext[])
{
    if(!strcmp(cmdtext,"/world")) SetPlayerVirtualWorld(playerid,1);
    return 1;
}
'''
LUA=r'''
local objectid,pickupid,cp,label
function OnGameModeInit()
    objectid=CreateDynamicObject(1234,10,0,0,0,0,0,0,-1,-1,50)
    pickupid=CreateDynamicPickup(1240,1,8,0,0,0)
    cp=CreateDynamicCP(5,0,0,2,0)
    label=CreateDynamic3DTextLabel(string.char(233,241),0x11223344,0,0,0,25,65535,65535,0,1)
    assert(objectid==1 and pickupid==2 and cp==3 and label==4)
    assert(CreateDynamicObject(0,0,0,0,0,0,0)==0 and CreateDynamicCP(0,0,0,-2)==0)
    assert(not DestroyDynamicPickup(objectid) and IsValidDynamicObject(objectid))
    assert(SetDynamicObjectRot(objectid,1,2,3))
    local x,y,z=GetDynamicObjectRot(objectid);assert(x==1 and y==2 and z==3)
    for j=1,40 do assert(CreateDynamicObject(1234,0,0,0,0,0,0,0)>0) end
    EngineLog("NEXUS_INIT_OK")
end
function OnPlayerConnect(id)
    assert(Streamer_IsItemVisible(id,0,objectid) and not Streamer_IsItemVisible(id,5,label))
end
function OnPlayerEnterDynamicCP(id,c)
    assert(c==cp and IsPlayerInDynamicCP(id,c));EngineLog("CP_IN")
end
function OnPlayerLeaveDynamicCP(id,c)
    assert(c==cp and not IsPlayerInDynamicCP(id,c));EngineLog("CP_OUT")
end
function OnPlayerPickUpDynamicPickup(id,p)
    assert(p==pickupid and IsPlayerConnected(id));EngineLog("PICKUP_OK")
end
function OnPlayerCommandText(id,c) if c=="/world" then SetPlayerVirtualWorld(id,1) end end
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
            cursor=0;ids=[];pages=0
            while True:
                raw=ask(s,f"DYNAMIC {token} {cursor}");parts=raw.split(" | ")
                nxt=int(parts[0].split()[2]);ids+= [int(r.split()[0]) for r in parts[1:]];pages+=1
                if not nxt:break
                assert nxt>cursor and pages<10;cursor=nxt
            assert ids==[1,2,3]+list(range(5,45)) and pages>1,ids
            assert ask(s,f"PICKUP {token} 2")=="ME1 ERR PICKUP"
            assert ask(s,f"POS {token} 5 0 0")=="ME1 OK";time.sleep(.15)
            assert ask(s,f"POS {token} 8 0 0")=="ME1 OK";time.sleep(.15)
            assert ask(s,f"PICKUP {token} 2")=="ME1 OK"
            assert ask(s,f"PICKUP {token} 2")=="ME1 ERR PICKUP"
            assert ask(s,f"POS {token} 0 0 0")=="ME1 OK"
            assert ask(s,f"COMMAND {token} /world")=="ME1 OK"
            raw=ask(s,f"DYNAMIC {token} 0").split(" | ")
            assert len(raw)==2 and raw[1].split()[0]=="4" and raw[1].split()[-1]=="e9f1",raw
            assert ask(s,f"DYNAMIC invalid 0")=="ME1 ERR SESSION"
            ask(s,f"QUIT {token}")
        proc.wait(timeout=6);out="".join(lines)+proc.stdout.read()
        assert proc.returncode==0 and all(x in out for x in ["NEXUS_INIT_OK","CP_IN","CP_OUT","PICKUP_OK"]),out
        assert "Gamemode disabled" not in out and "runtime error" not in out.lower(),out
        print("PASS",kind,"dynamic scene pagination, dimensions, callbacks, pickup validation, extended bytes")
    finally:
        if proc.poll() is None:proc.kill();proc.wait()
with tempfile.TemporaryDirectory() as tmp:
    for k in ("pawn",) if os.environ.get("NEXUS_TEST_PAWN_ONLY")=="1" else ("pawn","lua"):run(Path(tmp)/k,k)
