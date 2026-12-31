#!/usr/bin/env python3
"""Compile the host filterscript and test HTTP/UDP end-to-end using a mock host."""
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
        data=urllib.parse.urlencode(fields)
        con.request("POST","/event",body=data,headers={"Content-Type":"application/x-www-form-urlencoded"})
        r=con.getresponse();raw=r.read().decode();assert r.status==status,(r.status,status,raw)
        return raw
def sync_fields(key,gen,seq,slot=0,name="LegacyOne",after=0):
    return dict(key=key,boot=123,slot=slot,gen=gen,seq=seq,op="sync",name=name.encode().hex(),x="12.5",y="0",z="2",after=after)
with tempfile.TemporaryDirectory() as directory:
    d=Path(directory);udp=choose(socket.SOCK_DGRAM);http_port=choose(socket.SOCK_STREAM)
    setup=subprocess.run([sys.executable,str(ROOT/"bridge/prepare_gateway.py"),"--output",str(d/"private"),"--port",str(http_port),"--pawncc",str(COMPILER)],capture_output=True,text=True)
    assert setup.returncode==0,setup.stdout+setup.stderr
    assert (d/"private/engine_gateway.amx").stat().st_size>1000
    key=(d/"private/bridge.key").read_text().strip()
    script=d/"demo.pwn";script.write_text(r'''
#include <engine_compat>
main(){}
public OnPlayerConnect(playerid)
{
    SendClientMessage(playerid,-1,"HELLO HOST");
    EngineLog("BRIDGE_JOIN");
    return 1;
}
public OnPlayerText(playerid,const text[])
{
    assert(strlen(text)==120 && text[0]==233 && text[119]==241);
    SendClientMessage(playerid,0xAABBCCDD,text);
    EngineLog("BRIDGE_CHAT");return 0;
}
public OnPlayerCommandText(playerid,const cmdtext[])
{
    assert(!strcmp(cmdtext,"/status"));
    SendClientMessage(playerid,-1,"COMMAND RECEIVED");
    EngineLog("BRIDGE_COMMAND");return 1;
}
public OnPlayerPosition(playerid,Float:x,Float:y,Float:z)
{
    assert(x==12.5 && y==0.0 && z==2.0);
    EngineLog("BRIDGE_POSITION");return 1;
}
public OnPlayerDisconnect(playerid,reason){EngineLog("BRIDGE_LEAVE");return 1;}
''')
    amx=d/"demo.amx"
    r=subprocess.run([str(COMPILER),str(script),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-O2",f"-o{amx}"],capture_output=True,text=True)
    assert r.returncode==0,r.stdout+r.stderr
    cfg=d/"server.cfg";cfg.write_text(f"port={udp}\npawn_script={amx}\n")
    server,lines=start([str(BIN),"--config",str(cfg),"--duration","7"],"[core] Ready.")
    proxy=None
    try:
        proxy,starting=start([sys.executable,str(ROOT/"bridge/gateway.py"),"--key-file",str(d/"private/bridge.key"),"--port",str(http_port),"--engine-port",str(udp)],"Gateway ready")
        assert post(http_port,sync_fields("bad",1,1),403)=="ERR"
        out=post(http_port,sync_fields(key,1,1)).split()
        assert out[:3]==["OK","1","1"] and out[4]=="1" and bytes.fromhex(out[5])==b"HELLO HOST",out
        post(http_port,sync_fields(key,1,1),409) # replay
        basic=dict(key=key,boot=123,slot=0,gen=1)
        assert post(http_port,dict(basic,seq=2,op="chat",text=(bytes([233])+b"a"*118+bytes([241])).hex())).startswith("OK")
        assert post(http_port,dict(basic,seq=3,op="command",text=b"/status".hex())).startswith("OK")
        out=post(http_port,sync_fields(key,1,4,after=1)).split();assert bytes.fromhex(out[5])==bytes([233])+b"a"*118+bytes([241]) and out[4]=="2" and out[6]=="aabbccdd"
        out=post(http_port,sync_fields(key,1,5,after=2)).split();assert bytes.fromhex(out[5])==b"COMMAND RECEIVED" and out[4]=="3"
        assert post(http_port,dict(basic,seq=6,op="leave")).startswith("OK")
        post(http_port,sync_fields(key,1,7),409) # closed generation cannot rejoin
        assert post(http_port,sync_fields(key,2,1,after=0)).startswith("OK 2 1")
        post(http_port,sync_fields(key,1,8),409) # outdated boot/session slot
        post(http_port,dict(sync_fields(key,2,2),x="nan"),409)
        post(http_port,dict(key=key,boot=123,slot=0,gen=2,seq=3,op="leave"))
        server.wait(timeout=9);out="".join(lines)+server.stdout.read()
        assert server.returncode==0 and "Gamemode disabled" not in out,out
        for marker in ("BRIDGE_JOIN","BRIDGE_POSITION","BRIDGE_CHAT","BRIDGE_COMMAND","BRIDGE_LEAVE"):assert marker in out,out
        print("PASS compiled filterscript, mock HTTP host to real engine, two-way messages, reconnect and replay isolation")
    finally:
        for proc in (proxy,server):
            if proc and proc.poll() is None:proc.terminate();proc.wait(timeout=5)
