#!/usr/bin/env python3
"""Real AMX and Lua execution, UDP streaming, validation, legacy-byte preservation."""
import os, socket, subprocess, sys, tempfile, time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
BIN,CC=map(lambda p:Path(p).resolve(),sys.argv[1:3])
PAWN=r'''
#include <nexus>
new car;
main(){}
public OnGameModeInit()
{
    car=CreateVehicle(400,0.0,0.0,0.0,0.0,1,2,1);
    assert(car==1 && NexusSetVehicleSeatCount(car,2) && !NexusSetVehicleSeatCount(car,9));
    new a,b,c,d,e,f,g;
    assert(GetVehicleParamsEx(car,a,b,c,d,e,f,g) && a==-1 && d==-1 && g==-1);
    assert(!SetVehicleParamsEx(car,1,1,0,2,0,0,0));
    assert(SetVehicleParamsEx(car,1,1,0,1,0,0,0));
    assert(GetVehicleParamsEx(car,a,b,c,d,e,f,g) && a==1 && b==1 && d==1 && e==0);
    new plate[33];plate[0]=233;plate[1]=241;
    assert(SetVehicleNumberPlate(car,plate));
    plate[0]=0;assert(GetVehicleNumberPlate(car,plate) && plate[0]==233 && plate[1]==241);
    assert(!SetVehicleVelocity(car,501.0,0.0,0.0));
    EngineLog("MOB_INIT");return 1;
}
public OnPlayerConnect(playerid)
{
    new weapon,ammo;
    assert(GetPlayerVehicleSeat(playerid)==-1 && GetPlayerState(playerid)==PLAYER_STATE_ONFOOT);
    assert(GivePlayerWeapon(playerid,22,10) && GivePlayerWeapon(playerid,23,15));
    assert(GetPlayerWeapon(playerid)==23 && GetWeaponSlot(23)==2 && GetWeaponSlot(19)==-1);
    assert(GivePlayerWeapon(playerid,23,5) && GivePlayerWeapon(playerid,5,3));
    assert(GetPlayerWeaponData(playerid,2,weapon,ammo) && weapon==23 && ammo==20);
    assert(GetPlayerWeaponData(playerid,1,weapon,ammo) && weapon==5 && ammo==3);
    assert(GetPlayerWeaponData(playerid,12,weapon,ammo) && weapon==0 && ammo==0);
    weapon=7;ammo=8;
    assert(!GetPlayerWeaponData(playerid,13,weapon,ammo) && weapon==7 && ammo==8);
    assert(!GivePlayerWeapon(playerid,19,10) && !SetPlayerSpecialAction(playerid,999));
    assert(SetPlayerSpecialAction(playerid,10) && GetPlayerSpecialAction(playerid)==10);
    EngineLog("MOB_WEAPONS");return 1;
}
public OnPlayerEnterVehicle(playerid,vehicleid,ispassenger)
{
    assert(vehicleid==car);
    if(ispassenger) {
        assert(GetPlayerVehicleSeat(playerid)==1 && GetPlayerState(playerid)==PLAYER_STATE_PASSENGER);
        assert(!NexusSetVehicleSeatCount(car,3));EngineLog("MOB_PASSENGER");
    } else {
        assert(GetPlayerVehicleSeat(playerid)==0 && GetPlayerState(playerid)==PLAYER_STATE_DRIVER);
        EngineLog("MOB_DRIVER");
    }
    return 1;
}
public OnPlayerCommandText(playerid,const cmdtext[])
{
    if(!strcmp(cmdtext,"/unlock")) assert(SetVehicleParamsEx(car,1,1,0,0,0,0,0));
    if(!strcmp(cmdtext,"/velocity")) {
        new Float:x,Float:y,Float:z;
        assert(SetVehicleVelocity(car,4.0,0.0,0.0) && GetVehicleVelocity(car,x,y,z) && x==4.0 && y==0.0 && z==0.0);
    }
    if(!strcmp(cmdtext,"/halt")) assert(SetVehicleVelocity(car,0.0,0.0,0.0));
    if(!strcmp(cmdtext,"/scriptseat")) assert(PutPlayerInVehicle(playerid,car,1) && GetPlayerVehicleSeat(playerid)==1);
    if(!strcmp(cmdtext,"/destroy")) assert(DestroyVehicle(car) && GetPlayerVehicleSeat(playerid)==-1);
    return 1;
}
'''
LUA=r'''
local car
function OnGameModeInit()
    car=CreateVehicle(400,0,0,0,0,1,2,1)
    assert(car==1 and NexusSetVehicleSeatCount(car,2) and not NexusSetVehicleSeatCount(car,9))
    local a,b,c,d,e,f,g=GetVehicleParamsEx(car);assert(a==-1 and d==-1 and g==-1)
    assert(not SetVehicleParamsEx(car,1,1,0,2,0,0,0) and SetVehicleParamsEx(car,1,1,0,1,0,0,0))
    a,b,c,d,e,f,g=GetVehicleParamsEx(car);assert(a==1 and b==1 and d==1 and e==0)
    local plate=string.char(233,241);assert(SetVehicleNumberPlate(car,plate) and GetVehicleNumberPlate(car)==plate)
    assert(not SetVehicleVelocity(car,501,0,0));EngineLog("MOB_INIT")
end
function OnPlayerConnect(id)
    assert(GetPlayerVehicleSeat(id)==-1 and GetPlayerState(id)==1)
    assert(GivePlayerWeapon(id,22,10) and GivePlayerWeapon(id,23,15))
    assert(GetPlayerWeapon(id)==23 and GetWeaponSlot(23)==2 and GetWeaponSlot(19)==-1)
    assert(GivePlayerWeapon(id,23,5) and GivePlayerWeapon(id,5,3))
    local w,a=GetPlayerWeaponData(id,2);assert(w==23 and a==20)
    w,a=GetPlayerWeaponData(id,1);assert(w==5 and a==3)
    w,a=GetPlayerWeaponData(id,12);assert(w==0 and a==0)
    assert(GetPlayerWeaponData(id,13)==nil and not GivePlayerWeapon(id,19,10))
    assert(not SetPlayerSpecialAction(id,999) and SetPlayerSpecialAction(id,10) and GetPlayerSpecialAction(id)==10)
    EngineLog("MOB_WEAPONS")
end
function OnPlayerEnterVehicle(id,v,passenger)
    assert(v==car)
    if passenger then
        assert(GetPlayerVehicleSeat(id)==1 and GetPlayerState(id)==3 and not NexusSetVehicleSeatCount(car,3))
        EngineLog("MOB_PASSENGER")
    else
        assert(GetPlayerVehicleSeat(id)==0 and GetPlayerState(id)==2);EngineLog("MOB_DRIVER")
    end
end
function OnPlayerCommandText(id,c)
    if c=="/unlock" then assert(SetVehicleParamsEx(car,1,1,0,0,0,0,0)) end
    if c=="/velocity" then
        assert(SetVehicleVelocity(car,4,0,0));local x,y,z=GetVehicleVelocity(car);assert(x==4 and y==0 and z==0)
    end
    if c=="/halt" then assert(SetVehicleVelocity(car,0,0,0)) end
    if c=="/scriptseat" then assert(PutPlayerInVehicle(id,car,1) and GetPlayerVehicleSeat(id)==1) end
    if c=="/destroy" then assert(DestroyVehicle(car) and GetPlayerVehicleSeat(id)==-1) end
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
    proc=subprocess.Popen([str(BIN),"--config",str(config),"--duration","6"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    lines=[]
    try:
        while True:
            line=proc.stdout.readline()
            assert line,"".join(lines)
            lines.append(line)
            if "[core] Ready." in line:break
        import contextlib
        with contextlib.ExitStack() as stack:
            def join(name):
                sock=stack.enter_context(socket.socket(socket.AF_INET,socket.SOCK_DGRAM))
                sock.settimeout(2);sock.connect(("127.0.0.1",port))
                challenge=ask(sock,"HELLO "+name).split()[2]
                resp=ask(sock,"JOIN "+challenge).split()
                assert resp[:2]==["ME1","WELCOME"],resp
                return sock,resp[3],int(resp[2])
            def req(client,cmd,tail=""):
                sock,token,_=client;return ask(sock,f"{cmd} {token}"+(" "+tail if tail else ""))
            a,b,c=(join(name) for name in ["Alpha","Bravo","Charlie"])
            assert req(a,"LOADOUT")=="ME1 LOADOUT 2 5:3 23:20"
            assert req(a,"VEHICLE","1").split()[-1]=="e9f1"
            assert req(a,"ENTER","1")=="ME1 ERR VEHICLE_UNAVAILABLE"
            assert req(a,"COMMAND","/unlock")=="ME1 OK"
            assert req(a,"ENTER","1 bad")=="ME1 ERR BAD_VEHICLE"
            assert req(a,"ENTER","1 0")=="ME1 OK"
            assert req(b,"ENTER","1 1")=="ME1 OK"
            assert req(c,"ENTER","1 1")=="ME1 ERR VEHICLE_UNAVAILABLE"
            assert req(c,"ENTER","1 2")=="ME1 ERR VEHICLE_UNAVAILABLE"
            assert req(a,"PLAYEREX",str(b[2]))==f"ME1 PLAYEREX {b[2]} 1 1 10"
            assert req(b,"POS","10 0 0")=="ME1 ERR BAD_POSITION"
            assert req(a,"POS","2 0 0")=="ME1 OK"
            def position(client):
                return tuple(map(float,req(client,"GETPOS").split()[2:]))
            assert position(a)==position(b)==(2,0,0)
            assert req(a,"COMMAND","/velocity")=="ME1 OK"
            time.sleep(.35)
            assert req(a,"COMMAND","/halt")=="ME1 OK"
            x=position(a)[0]
            assert 2.5<x<4.5 and position(a)==position(b),x
            assert req(b,"EXIT")=="ME1 OK"
            assert req(c,"COMMAND","/scriptseat")=="ME1 OK"
            assert req(a,"QUIT")=="ME1 BYE"
            # Passenger still occupies the vehicle and prevents vacancy respawn.
            time.sleep(1.15)
            assert req(c,"PLAYEREX",str(c[2]))==f"ME1 PLAYEREX {c[2]} 1 1 10"
            assert req(c,"VEHICLE","1").split()[7:9]==["-1",str(c[2])]
            assert position(c)[0]==x
            assert req(b,"ENTER","1 0")=="ME1 OK"
            assert req(b,"COMMAND","/destroy")=="ME1 OK"
            assert req(c,"PLAYEREX",str(c[2]))==f"ME1 PLAYEREX {c[2]} 0 -1 10"
            assert req(c,"VEHICLE","1")=="ME1 ERR NOT_VISIBLE"
            assert req(b,"QUIT")=="ME1 BYE" and req(c,"QUIT")=="ME1 BYE"
        proc.wait(timeout=8);out="".join(lines)+proc.stdout.read()
        assert proc.returncode==0 and all(x in out for x in ["MOB_INIT","MOB_WEAPONS","MOB_DRIVER","MOB_PASSENGER"]),out
        assert "Gamemode disabled" not in out and "runtime error" not in out.lower(),out
        print("PASS",kind,"multi-seat occupancy, lock, kinematics, slots, byte preservation, disconnect and destruction")
    finally:
        if proc.poll() is None:proc.kill();proc.wait()
with tempfile.TemporaryDirectory() as tmp:
    for k in ("pawn",) if os.environ.get("NEXUS_TEST_PAWN_ONLY")=="1" else ("pawn","lua"):run(Path(tmp)/k,k)
