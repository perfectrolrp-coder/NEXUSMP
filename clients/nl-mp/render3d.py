"""Small original perspective mesh renderer; no GTA assets or graphics runtime.

Tk canvas draws projected, clipped polygons in back-to-front order. This is
a prototype (painter approximation, no z-buffer, textures or physics).
"""
from dataclasses import dataclass
import math
from pathlib import Path
import sys

NEAR=0.25
FAR=100.0
MAX_VERTICES=512
MAX_FACES=1024
MAX_BYTES=128*1024
MAX_ENTITIES=160
MAX_TRIANGLES=6000

def add(a,b):return tuple(x+y for x,y in zip(a,b))
def sub(a,b):return tuple(x-y for x,y in zip(a,b))
def mul(a,k):return tuple(x*k for x in a)
def dot(a,b):return sum(x*y for x,y in zip(a,b))
def cross(a,b):return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def unit(a):
    n=math.sqrt(dot(a,a))
    return mul(a,1/n) if n>1e-8 else (0,0,0)

@dataclass(frozen=True)
class Mesh:
    vertices:tuple
    faces:tuple

def box(w,l,h,z=0):
    a,b=w/2,l/2
    return Mesh(((-a,-b,z),(a,-b,z),(a,b,z),(-a,b,z),(-a,-b,z+h),(a,-b,z+h),(a,b,z+h),(-a,b,z+h)),
                ((0,2,1),(0,3,2),(4,5,6),(4,6,7),(0,1,5),(0,5,4),(1,2,6),(1,6,5),(2,3,7),(2,7,6),(3,0,4),(3,4,7)))

def combine(parts):
    verts=[];faces=[]
    for mesh,offset in parts:
        faces.extend(tuple(i+len(verts) for i in f) for f in mesh.faces)
        verts.extend(add(v,offset) for v in mesh.vertices)
    return Mesh(tuple(verts),tuple(faces))

AVATAR=combine([(box(.26,.3,.79),(-.18,0,0)),(box(.26,.3,.79),(.18,0,0)),
                (box(.62,.35,.65),(0,0,.79)),(box(.36,.36,.36),(0,0,1.44)),
                (box(.18,.22,.63),(-.43,0,.77)),(box(.18,.22,.63),(.43,0,.77))])
VEHICLE=combine([(box(1.8,4.0,.75),(0,0,.26)),(box(1.45,1.9,.72),(0,-.1,1.01)),
                 (box(1.95,.54,.66),(0,-1.27,0)),(box(1.95,.54,.66),(0,1.27,0))])
PLACEHOLDER=box(1.0,1.0,1.0)
MARKER=box(.35,.35,1.2)

def parse_obj(data):
    """Strict, bounded subset: v, f (triangles/convex n-gons); no file references."""
    if len(data)>MAX_BYTES:raise ValueError("OBJ too large")
    vs=[];fs=[]
    for line in data.decode("utf-8").splitlines():
        fields=line.split("#",1)[0].split()
        if not fields:continue
        if fields[0]=="v":
            if len(fields)!=4 or len(vs)>=MAX_VERTICES:raise ValueError("OBJ vertices")
            v=tuple(map(float,fields[1:]))
            if any(not math.isfinite(x) or abs(x)>100 for x in v):raise ValueError("OBJ coordinate")
            vs.append(v)
        elif fields[0]=="f":
            if not 4<=len(fields)<=17:raise ValueError("OBJ face")
            inds=[]
            for field in fields[1:]:
                n=int(field.split("/")[0])
                idx=n-1 if n>0 else len(vs)+n
                if not n or not 0<=idx<len(vs):raise ValueError("OBJ face index")
                inds.append(idx)
            for i in range(1,len(inds)-1):
                f=(inds[0],inds[i],inds[i+1])
                if len(set(f))!=3:raise ValueError("OBJ degenerate face")
                fs.append(f)
                if len(fs)>MAX_FACES:raise ValueError("OBJ faces")
        elif fields[0] not in ("o","g","s","vn","vt","usemtl","mtllib"):
            raise ValueError("Unsupported OBJ directive")
    if not vs or not fs:raise ValueError("Empty OBJ")
    return Mesh(tuple(vs),tuple(fs))

