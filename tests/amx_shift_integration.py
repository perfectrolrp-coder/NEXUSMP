#!/usr/bin/env python3
"""Regression: full-width signed/unsigned cells and invalid dynamic shifts."""
import socket,subprocess,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
BIN,CC=map(lambda p:Path(p).resolve(),sys.argv[1:3])
PAWN=r'''
#include <nexus>
main(){}
stock Left(value,count){return value<<count;}
stock ArithmeticRight(value,count){return value>>count;}
stock LogicalRight(value,count){return value>>>count;}
stock ImmediateLeft(value){return value<<31;}
public OnPlayerConnect(playerid)
{
    assert(Left(1,31)==cellmin && ImmediateLeft(1)==cellmin);
    assert(Left(-1,4)==-16 && Left(-1,0)==-1);
    assert(ArithmeticRight(cellmin,31)==-1 && ArithmeticRight(-1,0)==-1);
    assert(LogicalRight(cellmin,31)==1 && LogicalRight(-1,1)==cellmax);
    assert(GivePlayerMoney(playerid,32));
    EngineLog("SHIFT_VALID");return 1;
}
public OnPlayerCommandText(playerid,const cmdtext[])
{
    new count=GetPlayerMoney(playerid),result;
    if(!strcmp(cmdtext,"/negative"))result=ArithmeticRight(-1,-count);
    else if(!strcmp(cmdtext,"/logical"))result=LogicalRight(-1,count);
    else result=Left(1,count);
    printf("INVALID_SHIFT_EXECUTED %d",result);
    return 1;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    folder=Path(tmp);src=folder/"test.pwn";amx=folder/"test.amx";src.write_text(PAWN,encoding="ascii")
    cmd=[str(CC),str(src),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-d2",f"-o{amx}"]
    r=subprocess.run(cmd,capture_output=True,text=True);assert r.returncode==0 and "warning " not in r.stdout+r.stderr,r.stdout+r.stderr
    for input_cmd in ("/left","/negative","/logical"):
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as r:r.bind(("127.0.0.1",0));port=r.getsockname()[1]
        cfg=folder/"server.cfg";cfg.write_text(f"port={port}\npawn_script={amx}\n")
        proc=subprocess.Popen([str(BIN),"--config",str(cfg),"--duration","1"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
        prefix=""
        try:
            while True:
                line=proc.stdout.readline();prefix+=line
                if not line:raise AssertionError(prefix)
                if "[core] Ready." in line:break
            with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
                sock.settimeout(2);sock.connect(("127.0.0.1",port))
                def ask(msg):sock.send(msg.encode());return sock.recv(1233).decode()
                challenge=ask("ME1 HELLO ShiftTest").split()[2]
                token=ask("ME1 JOIN "+challenge).split()[3]
                assert ask(f"ME1 COMMAND {token} {input_cmd}")=="ME1 OK"
                assert ask(f"ME1 PING {token}")=="ME1 PONG" # core stays alive
            proc.wait(timeout=3);out=prefix+proc.stdout.read()
            assert proc.returncode==0 and "SHIFT_VALID" in out and "AMX error 26" in out and "INVALID_SHIFT_EXECUTED" not in out and "runtime error:" not in out,out
        finally:
            if proc.poll() is None:proc.kill();proc.wait()
print("PASS valid cell bit patterns, invalid shift counts trapped by VM, server stays operational")
