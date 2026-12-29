#!/usr/bin/env python3
"""Compile real Pawn and exercise compatible subset plus original ME1 wire."""
import contextlib,os,socket,subprocess,sys,tempfile,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
BIN=Path(sys.argv[1]).resolve();CC=Path(sys.argv[2]).resolve()
PAWN=r'''
#include <engine_compat>
new PlayerText:draws[MAX_PLAYERS];
main(){}
public OnGameModeInit()
{
    new text[128],tmp[32],n=12,Float:ratio=2.5, source[]="saved";
    assert(format(text,sizeof text,"%04d %s %.2f %% %X",n,source,ratio,255)>0);
    printf("FORMAT:%s",text);
    assert(!strcmp(text,"0012 saved 2.50 % FF"));
    assert(strlen("hello")==5 && !strcmp("HELLO","hello",true));
    assert(strfind("abcdef","cd")==2);
    assert(strmid(tmp,"abcdef",1,4,sizeof tmp)==3 && !strcmp(tmp,"bcd"));
    assert(strcat(tmp,"ef",sizeof tmp)==5 && !strcmp(tmp,"bcdef"));
    assert(strval("-123")==-123);
    valstr(tmp,-456);assert(!strcmp(tmp,"-456"));
    assert(SetTimerEx("TimerCheck",100,false,"ifs",n,ratio,source)>0);
    n=999;ratio=0.0;source[0]='x';
    assert(SetTimerEx("TimerCheck",100,false,"a",n)==0);
    new h,m,s;assert(gettime(h,m,s)>0 && h>=0 && h<24);
    new year,month,day;assert(getdate(year,month,day)>0 && month>=1 && month<=12);
    new v=CreateVehicle(123,10.0,0.0,0.0,90.0,1,2,1,false);
    assert(v>0 && GetVehicleModel(v)==123);
    assert(SetVehicleHealth(v,500.0) && ChangeVehicleColor(v,3,4));
    new Float:hp;
    assert(GetVehicleHealth(v,hp) && hp==500.0);
    assert(SetVehiclePos(v,20.0,0.0,0.0));
    assert(SetVehicleToRespawn(v) && GetVehicleHealth(v,hp) && hp==1000.0);
    return 1;
}
forward TimerCheck(value,Float:ratio,const msg[]);
public TimerCheck(value,Float:ratio,const msg[])
{
    assert(value==12 && ratio==2.5 && !strcmp(msg,"saved"));
    EngineLog("TIMEREX_OK");return 1;
}
public OnPlayerConnect(playerid)
{
    assert(GetPlayerState(playerid)==PLAYER_STATE_ONFOOT);
    assert(!IsPlayerInAnyVehicle(playerid)&&!IsPlayerNPC(playerid));
    assert(IsPlayerInRangeOfPoint(playerid,10.0,0.0,0.0,0.0));
    assert(GetPlayerDistanceFromPoint(playerid,3.0,4.0,0.0)==5.0);
    assert(SendClientMessage(playerid,0x12345678,"100% ready"));
    assert(SendClientMessage(playerid,0x87654321,"Welcome %d",playerid));
    draws[playerid]=CreatePlayerTextDraw(playerid,10.0,20.0,"Initial");
    assert(draws[playerid]!=INVALID_PLAYER_TEXT_DRAW);
    assert(PlayerTextDrawSetString(playerid,draws[playerid],"Cash: %d",50));
    assert(PlayerTextDrawColor(playerid,draws[playerid],0xAABBCCDD));
    assert(PlayerTextDrawLetterSize(playerid,draws[playerid],0.5,1.5));
    assert(PlayerTextDrawShow(playerid,draws[playerid]));
    assert(ShowPlayerDialog(playerid,9,DIALOG_STYLE_TABLIST_HEADERS,"Choose","Name\tPrice\nA\t10\nB\t20","OK","Cancel"));
    assert(GetPlayerDialogID(playerid)==9);
    return 1;
}
public OnDialogResponse(playerid,dialogid,response,listitem,const inputtext[])
{
    assert(dialogid==9 && response==1 && listitem==1 && !strcmp(inputtext,"B"));
    assert(GetPlayerDialogID(playerid)==-1);
    assert(PlayerTextDrawHide(playerid,draws[playerid]));
    assert(PlayerTextDrawDestroy(playerid,draws[playerid]));
    assert(!PlayerTextDrawShow(playerid,draws[playerid]));
    EngineLog("DIALOG_OK");
    return 1;
}
'''
LUA=r'''
function OnGameModeInit()
    local v=CreateVehicle(123,10,0,0,90,1,2,1,false)
    assert(v>0 and GetVehicleModel(v)==123 and SetVehicleHealth(v,500) and GetVehicleHealth(v)==500)
    assert(SetVehiclePos(v,20,0,0) and SetVehicleToRespawn(v) and GetVehicleHealth(v)==1000)
end
function OnPlayerConnect(id,name)
    assert(GetPlayerState(id)==1 and not IsPlayerInAnyVehicle(id) and not IsPlayerNPC(id))
    assert(IsPlayerInRangeOfPoint(id,10,0,0,0) and GetPlayerDistanceFromPoint(id,3,4,0)==5)
    assert(SendClientMessage(id,0x12345678,"100% ready"))
    assert(SendClientMessage(id,0x87654321,"Welcome "..id))
    local t=CreatePlayerTextDraw(id,10,20,"Initial")
    assert(t==0 and PlayerTextDrawSetString(id,t,"Cash: 50"))
    assert(PlayerTextDrawColor(id,t,0xAABBCCDD) and PlayerTextDrawLetterSize(id,t,0.5,1.5))
    assert(PlayerTextDrawShow(id,t))
    assert(ShowPlayerDialog(id,9,5,"Choose","Name\tPrice\nA\t10\nB\t20","OK","Cancel"))
    assert(GetPlayerDialogID(id)==9)
end
function OnDialogResponse(id,d,r,item,text)
    assert(d==9 and r==1 and item==1 and text=="B" and GetPlayerDialogID(id)==-1)
    assert(PlayerTextDrawHide(id,0) and PlayerTextDrawDestroy(id,0) and not PlayerTextDrawShow(id,0))
    EngineLog("DIALOG_OK")
end
'''
def choose_port():
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:s.bind(("127.0.0.1",0));return s.getsockname()[1]
def ask(s,q):
    s.send(("ME1 "+q).encode());raw=s.recv(1201);assert len(raw)<=1200;return raw.decode()
