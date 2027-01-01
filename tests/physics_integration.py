"""Real UDP/Pawn authoritative physics, two independent sessions and input lease."""
import pathlib
import subprocess
import sys
import tempfile
import threading
import time
import math
import queue
from legacy_handshake_integration import free_port
from legacy_init_integration import stop
ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"clients/nl-mp"))
from session import ClientSession,ProtocolError
from nlmp import worker
from motion_wire import SharedInput,MotionBlend,parse_motion
PAWN=r'''
#include <nexus>
#include <float>
main(){}
public OnGameModeInit(){
    CreateObject(60001,2.5,0.0,0.0,0.0,0.0,0.0);
    assert(CreateDynamicObject(60002,0.0,3.0,0.0,0.0,0.0,90.0,0,0,-1)>0);
    return 1;
}
public OnPlayerConnect(playerid){
    EngineSetSpawn(playerid,188,0.0,0.0,0.0,90.0);
    SpawnPlayer(playerid);
    return 1;
}
public OnPlayerText(playerid,const text[]){ return 1; }
public OnPlayerCommandText(playerid,const cmdtext[]){
    if(!strcmp(cmdtext,"/reset")){SetPlayerVirtualWorld(playerid,0);SetPlayerInterior(playerid,0);SetPlayerPos(playerid,0.0,0.0,0.0);return 1;}
    if(!strcmp(cmdtext,"/world")){SetPlayerVirtualWorld(playerid,2);SetPlayerPos(playerid,0.0,0.0,0.0);return 1;}
    if(!strcmp(cmdtext,"/watch")){SetPlayerPos(playerid,-4.0,-4.0,0.0);return 1;}
    if(!strcmp(cmdtext,"/freeze")){TogglePlayerControllable(playerid,false);return 1;}
    if(!strcmp(cmdtext,"/unfreeze")){TogglePlayerControllable(playerid,true);return 1;}
    return 0;
}
'''
def walk(session,x,y,duration,jump=False):
    frames=[];deadline=time.monotonic()+duration
    while time.monotonic()<deadline:
        frames.append(session.motion(x,y,int(jump)))
        jump=False
        time.sleep(.085)
    frames.append(session.motion())
    return frames

def must_reject(action,code):
    try:action()
    except ProtocolError as e:assert str(e)==code,str(e)
    else:raise AssertionError(f"Expected {code}")

