#!/usr/bin/env python3
"""NL-MP original native diagnostic desktop client."""
import argparse
import json
import math
from pathlib import Path
import queue
import threading
import time
from session import ClientSession, ProtocolError, SessionLost
from scene_wire import SceneError
from render3d import Catalog, build_frame, draw as draw_3d
from motion_wire import SharedInput, MotionBlend

VERSION = "0.3.0"
BG, PANEL, TXT, MUTED, CYAN = "#10151e", "#192331", "#e7eef7", "#9badc1", "#53d8ce"

def worker(host, port, name, actions, events, stop, inputs=None):
    session = None
    try:
        session = ClientSession(host,port,name)
        authoritative,floor=session.capabilities()
        inputs=inputs or SharedInput()
        events.put(("connected",(session.player_id,authoritative,floor)))
        next_scene = next_ui = next_motion = 0
        while not stop.is_set():
            try:
                action, arg = actions.get(timeout=.025)
            except queue.Empty:
                action = None
            if action:
                try:
                    if action == "move" and not authoritative:
                        session.move(*arg)
                        # A capture is limited to one per second by the server.
                        # Keep its independent cadence even when moving.
                    elif action == "text":
                        session.send_text(arg)
                        next_ui = 0
                except (ValueError, ProtocolError) as exc:
                    if isinstance(exc, SessionLost):
                        raise
                    events.put(("notice",str(exc)))
            now = time.monotonic()
            if authoritative and now>=next_motion:
                events.put(("motion",session.motion(*inputs.take())))
                next_motion=time.monotonic()+.10
            if now >= next_ui:
                for _, value, color in session.messages():
                    events.put(("chat",(value,color)))
                next_ui = now + .35
            if now >= next_scene:
                try:
                    scene = session.scene()
                    events.put(("scene",scene))
                except SceneError:
                    events.put(("notice","Escena incompleta; se actualizará."))
                except ProtocolError as exc:
                    if isinstance(exc, SessionLost) or str(exc) not in ("SCENE_RATE","SCENE_STALE","SCENE_BUSY","SCENE_TOO_LARGE"):
                        raise
                    events.put(("notice","Escena temporalmente no disponible."))
                next_scene = time.monotonic() + 1.15
    except Exception as exc:
        events.put(("notice",str(exc)))
    finally:
        if session:
            session.close()
        events.put(("disconnected",None))

