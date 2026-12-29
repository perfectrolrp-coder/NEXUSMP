#!/usr/bin/env python3
"""Real NEXUS AMX/UDP + HTTP gateway, and actual host filterscript compilation.
Host HTTP calls are simulated; no GTA host or client is asserted.
"""
import contextlib,http.client,os,socket,subprocess,sys,tempfile,time,urllib.parse
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
BIN=Path(sys.argv[1]).resolve();COMPILER=Path(sys.argv[2]).resolve()
def choose(socktype):
    with socket.socket(socket.AF_INET,socktype) as s:s.bind(("127.0.0.1",0));return s.getsockname()[1]
def start(cmd,ready):
    p=subprocess.Popen(cmd,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    before=[]
    while True:
        line=p.stdout.readline()
        if not line:raise AssertionError("".join(before))
        before.append(line)
        if ready in line:return p,before
def post(port,fields,status=200):
    with contextlib.closing(http.client.HTTPConnection("127.0.0.1",port,timeout=3)) as con:
        con.request("POST","/event",body=urllib.parse.urlencode(fields),headers={"Content-Type":"application/x-www-form-urlencoded"})
        r=con.getresponse();raw=r.read().decode();assert r.status==status,(r.status,status,raw)
        return raw
def sync_fields(key,gen,seq,slot=0,name="LegacyOne",after=0,ui=1):
    return dict(key=key,boot=123,slot=slot,gen=gen,seq=seq,op="sync",name=name.encode().hex(),x="12.5",y="0",z="2",after=after,ui=ui)
def compile_script(p,extra=()):
    amx=p.with_suffix(".amx")
    cmd=[str(COMPILER),str(p),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-O2","-d1",f"-o{amx}",*extra]
    r=subprocess.run(cmd,capture_output=True,text=True)
    assert r.returncode==0 and amx.exists() and "warning " not in r.stdout+r.stderr,r.stdout+r.stderr
    return amx
def ui_flow(d):
    d.mkdir();udp=choose(socket.SOCK_DGRAM);port=choose(socket.SOCK_STREAM)
    setup=subprocess.run([sys.executable,str(ROOT/"bridge/prepare_gateway.py"),"--output",str(d/"private"),"--port",str(port),"--pawncc",str(COMPILER),"--ui"],capture_output=True,text=True)
    assert setup.returncode==0 and "warning " not in setup.stdout+setup.stderr,setup.stdout+setup.stderr
    assert (d/"private/engine_gateway.amx").stat().st_size>1000
    key=(d/"private/bridge.key").read_text().strip()
    script=d/"demo.pwn";script.write_text(r'''
#include <nexus>
main(){}
public OnPlayerConnect(playerid)
{
    new body[801],title[3];
    title[0]=233;title[1]=241;
    for(new i;i<700;i++)body[i]='A';
    body[350]=10;body[698]=9;body[699]=241;
    assert(ShowPlayerDialog(playerid,7,DIALOG_STYLE_INPUT,title,body,"OK","Cancel"));
    assert(GameTextForPlayer(playerid,title,60000,3));
    SendClientMessage(playerid,0xAABBCCDD,title);
    EngineLog("BRIDGE_UI_JOIN");return 1;
}
public OnDialogResponse(playerid,dialogid,response,listitem,const inputtext[])
{
    assert(listitem==-1);
    if(dialogid==7)
    {
        assert(response==1 && strlen(inputtext)==120 && inputtext[0]==233 && inputtext[119]==241);
        assert(ShowPlayerDialog(playerid,8,DIALOG_STYLE_INPUT,"Second","Type value","OK","Cancel"));
        EngineLog("DIALOG_EXTENDED_OK");
    }
    else if(dialogid==8)
    {
        assert(response==0 && !strlen(inputtext));
        EngineLog("DIALOG_CANCEL_OK");
    }
    else assert(dialogid==7 || dialogid==8);
    return 1;
}
public OnPlayerCommandText(playerid,const cmdtext[])
{
    if(!strcmp(cmdtext,"/password"))
        assert(ShowPlayerDialog(playerid,9,DIALOG_STYLE_PASSWORD,"Hidden","Sensitive","OK","Cancel"));
    if(!strcmp(cmdtext,"/large"))
    {
        new body[1501];for(new i;i<1500;i++)body[i]='B';
        assert(ShowPlayerDialog(playerid,10,DIALOG_STYLE_MSGBOX,"Large",body,"OK",""));
    }
    if(!strcmp(cmdtext,"/close"))assert(ShowPlayerDialog(playerid,-1,0,"","","",""));
    return 1;
}
''',encoding="ascii")
    amx=compile_script(script)
    cfg=d/"server.cfg";cfg.write_text(f"port={udp}\npawn_script={amx}\n")
    server,lines=start([str(BIN),"--config",str(cfg),"--duration","8"],"[core] Ready.")
    proxy=None
    try:
        # Gateway defaults to observation even if the host requests UI.
        cmd=[sys.executable,str(ROOT/"bridge/gateway.py"),"--key-file",str(d/"private/bridge.key"),"--port",str(port),"--engine-port",str(udp)]
        proxy,_=start(cmd,"Gateway ready")
        assert post(port,sync_fields(key,1,1),409)=="ERR"
        proxy.terminate();proxy.wait(timeout=5)
        proxy,_=start(cmd+["--ui"],"Gateway ready")
        basic=dict(key=key,boot=123,slot=0,gen=1)
        reply=post(port,sync_fields(key,1,1)).split()
        assert reply[:8]==["OKUI","1","1","0","1","1","e9f1","aabbccdd"],reply
        assert reply[8:14]==["1","7","1","e9f1","4f4b","43616e63656c"],reply
        body=bytes.fromhex(reply[14]);assert len(body)==700 and body[350]==10 and body[698:]==bytes([9,241]),body
        assert reply[15]=="1" and int(reply[16])>0 and reply[17:]==["3","e9f1"],reply
        dialog=dict(basic,op="dialog",epoch=1,serial=1,accepted=1,listitem=-1,text=(bytes([233])+b"a"*118+bytes([241])).hex())
        post(port,dict(dialog,seq=2,epoch=2),409) # generation is valid, epoch is not
        post(port,dict(dialog,seq=2,serial=2),409) # undisplayed serial
        assert post(port,dict(dialog,seq=2)).startswith("OK")
        post(port,dict(dialog,seq=2),409)
        post(port,dict(dialog,seq=3),409) # previous serial is no longer exposed
        reply=post(port,sync_fields(key,1,3,after=1)).split()
        assert reply[:8]==["OKUI","1","3","0","1","0","-","ffffffff"],reply
        assert reply[8:11]==["2","8","1"]
        assert post(port,dict(dialog,seq=4,serial=2,accepted=0,text="-")).startswith("OK")
        reply=post(port,sync_fields(key,1,5,after=1)).split()
        assert reply[8:15]==["0","0","0","-","-","-","-"],reply
        post(port,dict(basic,seq=6,op="command",text=b"/password".hex()))
        reply=post(port,sync_fields(key,1,7,after=1)).split()
        assert reply[8:15]==["0","0","0","-","-","-","-"] and "53656e736974697665" not in reply,reply
        post(port,dict(dialog,seq=8,serial=3,text="01"),409)
        post(port,dict(basic,seq=8,op="command",text=b"/large".hex()))
        reply=post(port,sync_fields(key,1,9,after=1)).split()
        assert reply[8:15]==["0","0","0","-","-","-","-"],reply
        assert post(port,dict(basic,seq=10,op="leave")).startswith("OK")
        post(port,dict(dialog,seq=11),409)
        # New generation cleanly resets bridge epoch and native dialog serial.
        reply=post(port,sync_fields(key,2,1,after=0)).split()
        assert reply[1:5]==["2","1","0","1"] and reply[8:11]==["1","7","1"]
        post(port,dict(dialog,seq=12),409)
        post(port,dict(basic,gen=2,seq=2,op="leave"))
        server.wait(timeout=10);out="".join(lines)+server.stdout.read()
        assert server.returncode==0 and "Gamemode disabled" not in out,out
        assert out.count("DIALOG_EXTENDED_OK")==1 and out.count("DIALOG_CANCEL_OK")==1,out
        print("PASS opted-in UI bridge, multipage dialog, extended input bytes, cancel, password/oversize filtering and epoch checks")
    finally:
        for proc in (proxy,server):
            if proc and proc.poll() is None:proc.terminate();proc.wait(timeout=5)

def lua_flow(d):
    library=os.environ.get("ENGINE_TEST_LUA_LIBRARY")
    if not library:
        print("SKIP Lua bridge-specific scenario (library path unset)")
        return
    d.mkdir();udp=choose(socket.SOCK_DGRAM);port=choose(socket.SOCK_STREAM)
    key="a"*64
    (d/"bridge.key").write_text(key+"\n")
    script=d/"demo.lua";script.write_text(r'''
function OnPlayerConnect(id)
    assert(ShowPlayerDialog(id,31,1,"Lua",string.char(233,241),"OK","Cancel"))
    assert(GameTextForPlayer(id,"Lua",60000,3))
end
function OnDialogResponse(id,d,response,item,text)
    assert(d==31 and response==1 and item==-1 and text==string.char(233,241))
    EngineLog("LUA_BRIDGE_UI_OK")
end
''',encoding="ascii")
    cfg=d/"server.cfg";cfg.write_text(f"port={udp}\nlua_script={script}\nlua_library={library}\n")
    server,lines=start([str(BIN),"--config",str(cfg),"--duration","3"],"[core] Ready.")
    proxy=None
    try:
        proxy,_=start([sys.executable,str(ROOT/"bridge/gateway.py"),"--ui","--key-file",str(d/"bridge.key"),"--port",str(port),"--engine-port",str(udp)],"Gateway ready")
        reply=post(port,sync_fields(key,1,1)).split()
        assert reply[8:15]==["1","31","1","4c7561","4f4b","43616e63656c","e9f1"] and reply[-1]=="4c7561",reply
        basic=dict(key=key,boot=123,slot=0,gen=1)
        assert post(port,dict(basic,op="dialog",seq=2,epoch=1,serial=1,accepted=1,listitem=-1,text="e9f1")).startswith("OK")
        reply=post(port,sync_fields(key,1,3)).split();assert reply[8:15]==["0","0","0","-","-","-","-"],reply
        post(port,dict(basic,seq=4,op="leave"))
        server.wait(timeout=5);out="".join(lines)+server.stdout.read()
        assert server.returncode==0 and "LUA_BRIDGE_UI_OK" in out and "Gamemode disabled" not in out,out
        print("PASS Lua UI dialog and GameText through the same gateway, extended input intact")
    finally:
        for proc in (proxy,server):
            if proc and proc.poll() is None:proc.terminate();proc.wait(timeout=5)

def pawn_host(d):
    """Compile the actual filterscript into a test AMX with mock HTTP transport.
    Every other native runs in NEXUS, including real dialog/message/GameText APIs.
    """
    d.mkdir();(d/"gateway_config.inc").write_text('#define BRIDGE_KEY "test-key"\n#define BRIDGE_URL "127.0.0.1:8765/event"\n#define BRIDGE_UI 1\n')
    script=d/"host.pwn"
    script.write_text(r'''
#include <nexus>
#define BRIDGE_TEST_HOST
native random(max);
forward OnFilterScriptInit();
forward OnFilterScriptExit();
new requestBody[768],requests;
stock HTTP(index,method,const url[],const data[],const callback[])
{
    assert(index==0 && method==2 && strlen(url)>0 && !strcmp(callback,"OnEngineBridgeHTTP"));
    format(requestBody,sizeof requestBody,"%s",data);requests++;return 1;
}
#include <engine_gateway.pwn>
new testTimer;
main(){}
public OnGameModeInit()
{
    boot=123;
    testTimer=SetTimer("TestHost",50,true);
    return 1;
}
forward TestHost();
public TestHost()
{
    if(!IsPlayerConnected(0))return 1;
    KillTimer(testTimer);
    assert(generation[0]==1);
    sequence[0]=6;
    OnEngineBridgeHTTP(0,200,"OKUI 1 1 0 1 1 e9f1 aabbccdd 1 7 2 54 4f4b - 4109420a43 1 3000 3 476f");
    assert(uiEpoch[0]==1 && bridgeDialogId[0]==30000 && lastGameText[0]==1 && shownSeq[0]==1);
    OnEngineBridgeHTTP(0,200,"OKUI 1 2 0 1 1 e9f1 aabbccdd 1 7 2 54 4f4b - 4109420a43 1 2900 3 476f");
    assert(bridgeDialogId[0]==30000 && nextDialogId[0]==30001);
    OnEngineBridgeHTTP(0,200,"OKUI 1 3 0 1 0 - ffffffff 2 7 3 54 4f4b - 43 0 0 0 -");
    assert(lastUISeq[0]==2 && bridgeDialogId[0]==30000);
    assert(!OnDialogResponse(0,100,1,0,"host unrelated") && requests==0);
    assert(OnDialogResponse(0,30001,1,0,"stale") && requests==0);
    new bytes[3];bytes[0]=233;bytes[1]=241;
    assert(OnDialogResponse(0,30000,1,1,bytes) && requests==1 && pendingDialogSeq[0]==7);
    assert(strfind(requestBody,"&op=dialog&epoch=1&serial=1&accepted=1&listitem=1&text=e9f1")>=0);
    OnEngineBridgeHTTP(0,200,"OKUI 1 6 0 1 0 - ffffffff 2 8 1 54 4f4b - 43 0 0 0 -");
    assert(!bridgeDialogId[0] && pendingDialogSeq[0]==7);
    OnEngineBridgeHTTP(0,200,"OK 1 7 0 0 -");
    assert(!pendingDialogSeq[0]);
    sequence[0]=8;
    OnEngineBridgeHTTP(0,200,"OKUI 1 8 0 2 0 - ffffffff 1 8 1 54 4f4b - 43 1 3000 3 476f");
    assert(uiEpoch[0]==2 && bridgeDialogId[0]==30001);
    assert(OnDialogResponse(0,30000,1,0,"old") && requests==1);
    sequence[0]=9;
    OnEngineBridgeHTTP(0,200,"OKUI 1 9 0 2 0 - ffffffff 0 0 0 - - - - 0 0 0 -");
    assert(!bridgeDialogId[0] && !bridgeDialogSerial[0]);
    EngineLog("PAWN_HOST_UI_OK");return 1;
}
''',encoding="ascii")
    amx=compile_script(script,[f"-i{ROOT/'bridge'}",f"-i{d}"])
    udp=choose(socket.SOCK_DGRAM)
    cfg=d/"server.cfg";cfg.write_text(f"port={udp}\npawn_script={amx}\n")
    server,lines=start([str(BIN),"--config",str(cfg),"--duration","2"],"[core] Ready.")
    try:
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
            sock.settimeout(2);sock.connect(("127.0.0.1",udp))
            sock.send(b"ME1 HELLO TestHost");challenge=sock.recv(1200).decode().split()[2]
            sock.send(("ME1 JOIN "+challenge).encode());assert b"ME1 WELCOME" in sock.recv(1200)
            time.sleep(.5)
        server.wait(timeout=4);out="".join(lines)+server.stdout.read()
        assert server.returncode==0 and "PAWN_HOST_UI_OK" in out and "Gamemode disabled" not in out,out
        print("PASS real Pawn filterscript parser, dialog ownership, old HTTP responses, epoch and extended bytes in mock host")
    finally:
        if server.poll() is None:server.kill();server.wait()
with tempfile.TemporaryDirectory() as folder:
    d=Path(folder);ui_flow(d/"gateway");pawn_host(d/"host");lua_flow(d/"lua")