def main():
    with tempfile.TemporaryDirectory() as d:
        d=pathlib.Path(d);src=d/"physics.pwn";amx=d/"physics.amx";cfg=d/"server.cfg"
        src.write_text(PAWN,encoding="ascii")
        result=subprocess.run([sys.argv[2],str(src),"-i"+str(ROOT/"sdk/pawn/include"),"-i"+str(ROOT/"third_party/pawn/include"),"-p"+str(ROOT/"sdk/pawn/include/engine_prefix.inc"),"-d1","-O2","-o"+str(amx)],capture_output=True,text=True,timeout=20)
        assert result.returncode==0,result.stdout+result.stderr
        port=free_port();cfg.write_text(f"port={port}\npawn_script={amx}\nnative_physics=true\nphysics_floor_z=0\ncollision_models=60001:0.6:0.6:1.0,60002:1.0:0.5:1.8\n")
        p=subprocess.Popen([sys.argv[1],"--config",str(cfg),"--duration","45"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
        logs=[]
        for line in p.stdout:
            logs.append(line)
            if "[core] Ready." in line:break
        else:raise AssertionError("".join(logs))
        output=[];reader=threading.Thread(target=lambda:output.extend(p.stdout),daemon=True);reader.start()
        a=b=None
        try:
            a=ClientSession("127.0.0.1",port,"Alpha_RP")
            b=ClientSession("127.0.0.1",port,"Bravo_RP")
            assert a.capabilities()==(True,0.0)
            b.send_text("/watch")
            must_reject(lambda:a.set_position(100,100,100),"AUTHORITATIVE_MOVEMENT")
            must_reject(lambda:a.request("MOTION","1001 0 0"),"BAD_INPUT")
            must_reject(lambda:a.request("MOTION","0 0 2"),"BAD_INPUT")
            assert a.motion().players[0].flags&1
            # Block at static object side; input spam cannot increase tick velocity.
            frames=walk(a,1000,0,1.15)
            x=frames[-1].players[0].x
            assert 1.2<x<=1.61,x
            observer=b.motion()
            remote=next(v for v in observer.players if v.id==a.player_id)
            assert abs(remote.x-x)<.05 and remote.generation==frames[-1].players[0].generation
            assert observer.tick>=frames[-1].tick
            # Jump over onto the top; stand, then fall off.
            frames=walk(a,1000,0,.48,jump=True)
            assert max(f.players[0].z for f in frames)>.85
            time.sleep(.90)
            landed=a.motion().players[0]
            assert abs(landed.z-1)<.04 and landed.flags&1,landed
            walk(a,1000,0,.9)
            time.sleep(.7)
            assert abs(a.motion().players[0].z)<.03
            # Dynamic rotated object blocks Y in world 0; isolated in world 2.
            a.send_text("/reset")
            y=walk(a,0,1000,1.25)[-1].players[0].y
            assert 1.3<y<=1.71,y
            a.send_text("/world")
            a.send_text("mundo privado")
            assert not any(m[1]=="Alpha_RP: mundo privado" for m in b.messages())
            assert a.player_id not in {v.id for v in b.motion().players}
            f=walk(a,0,1000,1.0)[-1]
            assert f.world==2 and f.players[0].y>3.4,f
            # Held input expires when packets stop; no endless walking.
            a.motion(1000,0,0);time.sleep(.75)
            pos1=a.position();time.sleep(.55);pos2=a.position()
            assert 0.8<pos1[0]<1.9 and math.dist(pos1,pos2)<.04,(pos1,pos2)
            a.send_text("/reset")
            a.send_text("/freeze")
            assert math.dist(walk(a,1000,1000,.45)[-1].players[0].position,(0,0,0))<.04
            a.send_text("/unfreeze")
            # normalized diagonal speed (no sqrt(2) advantage).
            a.send_text("/world")
            start=time.monotonic();frames=walk(a,1000,1000,.65);elapsed=time.monotonic()-start
            dist=math.hypot(*frames[-1].players[0].position[:2])
            assert 1.7<dist<4.0*elapsed+.25,(dist,elapsed)
            # Full scene + high-rate motion blending, generation identity and dimension gate.
            scene=a.scene();blend=MotionBlend();blend.update(frames[-1],now=10)
            rendered=blend.render_scene(scene,now=10.2)
            assert rendered is not None
            a.send_text("/reset");new=a.motion()
            blend.update(new,now=10.3);assert blend.render_scene(scene,now=10.4) is None
            # Live GUI worker sends held controls and remains connected across capture cycles.
            inputs=SharedInput();actions=queue.Queue();events=queue.Queue();ending=threading.Event()
            t=threading.Thread(target=worker,args=("127.0.0.1",port,"Worker_RP",actions,events,ending,inputs),daemon=True);t.start()
            motions=scenes=0;worker_start=None;worker_moved=False;deadline=time.monotonic()+7
            try:
                while time.monotonic()<deadline and not (worker_moved and scenes>=2 and motions>=10):
                    kind,value=events.get(timeout=3)
                    assert kind!="disconnected",value
                    if kind=="connected":assert value[1]
                    elif kind=="scene":scenes+=1
                    elif kind=="motion":
                        motions+=1
                        q=value.players[0]
                        if worker_start is None:worker_start=q.position;inputs.set(-1,0)
                        if q.x<worker_start[0]-.6:worker_moved=True;inputs.clear()
                assert worker_moved and scenes>=2 and motions>=10,(motions,scenes,worker_moved)
            finally:ending.set();t.join(timeout=5);assert not t.is_alive()
        finally:
            if a:a.close()
            if b:b.close()
            stop(p,reader,output)
    print("PASS authoritative physics: native input, anti-teleport, static/dynamic collision, jump and landing, dimension filtering, input expiry, frozen player, normalized speed, remote generation, real client worker")
if __name__=="__main__":main()
