#!/usr/bin/env python3
"""Actual Pawn and Lua scripts: profile, combat, UI, SQL storage, and dual dispatch."""
import contextlib, os, socket, sqlite3, struct, subprocess, sys, tempfile, time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
BIN=Path(sys.argv[1]).resolve()
COMPILER=Path(sys.argv[2]).resolve()
LIB=os.environ.get("ENGINE_TEST_LUA_LIBRARY","")
PAWN=r'''
#include <engine>
#include <float>
main() {}
public OnGameModeInit()
{
    new buf[513];
    assert(StoreSet("init", "don't inject; DROP TABLE engine_kv;"));
    assert(StoreGet("init",buf,sizeof(buf)) && buf[0]=='d');
    assert(!StoreSet("invalid key","x"));
    assert(StoreDelete("init"));
    assert(!StoreGet("init",buf,sizeof(buf)));
    SetTimer("Pulse",100,false);
    return 1;
}
forward Pulse();
public Pulse() { EngineLog("PAWN_TIMER"); }
public OnPlayerConnect(playerid)
{
    new name[25], Float:health, Float:armour, Float:angle;
    GetPlayerName(playerid,name,sizeof(name));
    assert(EngineSetSpawn(playerid, 42, 0.0,0.0,0.0,90.0));
    assert(SpawnPlayer(playerid));
    assert(SetPlayerHealth(playerid,100.0) && SetPlayerArmour(playerid,25.0));
    assert(GetPlayerHealth(playerid,health) && health==100.0);
    assert(GetPlayerArmour(playerid,armour) && armour==25.0);
    assert(GetPlayerFacingAngle(playerid,angle) && angle==90.0);
    assert(!SetPlayerHealth(playerid,101.0));
    assert(SetPlayerSkin(playerid,42) && GetPlayerSkin(playerid)==42);
    assert(SetPlayerColor(playerid,0x11223344) && GetPlayerColor(playerid)==0x11223344);
    assert(SetPlayerScore(playerid,15) && GetPlayerScore(playerid)==15);
    assert(GivePlayerMoney(playerid,250) && GetPlayerMoney(playerid)==250);
    assert(GivePlayerWeapon(playerid,5,10) && SetPlayerArmedWeapon(playerid,5));
    assert(GetPlayerWeapon(playerid)==5 && GetPlayerAmmo(playerid)==10);
    assert(!GivePlayerWeapon(playerid,0,10));
    if(name[0]=='P') assert(SetPlayerVirtualWorld(playerid,10));
    assert(EngineMessage(playerid,"welcome"));
    assert(EngineShowDialog(playerid,7,"Test","Enter input"));
    assert(EngineSetHUD(playerid,0,0.1,0.2,"first"));
    assert(EngineSetHUD(playerid,65535,0.9,0.9,"last"));
    return 1;
}
public OnPlayerCommandText(playerid,const cmdtext[])
{
    if(cmdtext[1]=='f') assert(TogglePlayerControllable(playerid,false));
    if(cmdtext[1]=='u') assert(TogglePlayerControllable(playerid,true));
    if(cmdtext[1]=='h') assert(EngineRemoveHUD(playerid,0));
    if(cmdtext[1]=='r') assert(ResetPlayerMoney(playerid) && ResetPlayerWeapons(playerid));
    EngineLog("PAWN_COMMAND");
    return 1;
}
public OnEngineDialogResponse(playerid,dialogid,response,const inputtext[])
{
    assert(dialogid==7 && response==1 && inputtext[0]=='y');
    assert(EngineMessage(playerid,"confirmed"));
    EngineLog("PAWN_DIALOG");
    return 1;
}
public OnPlayerDamage(playerid,attackerid,Float:amount)
{
    assert(amount==25.0 && attackerid!=playerid);
    EngineLog("PAWN_DAMAGE");
    return 1;
}
public OnPlayerDeath(playerid,killerid,reason)
{
    assert(killerid!=playerid && !IsPlayerAlive(playerid) && reason==0);
    EngineLog("PAWN_DEATH");
    return 1;
}
public OnPlayerSpawn(playerid)
{
    assert(IsPlayerAlive(playerid));
    EngineLog("PAWN_SPAWN");
    return 1;
}
public OnPlayerSave(playerid)
{
    assert(IsPlayerConnected(playerid));
    assert(StoreSet("saved_pawn","yes"));
    return 1;
}
'''
LUA=r'''
function OnGameModeInit()
    assert(StoreSet("init", "don't inject; DROP TABLE engine_kv;"))
    assert(StoreGet("init")=="don't inject; DROP TABLE engine_kv;")
    assert(not StoreSet("invalid key","x"))
    assert(StoreDelete("init") and StoreGet("init")==nil)
    SetTimer("Pulse",100,false)
end
function Pulse() EngineLog("LUA_TIMER") end
function OnPlayerConnect(id,name)
    assert(EngineSetSpawn(id,42,0,0,0,90) and SpawnPlayer(id))
    assert(SetPlayerHealth(id,100) and SetPlayerArmour(id,25))
    assert(GetPlayerHealth(id)==100 and GetPlayerArmour(id)==25 and GetPlayerFacingAngle(id)==90)
    assert(not SetPlayerHealth(id,101))
    assert(SetPlayerSkin(id,42) and GetPlayerSkin(id)==42)
    assert(SetPlayerColor(id,0x11223344) and GetPlayerColor(id)==0x11223344)
    assert(SetPlayerScore(id,15) and GetPlayerScore(id)==15)
    assert(GivePlayerMoney(id,250) and GetPlayerMoney(id)==250)
    assert(GivePlayerWeapon(id,5,10) and SetPlayerArmedWeapon(id,5))
    assert(GetPlayerWeapon(id)==5 and GetPlayerAmmo(id)==10 and not GivePlayerWeapon(id,0,10))
    if name:sub(1,1)=="P" then assert(SetPlayerVirtualWorld(id,10)) end
    assert(EngineMessage(id,"welcome") and EngineShowDialog(id,7,"Test","Enter input"))
    assert(EngineSetHUD(id,0,0.1,0.2,"first") and EngineSetHUD(id,65535,0.9,0.9,"last"))
end
function OnPlayerCommandText(id,cmd)
    if cmd=="/freeze" then assert(TogglePlayerControllable(id,false))
    elseif cmd=="/unfreeze" then assert(TogglePlayerControllable(id,true))
    elseif cmd=="/hud" then assert(EngineRemoveHUD(id,0))
    elseif cmd=="/reset" then assert(ResetPlayerMoney(id) and ResetPlayerWeapons(id)) end
    EngineLog("LUA_COMMAND")
end
function OnEngineDialogResponse(id,dialog,response,text)
    assert(dialog==7 and response==1 and text=="yes")
    assert(EngineMessage(id,"confirmed"))
    EngineLog("LUA_DIALOG")
end
function OnPlayerDamage(id,attacker,amount)
    assert(amount==25 and attacker~=id)
    EngineLog("LUA_DAMAGE")
end
function OnPlayerDeath(id,killer)
    assert(killer~=id and not IsPlayerAlive(id));EngineLog("LUA_DEATH")
end
function OnPlayerSpawn(id) assert(IsPlayerAlive(id));EngineLog("LUA_SPAWN") end
function OnPlayerSave(id) assert(IsPlayerConnected(id) and StoreSet("saved_lua","yes")) end
'''
DUAL_LUA=r'''
function OnGameModeInit() SetTimer("DualPulse",100,false) end
function DualPulse() EngineLog("DUAL_TIMER") end
function OnPlayerConnect(id,name)
    assert(GetPlayerMoney(id)==250 and GetPlayerSkin(id)==42)
    EngineLog("DUAL_CONNECT")
end
function OnPlayerSave(id)
    assert(IsPlayerConnected(id) and StoreSet("saved_dual","yes"))
    EngineLog("DUAL_SAVE")
end
'''
RESTORE_LUA=r'''
function OnGameModeInit()
    assert(StoreGet("saved_lua")=="yes")
    assert(StoreGet("missing")==nil)
    assert(StoreSet("restart","ok"))
    EngineLog("RESTART_OK")
end
'''
def port():
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1",0));return s.getsockname()[1]
def sock(p):
    s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(2);s.connect(("127.0.0.1",p));return s