def run(folder,kind):
    folder.mkdir()
    if kind=="pawn":
        src=folder/"test.pwn";src.write_text(PAWN);script=folder/"test.amx"
        r=subprocess.run([str(CC),str(src),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-O2","-d1",f"-o{script}"],capture_output=True,text=True)
        assert r.returncode==0 and script.exists(),r.stdout+r.stderr
    else:
        script=folder/"test.lua";script.write_text(LUA)
    p=choose_port();cfg=folder/"server.cfg";cfg.write_text(f"port={p}\n{kind}_script={script}\n"+(f"lua_library={os.environ['ENGINE_TEST_LUA_LIBRARY']}\n" if kind=="lua" and os.environ.get("ENGINE_TEST_LUA_LIBRARY") else ""))
    proc=subprocess.Popen([str(BIN),"--config",str(cfg),"--duration","5"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    lines=[]
    try:
        while True:
            line=proc.stdout.readline();assert line,"".join(lines)
            lines.append(line)
            if "[core] Ready." in line:break
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
            s.settimeout(2);s.connect(("127.0.0.1",p))
            ch=ask(s,"HELLO Alpha").split();token=ask(s,"JOIN "+ch[2]).split()[3]
            ui=ask(s,f"UI {token} 0 0").splitlines()
            assert any(x.startswith("M 1 31303025207265616479 305419896") for x in ui),ui
            dialog=ask(s,f"LDIALOG {token} 0").split()
            assert dialog[:6]==["ME1","LDIALOG","9","1","5","0"],dialog
            assert bytes.fromhex(dialog[-1]).decode()=="Name\tPrice\nA\t10\nB\t20"
            td=ask(s,f"PTD {token} 0").split();assert td[:4]==["ME1","PTD","0","0"] and td[4:8]==["10","20","0.5","1.5"] and bytes.fromhex(td[-1]).decode()=="Cash: 50",td
            assert ask(s,f"DRESP {token} 1 1 2 bad")=="ME1 ERR DIALOG"
            assert ask(s,f"DRESP {token} 2 1 1 B")=="ME1 ERR DIALOG"
            assert ask(s,f"DRESP {token} 1 1 1 B")=="ME1 OK"
            assert ask(s,f"DRESP {token} 1 1 1 B")=="ME1 ERR DIALOG"
            assert ask(s,f"LDIALOG {token} 0")=="ME1 LDIALOG -"
            assert ask(s,f"PTD {token} 0")=="ME1 PTD 0 -"
            ask(s,f"QUIT {token}")
        proc.wait(timeout=7);out="".join(lines)+proc.stdout.read()
        assert proc.returncode==0 and "Gamemode disabled" not in out and "DIALOG_OK" in out,out
        if kind=="pawn":assert "TIMEREX_OK" in out and "FORMAT:0012 saved 2.50 % FF" in out,out
        print("PASS",kind,"legacy dialogs, colored messages, player textdraw state, queries"+(", formatting, strings, copied TimerEx arguments" if kind=="pawn" else ""))
    finally:
        if proc.poll() is None:proc.kill();proc.wait()
with tempfile.TemporaryDirectory() as d:
    for kind in ("pawn",) if os.environ.get("NEXUS_TEST_PAWN_ONLY")=="1" else ("pawn","lua"):run(Path(d)/kind,kind)
