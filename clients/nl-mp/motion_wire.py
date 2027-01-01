"""Bounded motion snapshots and interpolation by player ID + generation."""
from dataclasses import dataclass
import math
import threading
import time
from scene_wire import Scene

@dataclass(frozen=True)
class MotionPlayer:
    id:int
    generation:int
    x:float
    y:float
    z:float
    angle:float
    flags:int
    @property
    def key(self):return self.id,self.generation
    @property
    def position(self):return self.x,self.y,self.z

@dataclass(frozen=True)
class MotionFrame:
    tick:int
    world:int
    interior:int
    players:tuple

def parse_motion(reply,self_id):
    if not reply or not reply.isascii() or len(reply)>1200:raise ValueError("Invalid motion size")
    lines=reply.splitlines()
    if not lines:raise ValueError("Missing motion header")
    header=lines[0].split()
    if len(header)!=6 or header[:2]!=["ME1","MOTION"]:raise ValueError("Invalid motion header")
    tick,world,interior,count=map(int,header[2:])
    if not 0<=tick<2**64 or not 0<=world<=1000000 or not 0<=interior<=255 or not 1<=count<=12 or len(lines)!=count+1:
        raise ValueError("Invalid motion counts")
    players=[];ids=set()
    for line in lines[1:]:
        fields=line.split()
        if len(fields)!=8 or fields[0]!="P":raise ValueError("Invalid motion row")
        i,g=int(fields[1]),int(fields[2]);x,y,z,angle=map(float,fields[3:7]);flags=int(fields[7])
        if not 0<=i<=255 or not 1<=g<2**64 or i in ids or any(not math.isfinite(v) or abs(v)>20000 for v in (x,y,z)) or not math.isfinite(angle) or not 0<=angle<=360 or not 0<=flags<=15:
            raise ValueError("Invalid motion fields")
        ids.add(i);players.append(MotionPlayer(i,g,x,y,z,angle,flags))
    if players[0].id!=self_id:raise ValueError("Motion observer missing")
    return MotionFrame(tick,world,interior,tuple(players))

class SharedInput:
    """Only latest held input is shared between UI and networking worker."""
    def __init__(self):
        self.lock=threading.Lock();self.x=self.y=0;self.jump=False
    def set(self,x,y,jump=False):
        with self.lock:
            self.x=max(-1000,min(1000,round(x*1000)))
            self.y=max(-1000,min(1000,round(y*1000)))
            self.jump=self.jump or jump
    def clear(self):
        with self.lock:self.x=self.y=0;self.jump=False
    def take(self):
        with self.lock:
            out=(self.x,self.y,int(self.jump));self.jump=False
            return out

class MotionBlend:
    def __init__(self):
        self.frame=None;self.start={};self.target={};self.received=0;self.interval=.13
    def samples(self,now):
        if not self.frame:return {}
        alpha=max(0.0,min(1.0,(now-self.received)/self.interval))
        result={}
        for k,end in self.target.items():
            begin=self.start.get(k,end)
            dx=(end.angle-begin.angle+180)%360-180
            result[k]=MotionPlayer(end.id,end.generation,
                begin.x+(end.x-begin.x)*alpha,begin.y+(end.y-begin.y)*alpha,
                begin.z+(end.z-begin.z)*alpha,(begin.angle+dx*alpha)%360,end.flags)
        return result
    def update(self,frame,now=None):
        now=time.monotonic() if now is None else now
        if self.frame and frame.tick<self.frame.tick:return False
        same=self.frame and (frame.world,frame.interior)==(self.frame.world,self.frame.interior)
        previous=self.samples(now) if same else {}
        if same:self.interval=max(.07,min(.22,now-self.received))
        else:self.interval=.13
        self.target={p.key:p for p in frame.players}
        self.start={}
        for k,p in self.target.items():
            old=previous.get(k,p)
            # Never interpolate teleports, generation reuse or dimension changes.
            self.start[k]=p if math.dist(old.position,p.position)>3 else old
        self.frame=frame;self.received=now
        return True
    def render_scene(self,scene,now=None):
        if not self.frame:return scene
        if (scene.world,scene.interior)!=(self.frame.world,self.frame.interior):return None
        samples=self.samples(time.monotonic() if now is None else now)
        output=[]
        for row in scene.rows:
            if row[0]!="P":output.append(row);continue
            key=int(row[1]),int(row[2])
            motion=samples.get(key)
            if not motion:
                # When not saturated this is the complete nearby player set.
                if len(self.target)==12 and int(row[1]) not in {p.id for p in self.target.values()}:output.append(row)
                continue
            update=list(row)
            update[4:8]=[f"{v:.4f}" for v in (*motion.position,motion.angle)]
            update[12]="1" if motion.flags&2 else "0"
            update[13]="1" if motion.flags&4 else "0"
            output.append(tuple(update))
        return Scene(scene.serial,scene.world,scene.interior,tuple(output))