class Catalog:
    def __init__(self,directory=None):
        self.bundled=Path(__file__).resolve().parent/"models"
        self.directory=Path(directory) if directory is not None else (Path(sys.executable).resolve().parent/"models" if getattr(sys,"frozen",False) else self.bundled)
        self.cached={}
    def object(self,model):
        if not 1<=model<=65535:return PLACEHOLDER,False
        if model not in self.cached:
            mesh=None
            for directory in (self.directory,self.bundled):
                try:
                    path=directory/f"{model}.obj"
                    with path.open("rb") as stream:data=stream.read(MAX_BYTES+1)
                    mesh=parse_obj(data);break
                except (OSError,ValueError,UnicodeError):continue
            if len(self.cached)>=256:self.cached.clear()
            self.cached[model]=(mesh or PLACEHOLDER,mesh is not None)
        return self.cached[model]

def rotate(v,angles):
    x,y,z=v;rx,ry,rz=(math.radians(a) for a in angles)
    y,z=y*math.cos(rx)-z*math.sin(rx),y*math.sin(rx)+z*math.cos(rx)
    x,z=x*math.cos(ry)+z*math.sin(ry),-x*math.sin(ry)+z*math.cos(ry)
    return (x*math.cos(rz)-y*math.sin(rz),x*math.sin(rz)+y*math.cos(rz),z)

class Camera:
    def __init__(self,anchor,yaw,distance,width,height):
        ang=math.radians(yaw)
        target=add(anchor,(0,0,1))
        self.eye=add(target,(math.sin(ang)*distance,-math.cos(ang)*distance,distance*.58))
        self.forward=unit(sub(target,self.eye))
        self.right=unit(cross(self.forward,(0,0,1)))
        self.up=cross(self.right,self.forward)
        self.w=max(10,width);self.h=max(10,height);self.focal=self.h*.95
    def view(self,p):
        d=sub(p,self.eye);return dot(d,self.right),dot(d,self.up),dot(d,self.forward)
    def project(self,p):
        return (self.w/2+self.focal*p[0]/p[2],self.h/2-self.focal*p[1]/p[2])
    def clip(self,points):
        # Clip in camera space against near, far and all side planes.
        xlim=self.w/(2*self.focal);ylim=self.h/(2*self.focal)
        planes=(lambda p:p[2]-NEAR,lambda p:FAR-p[2],lambda p:p[2]*xlim+p[0],lambda p:p[2]*xlim-p[0],lambda p:p[2]*ylim+p[1],lambda p:p[2]*ylim-p[1])
        for plane in planes:
            if not points:break
            out=[];a=points[-1];da=plane(a)
            for b in points:
                db=plane(b)
                if (da>=0)!=(db>=0):
                    out.append(add(a,mul(sub(b,a),da/(da-db))))
                if db>=0:out.append(b)
                a,da=b,db
            points=out
        return points

def shade(rgb,amount):
    return "#"+"".join(f"{max(0,min(255,round(c*amount))):02x}" for c in rgb)

