"""Headless tests: bounded OBJ parser, rotations, clipped projection, real scene rows."""
import math
import pathlib
import sys
import tempfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"clients/nl-mp"))
from render3d import Catalog, Camera, parse_obj, rotate, build_frame
from scene_wire import Scene

def reject(data):
    try:parse_obj(data)
    except (ValueError,UnicodeError):return
    raise AssertionError("malformed mesh accepted")

mesh=parse_obj(b"v 0 0 0\nv 1 0 0\nv 0 1 0\nf -3 -2 -1\n")
assert len(mesh.vertices)==3 and mesh.faces==((0,1,2),)
for bad in (b"v nan 0 0\n",b"v 0 0 0\nf 1 2 3\n",b"v 0 0 0\nf 0 1 1\n",b"v 0 0 0\nf 1 1 1\n",b"x 0\n",b" "*(128*1024+1)):reject(bad)
assert all(abs(a-b)<1e-8 for a,b in zip(rotate((1,0,0),(0,0,90)),(0,1,0)))
cam=Camera((0,0,0),0,10,800,600)
assert cam.clip([(-1,0,-1),(1,0,-1),(1,2,-1)])==[]
points=cam.clip([(-1,0,.1),(1,0,2),(0,1,2)])
assert len(points)>=3 and all(v[2]>=.249999 for v in points)
for v in points:
    x,y=cam.project(v)
    assert math.isfinite(x) and math.isfinite(y) and -.001<=x<=800.001 and -.001<=y<=600.001
with tempfile.TemporaryDirectory() as d:
    d=pathlib.Path(d);(d/"61000.obj").write_bytes(b"v 0 0 0\nv 1 0 0\nv 0 1 1\nf 1 2 3\n")
    c=Catalog(d)
    assert c.object(61000)[1] and c.object(60001)[1] and not c.object(65000)[1]
    rows=(("P","0","1","Player_One","0","0","0","90","188","100","0","4294967295","1","1","0","0","-1","0"),
          ("O","1","61000","0","3","0","0","0","0","200"),
          ("O","2","60001","2","3","0","0","0","45","200"),
          ("O","3","65000","3","0","0","0","0","0","200"),
          ("P","1","2","Player_Two","-3","3","0","0","188","100","0","4294967295","1","1","0","0","-1","0"))
    scene=Scene(1,0,0,rows)
    polys,labels,stats=build_frame(scene,0,800,600,catalog=c)
    assert stats["custom"]==2 and stats["entities"]==5 and len(polys)>50
    assert any(l[-1]=="Player_Two" for l in labels)
    assert all(len(coords)>=6 and all(math.isfinite(x) for x in coords) for _,coords,_ in polys)
    second,_,_=build_frame(scene,0,800,600,yaw=90,catalog=c)
    assert second!=polys
    reduced=Scene(2,0,0,rows[:1])
    _,_,after=build_frame(reduced,0,800,600,catalog=c)
    assert after["entities"]==1 and after["custom"]==0
print("PASS renderer: bounded OBJ, clip planes, rotation, perspective, remote player, appearance/disappearance, custom and placeholder meshes")

from motion_wire import parse_motion, MotionBlend
def frame(tick,x,g=1,world=0):
    return parse_motion(f"ME1 MOTION {tick} {world} 0 1\nP 0 {g} {x} 0 0 0 7",0)
blend=MotionBlend()
assert blend.update(frame(1,0),1.0)
assert blend.update(frame(2,1),1.1)
assert .49<blend.samples(1.15)[(0,1)].x<.51
assert not blend.update(frame(1,0),1.2)
assert blend.update(frame(3,15),1.2)
assert blend.samples(1.2)[(0,1)].x==15
assert blend.update(frame(4,-2,2),1.3)
assert blend.samples(1.3)[(0,2)].x==-2 and (0,1) not in blend.samples(1.3)
assert blend.update(frame(5,2,2,1),1.4)
assert blend.render_scene(Scene(1,0,0,()),1.4) is None
for bad in ("","\n","ME1 MOTION 1 0 0 1\nP 0 1 nan 0 0 0 7","ME1 MOTION 1 0 0 1\nP 1 1 0 0 0 0 7"):
    try:parse_motion(bad,0)
    except ValueError:continue
    raise AssertionError("Malformed motion accepted")
print("PASS motion frames: interpolation, stale frames, teleport, generation and dimension isolation")