def make_app(root):
    import tkinter as tk
    from tkinter import ttk
    root.title(f"NL-MP {VERSION}")
    root.geometry("1050x700")
    root.minsize(760,540)
    root.configure(bg=BG)
    style = ttk.Style(root)
    style.theme_use("clam")
    style.configure("TFrame",background=BG)
    style.configure("Panel.TFrame",background=PANEL)
    style.configure("TLabel",background=BG,foreground=TXT,font=("Segoe UI",10))
    style.configure("TButton",background="#263b4c",foreground=TXT,padding=8)
    style.map("TButton",background=[("active","#33576a"),("disabled","#222b35")])
    style.configure("TEntry",fieldbackground=PANEL,foreground=TXT,insertcolor=TXT,padding=7)
    style.configure("Treeview",background=PANEL,fieldbackground=PANEL,foreground=TXT,rowheight=25)
    style.configure("Treeview.Heading",background="#253342",foreground=TXT)
    root.columnconfigure(0,weight=1)
    root.rowconfigure(1,weight=1)
    header = ttk.Frame(root,padding=(20,16))
    header.grid(row=0,column=0,sticky="ew")
    ttk.Label(header,text="NL-MP",font=("Segoe UI",25,"bold"),foreground=CYAN).grid(row=0,column=0,sticky="w")
    ttk.Label(header,text="Cliente nativo / "+VERSION,foreground=MUTED).grid(row=1,column=0,sticky="w")
    for i,(label,default,width) in enumerate((("Servidor","127.0.0.1",16),("Puerto","7777",7),("Nombre","Rodrigo_Quetzal",22)),1):
        ttk.Label(header,text=label,foreground=MUTED).grid(row=0,column=i,padx=(16,0),sticky="sw")
        entry=ttk.Entry(header,width=width);entry.insert(0,default)
        entry.grid(row=1,column=i,padx=(16,0),sticky="ew")
        if i==1: host=entry
        elif i==2: port=entry
        else: name=entry
    connect=ttk.Button(header,text="Conectar")
    connect.grid(row=1,column=4,padx=(16,0))
    disconnect=ttk.Button(header,text="Salir",state="disabled")
    disconnect.grid(row=1,column=5,padx=(8,0))
    header.columnconfigure(6,weight=1)

    main=ttk.Frame(root,padding=(20,0,20,20));main.grid(row=1,column=0,sticky="nsew")
    main.columnconfigure(0,weight=3);main.columnconfigure(1,weight=2)
    main.rowconfigure(1,weight=3);main.rowconfigure(3,weight=1)
    status=tk.StringVar(value="Sin conexión")
    ttk.Label(main,textvariable=status,foreground=CYAN).grid(row=0,column=0,sticky="w",pady=(0,8))
    toolbar=ttk.Frame(main);toolbar.grid(row=0,column=1,sticky="e",pady=(0,8))
    mode=tk.StringVar(value="3D")
    toggle=ttk.Button(toolbar,text="Vista 2D");toggle.pack(side="left",padx=4)
    orbit_left=ttk.Button(toolbar,text="Girar ←");orbit_left.pack(side="left",padx=4)
    orbit_right=ttk.Button(toolbar,text="Girar →");orbit_right.pack(side="left",padx=4)
    canvas=tk.Canvas(main,bg="#111d28",highlightthickness=1,highlightbackground="#304253",takefocus=True)
    canvas.grid(row=1,column=0,sticky="nsew",padx=(0,12))
    tree=ttk.Treeview(main,columns=("kind","id","model"),show="headings",height=7)
    for col,title,width in (("kind","Entidad",85),("id","ID",48),("model","Nombre/modelo",125)):
        tree.heading(col,text=title);tree.column(col,width=width,stretch=True)
    tree.grid(row=1,column=1,sticky="nsew")
    info=tk.StringVar(value="Vista 3D • WASD / Q-E para girar • Espacio para saltar en modo nativo")
    ttk.Label(main,textvariable=info,foreground=MUTED).grid(row=2,column=0,columnspan=2,sticky="w",pady=8)
    chat=tk.Text(main,bg=PANEL,fg=TXT,font=("Segoe UI",10),wrap="word",state="disabled",height=7,relief="flat",padx=10,pady=8)
    chat.grid(row=3,column=0,columnspan=2,sticky="nsew")
    bar=ttk.Frame(main);bar.grid(row=4,column=0,columnspan=2,sticky="ew",pady=(8,0));bar.columnconfigure(0,weight=1)
    line=ttk.Entry(bar,state="disabled");line.grid(row=0,column=0,sticky="ew")
    send=ttk.Button(bar,text="Enviar",state="disabled");send.grid(row=0,column=1,padx=(8,0))
    events=queue.Queue(); actions=queue.Queue(maxsize=8); stop=None; thread=None; self_id=None; last_scene=None
    yaw=0.0; distance=10.0; catalog=Catalog()
    authoritative=False;floor_z=None;inputs=SharedInput();blend=MotionBlend();held=set();last_render=None
    def add(value,color=0x9badc1ff):
        tag=f"c{color:08x}"
        chat.configure(state="normal")
        chat.tag_configure(tag,foreground=f"#{color>>8:06x}")
        chat.insert("end",value+"\n",tag)
        if int(chat.index("end-1c").split(".")[0])>300:
            chat.delete("1.0","2.0")
        chat.see("end");chat.configure(state="disabled")
    def post(action,arg):
        if thread and thread.is_alive() and stop and not stop.is_set():
            try: actions.put_nowait((action,arg));return True
            except queue.Full: return False
        return False
    def transmit(event=None):
        value=line.get()
        if value and post("text",value):line.delete(0,"end")
        return "break"
    def draw(scene=None):
        nonlocal last_scene,last_render
        if scene is not None:last_scene=scene
        canvas.delete("all")
        w,h=max(10,canvas.winfo_width()),max(10,canvas.winfo_height())
        if not last_scene or self_id is None:
            canvas.configure(bg="#111d28")
            canvas.create_text(w/2,h/2,text="Conecta a NEXUS-MP",fill=MUTED,font=("Segoe UI",15))
            return
        displayed=blend.render_scene(last_scene) if authoritative else last_scene
        if displayed is None:
            canvas.create_text(w/2,h/2,text="Actualizando mundo…",fill=MUTED)
            return
        last_render=displayed.rows
        rows=displayed.rows
        player=next((r for r in rows if r[0]=="P" and int(r[1])==self_id),None)
        if not player:return
        px,py,pz=map(float,player[4:7])
        if mode.get()=="3D":
            draw_3d(canvas,displayed,self_id,yaw,distance,catalog,floor_z if authoritative else None)
        else:
            canvas.configure(bg="#111d28")
            cx,cy=w/2,h/2
            scale=max(.25,min(w,h)/400)
            for n in range(-10,11):
                x=cx+n*20*scale;y=cy+n*20*scale
                canvas.create_line(x,0,x,h,fill="#233544");canvas.create_line(0,y,w,y,fill="#233544")
            canvas.create_text(12,12,anchor="nw",text="MAPA 2D / POSICIÓN REAL",fill=MUTED)
            for r in rows:
                kind=r[0]; idx={"P":4,"V":3,"O":3,"D":6}[kind]
                x,y=map(float,r[idx:idx+2]);sx=cx+(x-px)*scale;sy=cy-(y-py)*scale
                if not 0<=sx<=w or not 0<=sy<=h:continue
                color={"P":"#73a6fa","V":"#76c98d","O":"#e0b85e","D":"#bd9cf0"}[kind]
                own=kind=="P" and int(r[1])==self_id
                if own:color=CYAN
                size=6 if own else 4
                if kind=="P":canvas.create_oval(sx-size,sy-size,sx+size,sy+size,fill=color,outline="")
                else:canvas.create_rectangle(sx-size,sy-size,sx+size,sy+size,fill=color,outline="")
                if kind=="P":canvas.create_text(sx,sy-11,text=r[3],fill=color,anchor="s")
        if scene is not None:
            for item in tree.get_children():tree.delete(item)
            for r in rows[:500]:
                tree.insert("","end",values=({"P":"Jugador","V":"Vehículo","O":"Objeto","D":"Dinámico"}[r[0]],r[1],r[3] if r[0] in ("P","D") else r[2]))
        info.set(f"X {px:.2f}   Y {py:.2f}   Z {pz:.2f}   |   Mundo {last_scene.world} / Interior {last_scene.interior}   |   {len(rows)} entidades • WASD / Q-E / Espacio" if authoritative else f"X {px:.2f}   Y {py:.2f}   Z {pz:.2f} | Modo diagnóstico")
    def begin():
        nonlocal thread,stop,actions,inputs,blend,last_render
        if thread and thread.is_alive():return
        actions=queue.Queue(maxsize=8);stop=threading.Event();inputs=SharedInput();blend=MotionBlend();held.clear();last_render=None
        status.set("Conectando…");connect.configure(state="disabled");disconnect.configure(state="normal")
        thread=threading.Thread(target=worker,args=(host.get(),port.get(),name.get(),actions,events,stop,inputs),daemon=True)
        thread.start()
    def leave():
        inputs.clear();held.clear()
        if stop:stop.set()
        status.set("Desconectando…")
        disconnect.configure(state="disabled")
    def poll():
        nonlocal self_id,last_scene,authoritative,floor_z
        try:
            for _ in range(100):
                event,value=events.get_nowait()
                if event=="connected":
                    self_id,authoritative,floor_z=value;status.set(f"Conectado • ID {self_id} • "+("Simulación del servidor" if authoritative else "Diagnóstico ME2"))
                    line.configure(state="normal");send.configure(state="normal");canvas.focus_set()
                elif event=="disconnected":
                    self_id=None;last_scene=None;authoritative=False;inputs.clear();held.clear();draw();status.set("Sin conexión")
                    for item in tree.get_children():tree.delete(item)
                    info.set("Vista 3D • WASD / Q-E para girar • Espacio para saltar en modo nativo")
                    connect.configure(state="normal");disconnect.configure(state="disabled");line.configure(state="disabled");send.configure(state="disabled")
                elif event=="scene":draw(value)
                elif event=="motion":blend.update(value)
                elif event=="chat":add(*value)
                elif event=="notice":add(value,0xe6ac6aff)
        except queue.Empty:pass
        if authoritative and last_scene is not None and self_id is not None:
            displayed=blend.render_scene(last_scene)
            if displayed is None or displayed.rows!=last_render:draw()
        root.after(45,poll)
    def close():
        inputs.clear();held.clear()
        if stop:stop.set()
        def await_close():
            if thread and thread.is_alive():root.after(50,await_close)
            else:root.destroy()
        await_close()
    connect.configure(command=begin);disconnect.configure(command=leave);send.configure(command=transmit)
    line.bind("<Return>",transmit);canvas.bind("<Configure>",lambda e:draw())
    canvas.bind("<Button-1>",lambda e:canvas.focus_set())
    def rotate_camera(delta):
        nonlocal yaw
        yaw=(yaw+delta)%360;update_input();draw();canvas.focus_set()
    def zoom(delta):
        nonlocal distance
        distance=max(4,min(26,distance+delta));draw()
    def swap():
        mode.set("2D" if mode.get()=="3D" else "3D")
        toggle.configure(text="Vista 3D" if mode.get()=="2D" else "Vista 2D")
        update_input();draw();canvas.focus_set()
    directions={"w":(0,1),"s":(0,-1),"a":(-1,0),"d":(1,0),"Up":(0,1),"Down":(0,-1),"Left":(-1,0),"Right":(1,0)}
    def update_input(jump=False):
        a=math.radians(yaw if mode.get()=="3D" else 0)
        dx=sum(directions[k][0] for k in held if k in directions)
        dy=sum(directions[k][1] for k in held if k in directions)
        n=max(1,math.hypot(dx,dy));dx/=n;dy/=n
        inputs.set(dx*math.cos(a)-dy*math.sin(a),dx*math.sin(a)+dy*math.cos(a),jump)
    def key_press(key):
        if not authoritative and key in directions:
            dx,dy=directions[key];a=math.radians(yaw if mode.get()=="3D" else 0)
            post("move",(1.5*(dx*math.cos(a)-dy*math.sin(a)),1.5*(dx*math.sin(a)+dy*math.cos(a))))
            return
        if key not in held:
            held.add(key);update_input(key=="space")
    def key_release(key):
        held.discard(key);update_input()
    def focus_lost(event):
        held.clear();inputs.clear()
    toggle.configure(command=swap)
    orbit_left.configure(command=lambda:rotate_camera(-15))
    orbit_right.configure(command=lambda:rotate_camera(15))
    for key in (*directions,"space"):
        canvas.bind(f"<KeyPress-{key}>",lambda e,k=key:key_press(k))
        canvas.bind(f"<KeyRelease-{key}>",lambda e,k=key:key_release(k))
    canvas.bind("<FocusOut>",focus_lost)
    canvas.bind("<KeyPress-q>",lambda e:rotate_camera(-15))
    canvas.bind("<KeyPress-e>",lambda e:rotate_camera(15))
    canvas.bind("<MouseWheel>",lambda e:zoom(-1 if e.delta>0 else 1))
    canvas.bind("<Button-4>",lambda e:zoom(-1))
    canvas.bind("<Button-5>",lambda e:zoom(1))
    root.protocol("WM_DELETE_WINDOW",close);root.after(45,poll)
    draw()