def build_frame(scene,self_id,width,height,yaw=0,distance=10,catalog=None,floor_z=None):
    catalog=catalog or Catalog()
    own=next((r for r in scene.rows if r[0]=="P" and int(r[1])==self_id),None)
    if own is None:return [],[],{"entities":0,"custom":0,"polygons":0,"rows":len(scene.rows)}
    anchor=tuple(map(float,own[4:7]))
    cam=Camera(anchor,yaw,distance,width,height)
    polygons=[];labels=[];custom=entities=triangles=0
    def polygon(points,color):
        clipped=cam.clip([cam.view(v) for v in points])
        if len(clipped)<3:return
        coords=tuple(n for v in clipped for n in cam.project(v))
        polygons.append((sum(v[2] for v in clipped)/len(clipped),coords,color))
    # Local, explicitly synthetic ground at the current player's Z.
    gx,gy=(math.floor(v/8)*8 for v in anchor[:2])
    for ix in range(-8,9):
        for iy in range(-8,9):
            x,y=gx+ix*8,gy+iy*8;z=(anchor[2] if floor_z is None else floor_z)-.015
            polygon(((x,y,z),(x+8,y,z),(x+8,y+8,z),(x,y+8,z)),"#293d39" if (ix+iy)%2 else "#304842")
    # The diagnostic grid is a background, not collision geometry. Never
    # let large ground polygons incorrectly cut into foreground mesh faces.
    ground=sorted(polygons, key=lambda item:item[0],reverse=True)
    polygons=[]
    candidates=[]
    for r in scene.rows:
        k=r[0];idx={"P":4,"V":3,"O":3,"D":6}[k]
        pos=tuple(map(float,r[idx:idx+3]));d2=dot(sub(pos,anchor),sub(pos,anchor))
        if d2<=FAR*FAR:candidates.append((d2,r,pos))
    candidates.sort(key=lambda item:item[0])
    for _,r,pos in candidates[:MAX_ENTITIES]:
        k=r[0];loaded=False
        if k=="P":
            mesh=AVATAR;angles=(0,0,float(r[7]));color=(75,200,190) if int(r[1])==self_id else (120,160,236);name=r[3]
        elif k=="V":
            mesh=VEHICLE;angles=(0,0,float(r[6]));color=(95,169,137);name="Vehículo "+r[2]
        elif k=="O" or (k=="D" and r[2]=="1"):
            model=int(r[2] if k=="O" else r[3])
            mesh,loaded=catalog.object(model);angles=tuple(map(float,r[6:9] if k=="O" else r[9:12]));color=(229,178,100) if loaded else (160,146,113);name="Objeto "+str(model)+("" if loaded else " (referencia)")
        else:
            mesh=MARKER;angles=(0,0,0);color=(181,145,225);name="Dinámico "+r[1]
        if triangles+len(mesh.faces)>MAX_TRIANGLES:continue
        triangles+=len(mesh.faces);entities+=1;custom+=int(loaded)
        vertices=[add(pos,rotate(v,angles)) for v in mesh.vertices]
        for face in mesh.faces:
            points=tuple(vertices[i] for i in face);normal=unit(cross(sub(points[1],points[0]),sub(points[2],points[0])))
            light=.56+.44*abs(dot(normal,unit((-.5,-.4,1))))
            polygon(points,shade(color,light))
        top=max(v[2] for v in vertices)+.25
        projected=cam.view((pos[0],pos[1],top))
        if NEAR<=projected[2]<=FAR:
            sx,sy=cam.project(projected)
            if 12<=sx<=width-12 and 12<=sy<=height-12 and (k=="P" or _<625):
                labels.append((projected[2],sx,sy,name))
    polygons.sort(key=lambda item:item[0],reverse=True)
    labels.sort(reverse=True)
    return ground+polygons,labels,{"entities":entities,"custom":custom,"polygons":len(ground)+len(polygons),"rows":len(scene.rows)}

def draw(canvas,scene,self_id,yaw,distance,catalog,floor_z=None):
    w,h=max(10,canvas.winfo_width()),max(10,canvas.winfo_height())
    canvas.configure(bg="#1c3447")
    canvas.delete("all")
    polygons,labels,stats=build_frame(scene,self_id,w,h,yaw,distance,catalog,floor_z)
    for _,coords,color in polygons:canvas.create_polygon(*coords,fill=color,outline="",width=0)
    for _,x,y,name in labels:canvas.create_text(x,y,text=name,fill="#edf5f9",font=("Segoe UI",9,"bold"),anchor="s")
    canvas.create_text(12,12,text=f"3D • {stats['entities']} entidades / {stats['custom']} modelos OBJ",anchor="nw",fill="#e7eef7",font=("Segoe UI",10,"bold"))
    return stats
