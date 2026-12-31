"""Native NL-MP plus legacy peers: proximity rules, script veto, scene and movement."""
import pathlib
import subprocess
import sys
import tempfile
import threading
import time
from legacy_handshake_integration import free_port, open_socket, quiet
from legacy_chat_integration import Peer, HOST, WHITE, BLUE
from legacy_init_integration import stop

ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"clients/nl-mp"))
from session import ClientSession
PAWN=r'''
#include <engine_compat>
main(){}
public OnGameModeInit(){
    CreateObject(1257,1265.0,-1563.6696,13.6910,0.0,0.0,0.0);
    CreateVehicle(400,1267.0,-1563.6696,13.6910,0.0,1,1);
    return 1;
}
public OnPlayerConnect(playerid){
    EngineSetSpawn(playerid,188,1263.2261,-1563.6696,13.6910,90.0);
    SpawnPlayer(playerid);
    EngineMessage(playerid,"Welcome");
    return 1;
}
public OnPlayerSpawn(playerid){
    SendClientMessage(playerid,0x11aa22ff,"Spawned");
    return 1;
}
public OnPlayerText(playerid,const text[]){
    if(text[0]=='!'){
        SendClientMessage(playerid,0x3344ffff,"Private");
        return 0;
    }
    return 1;
}
public OnPlayerCommandText(playerid,const cmdtext[]){
    if(!strcmp(cmdtext,"/world")){SetPlayerVirtualWorld(playerid,1);return 1;}
    if(!strcmp(cmdtext,"/interior")){SetPlayerInterior(playerid,1);return 1;}
    if(!strcmp(cmdtext,"/reset")){SetPlayerInterior(playerid,0);SetPlayerVirtualWorld(playerid,0);return 1;}
    if(!strcmp(cmdtext,"/all")){SendClientMessageToAll(0x3344ffff,"Everyone");return 1;}
    return 0;
}
'''

def run_case(cfg, amx, auto):
    port=free_port()
    cfg.write_text(f"port={port}\nhostname={HOST}\ntimeout_seconds=30\n"
                   "legacy_handshake=true\nlegacy_auth=true\nlegacy_join=true\nlegacy_init=true\nlegacy_spawn=true\n"
                   f"pawn_script={amx}\nchat_radius=20\nchat_auto_broadcast={'true' if auto else 'false'}\n")
    p=subprocess.Popen([sys.argv[1],"--config",str(cfg),"--duration","45"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    initial=[]
    for line in p.stdout:
        initial.append(line)
        if "[core] Ready." in line:break
    else:raise AssertionError("".join(initial))
    output=[];reader=threading.Thread(target=lambda:output.extend(p.stdout),daemon=True);reader.start()
    a=b=None
    try:
        a=ClientSession("127.0.0.1",port,"NLAlpha")
        b=ClientSession("127.0.0.1",port,"NLBravo")
        a.messages();b.messages()
        x,y,z=a.position()
        assert abs(x-1263.2261)<.01
        assert {r[0] for r in a.scene().rows}>={"P","O","V"}
        if not auto:
            a.send_text("blocked default")
            assert not a.messages() and not b.messages()
            a.send_text("!veto");assert [m[1] for m in a.messages()]==["Private"]
            a.send_text("/all")
            assert [m[1] for m in b.messages()]==["Everyone"]
            return
        def say(msg, expected):
            a.send_text(msg)
            assert [(m[1],m[2]) for m in a.messages()]==[("NLAlpha: "+msg,WHITE)]
            actual=[(m[1],m[2]) for m in b.messages()]
            assert actual==([("NLAlpha: "+msg,expected)] if expected is not None else []),(msg,actual)
        say("cerca",WHITE)
        b.set_position(x+12,y,z);say("medio",0xd0d0d0ff)
        b.set_position(x+20,y,z);say("borde",0xa0a0a0ff)
        b.set_position(x+21,y,z);say("lejos",None)
        b.set_position(x,y,z+21);say("altura",None)
        b.set_position(x,y,z)
        b.send_text("/world");say("otro mundo",None)
        b.send_text("/reset");b.send_text("/interior");say("otro interior",None)
        b.send_text("/reset");say("regreso",WHITE)
        a.send_text("!veto")
        assert [m[1] for m in a.messages()]==["Private"] and not b.messages()
        # Let the rate window roll before the mixed-protocol handshake.
        time.sleep(1.1)
        with open_socket(port) as wire:
            # Peer fixture expects welcome then spawn, so legacy connect is
            # configured to use the same explicit spawn position.
            peer=Peer(wire,port,b"Legacy_RP",2)
            a.send_text("hola")
            peer.message(b"NLAlpha: hola")
            assert [m[1] for m in a.messages()]==["NLAlpha: hola"]
            assert [m[1] for m in b.messages()]==["NLAlpha: hola"]
            peer.text(b"caf\xe9")
            peer.message(b"Legacy_RP: caf\xe9")
            assert [m[1] for m in a.messages()]==["Legacy_RP: café"]
            assert [m[1] for m in b.messages()]==["Legacy_RP: café"]
            a.set_position(x+21,y,z)
            peer.text(b"fuera")
            peer.message(b"Legacy_RP: fuera")
            assert not a.messages()
            assert [m[1] for m in b.messages()]==["Legacy_RP: fuera"]
            a.send_text("/all")
            peer.message(b"Everyone",BLUE)
            assert [m[1] for m in b.messages()]==["Everyone"]
    finally:
        if a:a.close()
        if b:b.close()
        stop(p,reader,output)

def main():
    with tempfile.TemporaryDirectory() as d:
        d=pathlib.Path(d);src=d/"test.pwn";amx=d/"test.amx";cfg=d/"server.cfg"
        src.write_text(PAWN,encoding="ascii")
        subprocess.run([sys.argv[2],str(src),"-i"+str(ROOT/"sdk/pawn/include"),"-i"+str(ROOT/"third_party/pawn/include"),"-p"+str(ROOT/"sdk/pawn/include/engine_prefix.inc"),"-d1","-O2","-o"+str(amx)],check=True,capture_output=True,timeout=20)
        run_case(cfg,amx,True)
        run_case(cfg,amx,False)
    print("PASS NL-MP native+legacy: real client, scene, range boundary, 3D distance, color, dimensions, veto, CP1252, custom chat and explicit global messages")
if __name__=="__main__":main()