def smoke(path,port,name,gui=True):
    report={"version":VERSION}
    s=ClientSession("127.0.0.1",port,name)
    try:
        scene=s.scene()
        assert any(r[0]=="P" and int(r[1])==s.player_id for r in scene.rows)
        report.update(connection=True,scene=True,entities=len(scene.rows))
        enabled,floor=s.capabilities()
        assert enabled,"Windows smoke must use authoritative physics"
        start=s.position()
        for _ in range(6):
            s.motion(1000,0,0);time.sleep(.10)
        end=s.motion().players[0].position
        assert 1.5<end[0]-start[0]<3.6
        try:s.set_position(0,0,100)
        except ProtocolError as exc:assert str(exc)=="AUTHORITATIVE_MOVEMENT"
        else:raise AssertionError("Client teleport accepted")
        s.motion(0,0,1);time.sleep(.25)
        high=s.motion().players[0].z
        assert high>floor+.5
        time.sleep(1.1)
        landed=s.motion().players[0]
        assert abs(landed.z-floor)<.03 and landed.flags&1
        report.update(movement=True,authoritative=True,jump=True,teleport_rejected=True)
        s.send_text("NL-MP smoke")
        assert any(m[1]==name+": NL-MP smoke" for m in s.messages())
        report["chat"]=True
        s.send_text("/me prueba")
        assert any(m[1]=="* "+name+" prueba" for m in s.messages())
        report["roleplay"]=True
        time.sleep(1.2)
        scene=s.scene()
        polygons,labels,stats=build_frame(scene,s.player_id,900,500,floor_z=floor)
        assert stats["entities"]>=1 and stats["polygons"]>10 and polygons
        assert all(math.isfinite(x) for _,coords,_ in polygons for x in coords)
        report.update(render3d=True,polygons=stats["polygons"],custom_models=stats["custom"],second_scene=True)
        player_id=s.player_id
    finally:s.close()
    if gui:
        import tkinter as tk
        root=tk.Tk();root.withdraw();make_app(root);root.update_idletasks();root.update()
        test_canvas=tk.Canvas(root,width=900,height=500);test_canvas.grid(row=2,column=0);root.update_idletasks()
        # Verify Tk actually accepts the generated geometry.
        test_canvas.configure(width=900,height=500)
        for _,coords,color in polygons:test_canvas.create_polygon(*coords,fill=color,outline="")
        assert len(test_canvas.find_all())==len(polygons)
        root.destroy()
        report["gui"]=True
    Path(path).write_text(json.dumps(report,indent=2),encoding="utf-8")

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--smoke-test",type=Path)
    parser.add_argument("--port",type=int,default=7777)
    parser.add_argument("--name",default="NLMP_Smoke")
    parser.add_argument("--no-gui",action="store_true")
    args=parser.parse_args()
    if args.smoke_test:
        try:
            smoke(args.smoke_test,args.port,args.name,not args.no_gui)
        except Exception:
            # Windowed bootloaders can display a modal traceback and hang CI.
            # Write the actual failure and exit; never turn failures into passes.
            import traceback
            args.smoke_test.with_suffix(".error.txt").write_text(traceback.format_exc(),encoding="utf-8")
            raise SystemExit(1)
    else:
        import tkinter as tk
        root=tk.Tk();make_app(root);root.mainloop()