def ask(s,cmd):
    s.send(("ME1 "+cmd).encode("ascii"));r=s.recv(1201);assert len(r)<=1200;return r.decode("ascii")
def join(s,name):
    c=ask(s,"HELLO "+name).split();assert c[:2]==["ME1","CHALLENGE"],c
    r=ask(s,"JOIN "+c[2]).split();assert r[:2]==["ME1","WELCOME"],r
    return int(r[2]),r[3]
def compile_pawn(folder):
    p=folder/"test.pwn";amx=folder/"test.amx";p.write_text(PAWN)
    cmd=[str(COMPILER),str(p),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-d1","-O2",f"-o{amx}"]
    r=subprocess.run(cmd,capture_output=True,text=True,timeout=15);assert r.returncode==0 and amx.exists(),r.stdout+r.stderr
    return amx
def start(cfg,duration=7):
    proc=subprocess.Popen([str(BIN),"--config",str(cfg),"--duration",str(duration)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    lines=[]
    while True:
        line=proc.stdout.readline()
        if not line:
            proc.wait(timeout=3);raise AssertionError("Startup failed: "+"".join(lines))
        lines.append(line)
        if "[core] Ready." in line:return proc,lines
def finish(p,lines):
    p.wait(timeout=12);out="".join(lines)+p.stdout.read()
    assert p.returncode==0 and "Stopped cleanly" in out and "Gamemode disabled" not in out,out
    return out
def profile(s,t):
    out=ask(s,"PROFILE "+t).split();assert out[:2]==["ME1","PROFILE"];return [float(v) for v in out[2:]]
def exercise(folder,mode):
    folder.mkdir()
    cfg=folder/"config.cfg";db=folder/"store.db";p=port()
    scripts=""
    if mode in ("pawn","dual"):scripts+=f"pawn_script={compile_pawn(folder)}\n"
    if mode in ("lua","dual"):
        lua=folder/"test.lua";lua.write_text(LUA if mode=="lua" else DUAL_LUA)
        scripts+=f"lua_script={lua}\n"+(f"lua_library={LIB}\n" if LIB else "")
    if mode=="dual":scripts+="dual_scripting=true\n"
    cfg.write_text(f"port={p}\ntick_rate=40\nmax_players=4\ncombat=true\nlegacy_player_queries=true\nstorage_path={db}\n"+scripts)
    proc,lines=start(cfg)
    try:
        with contextlib.closing(sock(p)) as a,contextlib.closing(sock(p)) as b,contextlib.closing(sock(p)) as c:
            aid,at=join(a,"Alpha");bid,bt=join(b,"Beta");cid,ct=join(c,"Private")
            assert profile(a,at)==[100,25,42,90,250,15,0x11223344,1,1,5]
            with contextlib.closing(sock(p)) as query:
                for op in ("c","d"):
                    hdr=b"SAMP"+socket.inet_aton("127.0.0.1")+struct.pack("<H",p)+op.encode()
                    query.send(hdr);raw=query.recv(1201)
                    assert raw[:11]==hdr and struct.unpack_from("<H",raw,11)[0]==3
                    offset=13;names=[]
                    for expected_id in (aid,bid,cid):
                        if op=="d":assert raw[offset]==expected_id;offset+=1
                        n=raw[offset];offset+=1
                        names.append(raw[offset:offset+n].decode());offset+=n
                        assert struct.unpack_from("<I",raw,offset)[0]==15;offset+=4
                        if op=="d":assert struct.unpack_from("<I",raw,offset)[0]<5000;offset+=4
                    assert names==["Alpha","Beta","Private"] and offset==len(raw)

            assert ask(a,"LOADOUT "+at)=="ME1 LOADOUT 1 5:10"
            assert ask(a,f"DETAIL {at} {bid}").startswith("ME1 DETAIL ")
            assert ask(a,f"DETAIL {at} {cid}")=="ME1 ERR NOT_VISIBLE"
            ui=ask(a,"UI "+at+" 0 0").splitlines()
            assert ui[0]=="ME1 UI 65536 1",ui
            assert ui[1].startswith("D 7 1 ") and bytes.fromhex(ui[1].split()[3])==b"Test"
            assert ui[2].startswith("H 0 ") and ui[3]=="M 1 77656c636f6d65"
            assert "H 65535 " in ask(a,"UI "+at+" 65536 1")
            assert ask(a,"RESP "+at+" 2 1 yes")=="ME1 ERR DIALOG"
            assert ask(a,"RESP "+at+" 1 1 yes")=="ME1 OK"
            assert ask(a,"RESP "+at+" 1 1 yes")=="ME1 ERR DIALOG"
            assert "636f6e6669726d6564" in ask(a,"UI "+at+" 0 1")
            assert ask(a,"COMMAND "+at+" /hud")=="ME1 OK"
            assert "H 0 " not in ask(a,"UI "+at+" 0 2")
            assert ask(a,"COMMAND "+at+" /freeze")=="ME1 OK"
            assert ask(a,"POS "+at+" 2 0 0")=="ME1 ERR BAD_POSITION"
            assert ask(a,"COMMAND "+at+" /unfreeze")=="ME1 OK"
            assert ask(a,"POS "+at+" 1 0 0")=="ME1 OK"
            assert ask(a,"SELECT "+at+" 99")=="ME1 ERR WEAPON"
            assert ask(a,f"ATTACK {at} {cid}")=="ME1 ERR ATTACK"
            assert ask(a,f"ATTACK {at} {aid}")=="ME1 ERR ATTACK"
            assert ask(a,f"ATTACK {at} {bid}")=="ME1 OK"
            assert profile(b,bt)[:2]==[100,0]
            assert ask(a,f"ATTACK {at} {bid}")=="ME1 ERR ATTACK"
            for _ in range(4):
                time.sleep(.56);assert ask(a,f"ATTACK {at} {bid}")=="ME1 OK"
            assert profile(b,bt)[0]==0 and profile(b,bt)[7]==0
            assert ask(b,"POS "+bt+" 2 0 0")=="ME1 ERR BAD_POSITION"
            assert ask(b,"SPAWN "+bt)=="ME1 OK"
            assert profile(b,bt)[:2]==[100,0]
            assert ask(b,"SPAWN "+bt)=="ME1 ERR SPAWN"
            assert ask(a,"LOADOUT "+at)=="ME1 LOADOUT 1 5:5"
            assert ask(a,"COMMAND "+at+" /reset")=="ME1 OK"
            assert profile(a,at)[4]==0 and ask(a,"LOADOUT "+at)=="ME1 LOADOUT 0"
            for s,t in ((a,at),(b,bt),(c,ct)):assert ask(s,"QUIT "+t)=="ME1 BYE"
        out=finish(proc,lines)
        prefix="LUA" if mode=="lua" else "PAWN"
        for name in ("TIMER","COMMAND","DIALOG","DAMAGE","DEATH","SPAWN"):assert prefix+"_"+name in out,out
        if mode=="dual":
            for marker in ("DUAL_TIMER","DUAL_CONNECT","DUAL_SAVE"):assert marker in out,out
        with sqlite3.connect(db) as con:
            rows=dict(con.execute("SELECT k,v FROM engine_kv"))
            assert rows==({f"saved_{mode}":"yes"} if mode!="dual" else {"saved_pawn":"yes","saved_dual":"yes"}),rows
        print("PASS",mode,"profile, assets, damage/death/respawn, UI, commands, storage, independent timers",flush=True)
    finally:
        if proc.poll() is None:proc.kill();proc.wait()
    if mode=="lua":
        script=folder/"restore.lua";script.write_text(RESTORE_LUA)
        cfg.write_text(f"port={port()}\nstorage_path={db}\nlua_script={script}\n"+(f"lua_library={LIB}\n" if LIB else ""))
        proc,lines=start(cfg,1)
        try:
            assert "RESTART_OK" in finish(proc,lines)
            with sqlite3.connect(db) as con:assert con.execute("SELECT v FROM engine_kv WHERE k='restart'").fetchone()==("ok",)
            print("PASS database persistence after process restart",flush=True)
        finally:
            if proc.poll() is None:proc.kill();proc.wait()
with tempfile.TemporaryDirectory() as temp:
    folder=Path(temp)
    for mode in ("pawn",) if os.environ.get("NEXUS_TEST_PAWN_ONLY")=="1" else ("pawn","lua","dual"):exercise(folder/mode,mode)
