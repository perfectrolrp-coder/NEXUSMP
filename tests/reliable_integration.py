#!/usr/bin/env python3
"""ME2 stop-and-wait retransmission: idempotent join/commands, strict sequence and token."""
import socket, subprocess, sys, tempfile, time
from pathlib import Path
BIN,CC=map(lambda p:Path(p).resolve(),sys.argv[1:3])
ROOT=Path(__file__).resolve().parents[1]
PAWN=r'''
#include <nexus>
new calls;
main(){}
public OnPlayerConnect(playerid){SetPlayerScore(playerid,0);return 1;}
public OnPlayerCommandText(playerid,const cmdtext[]){
    if(!strcmp(cmdtext,"/score")){calls++;SetPlayerScore(playerid,calls);EngineLog("SCORE_COMMAND");}
    return 1;
}
'''
with tempfile.TemporaryDirectory() as d:
    root=Path(d);src=root/"test.pwn";amx=root/"test.amx";src.write_text(PAWN)
    r=subprocess.run([str(CC),str(src),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-d2",f"-o{amx}"],capture_output=True,text=True);assert r.returncode==0,r.stdout+r.stderr
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as temp:temp.bind(("127.0.0.1",0));port=temp.getsockname()[1]
    cfg=root/"server.cfg";cfg.write_text(f"port={port}\npawn_script={amx}\n")
    assert subprocess.run([str(BIN),"--config",str(cfg),"--check-config"],capture_output=True).returncode==0
    unsafe=root/"unsafe.cfg";unsafe.write_text("bind=0.0.0.0\n")
    assert subprocess.run([str(BIN),"--config",str(unsafe),"--check-config"],capture_output=True).returncode!=0
    unsafe.write_text("bind=0.0.0.0\nallow_remote_development=true\n")
    assert subprocess.run([str(BIN),"--config",str(unsafe),"--check-config"],capture_output=True).returncode==0
    proc=subprocess.Popen([str(BIN),"--config",str(cfg),"--duration","3"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    prefix=""
    try:
        while True:
            line=proc.stdout.readline();prefix+=line
            if not line:raise AssertionError(prefix)
            if "[core] Ready." in line:break
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
            s.settimeout(2);s.connect(("127.0.0.1",port))
            def ask(msg):
                s.send(msg.encode());return s.recv(1233).decode()
            def call(n,cmd):return ask(f"ME2 {n} {cmd}")
            hello=call(1,"HELLO Reliable");assert hello.startswith("ME2 1 ME1 CHALLENGE ")
            assert call(1,"HELLO Reliable")==hello
            assert call(1,"HELLO Different")=="ME2 1 ME1 ERR SEQUENCE"
            challenge=hello.split()[-1]
            joined=call(2,f"JOIN {challenge}");assert joined.startswith("ME2 2 ME1 WELCOME ")
            assert call(2,f"JOIN {challenge}")==joined
            token=joined.split()[-1]
            assert call(4,f"COMMAND {token} /score")=="ME2 4 ME1 ERR SEQUENCE"
            assert call(3,"COMMAND wrong /score")=="ME2 3 ME1 ERR SESSION"
            assert call(3,f"COMMAND {token} /score")=="ME2 3 ME1 OK"
            assert call(3,f"COMMAND {token} /score")=="ME2 3 ME1 OK"
            assert ask(f"ME1 COMMAND {token} /score")=="ME1 ERR USE_ME2"
            assert call(3,f"COMMAND {token} /different")=="ME2 3 ME1 ERR SEQUENCE"
            assert call(4,f"PING {token}")=="ME2 4 ME1 PONG"
            assert call(3,f"COMMAND {token} /score")=="ME2 3 ME1 ERR SEQUENCE"
            assert call(5,f"QUIT {token}")=="ME2 5 ME1 BYE"
            assert call(5,f"QUIT {token}")=="ME2 5 ME1 BYE"
            assert call(1,"HELLO Reliable").startswith("ME2 1 ME1 CHALLENGE ")
        log=prefix+proc.communicate(timeout=8)[0]
        assert proc.returncode==0 and log.count("SCORE_COMMAND")==1 and "Gamemode disabled" not in log,log
        print("PASS ME2: repeated join, command, quit; no double execution; sequence/token enforcement")
    finally:
        if proc.poll() is None:proc.kill();proc.wait()
