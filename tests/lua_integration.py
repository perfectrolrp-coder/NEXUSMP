#!/usr/bin/env python3
"""Exercise the real Lua 5.4 VM through the native UDP protocol."""
import contextlib
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

BINARY = Path(sys.argv[1]).resolve()
LUA_LIB = os.environ.get("ENGINE_TEST_LUA_LIBRARY", "")
def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]
def setup(folder, text):
    script = folder/"test.lua"
    script.write_text(text, encoding="utf-8")
    port = free_port()
    cfg = folder/"test.cfg"
    cfg.write_text(f"port={port}\ntick_rate=40\nmax_players=4\nlua_script={script}\n"
                   + (f"lua_library={LUA_LIB}\n" if LUA_LIB else ""), encoding="utf-8")
    return cfg, port
def start(cfg, duration=3):
    proc = subprocess.Popen([str(BINARY), "--config", str(cfg), "--duration", str(duration)],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    startup = []
    while True:
        line = proc.stdout.readline()
        if not line:
            proc.wait(timeout=5)
            out = "".join(startup)
            if "Lua 5.4 runtime library not found" in out and not LUA_LIB:
                print("SKIP: Lua 5.4 shared library unavailable; core tests remain valid.")
                raise SystemExit(77)
            raise AssertionError("Server did not start: "+out)
        startup.append(line)
        if "[core] Ready." in line:
            return proc, "".join(startup)
def connect(port):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.settimeout(2)
    sock.connect(("127.0.0.1", port))
    return sock
def ask(sock, message):
    sock.send(("ME1 "+message).encode("ascii"))
    return sock.recv(1200).decode("ascii")
def join(sock, name):
    challenge = ask(sock, "HELLO "+name).split()
    assert challenge[:2] == ["ME1","CHALLENGE"], challenge
    welcome = ask(sock, "JOIN "+challenge[2]).split()
    assert welcome[:2] == ["ME1","WELCOME"], welcome
    return welcome[3]
def position(sock, token):
    result = ask(sock, "GETPOS "+token).split()
    assert result[:2] == ["ME1","POSITION"], result
    return list(map(float,result[2:]))
def finish(proc, startup):
    proc.wait(timeout=8)
    output=startup+proc.stdout.read()
    assert proc.returncode==0, output
    assert "Stopped cleanly" in output, output
    return output
def cleanup(proc):
    if proc.poll() is None:
        proc.kill();proc.wait()

with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    cfg,port = setup(folder, '''
local timer, repeats = nil, 0
function OnGameModeInit()
    assert(GetPlayerCount()==0)
    assert(io==nil and os==nil and package==nil and debug==nil)
    assert(SetTimer("NoFire", 20, false)==0)
    local canceled=SetTimer("NoFire", 75, false)
    assert(canceled>0 and KillTimer(canceled))
    assert(not KillTimer(canceled))
    assert(SetTimer("Once", 75, false)>0)
    timer=SetTimer("Repeat", 100, true)
    assert(timer>0)
    EngineLog("INIT")
end
function NoFire() error("cancel failed") end
function Once(id)
    assert(id>0)
    EngineLog("ONCE")
end
function Repeat(id)
    assert(id==timer)
    repeats=repeats+1
    EngineLog("REPEAT")
    if repeats==3 then assert(KillTimer(id)) end
end
function OnPlayerConnect(id,name)
    assert(GetPlayerCount()>0 and GetPlayerName(id)==name)
    assert(not SetPlayerPos(id,99999,0,0))
    assert(GetPlayerName(9000)==nil)
    assert(SetPlayerPos(id,42,43,44))
    local x,y,z=GetPlayerPos(id)
    assert(x==42 and y==43 and z==44)
    EngineLog("CONNECT:"..name)
end
function OnPlayerPosition(id,x,y,z)
    assert(x==1 and y==2 and z==3)
    EngineLog("POSITION")
end
function OnPlayerText(id,text)
    assert(text=="hello Lua")
    assert(SetPlayerPos(id,9,8,7))
    EngineLog("TEXT")
end
function OnPlayerDisconnect(id,reason,name)
    assert(GetPlayerName(id)==nil)
    EngineLog("DISCONNECT:"..name..":"..reason)
end
function OnGameModeExit() EngineLog("EXIT") end
''')
    proc, startup = start(cfg)
    try:
        with contextlib.closing(connect(port)) as a:
            token=join(a,"Alpha")
            assert position(a,token)==[42,43,44]
            assert ask(a,"POS "+token+" 1 2 3")=="ME1 OK"
            assert ask(a,"SAY "+token+" hello Lua")=="ME1 OK"
            assert position(a,token)==[9,8,7]
            assert ask(a,"QUIT "+token)=="ME1 BYE"
            token=join(a,"Beta")
            assert position(a,token)==[42,43,44]
        out=finish(proc,startup)
        for marker in ["INIT","ONCE","CONNECT:Alpha","POSITION","TEXT","DISCONNECT:Alpha:quit","DISCONNECT:Beta:shutdown","EXIT"]:
            assert "[lua] "+marker in out,out
        assert out.count("[lua] REPEAT")==3 and out.count("[lua] ONCE")==1,out
        assert "Gamemode disabled" not in out,out
    finally:
        cleanup(proc)
    cfg,port=setup(folder,'''
function OnPlayerText(id,text)
    while true do end
end
''')
    proc,startup=start(cfg,2)
    try:
        with contextlib.closing(connect(port)) as a:
            token=join(a,"LoopTest")
            assert ask(a,"SAY "+token+" loop")=="ME1 OK"
            assert ask(a,"PING "+token)=="ME1 PONG"
        out=finish(proc,startup)
        assert "Lua instruction budget exceeded" in out and "Gamemode disabled" in out,out
    finally:
        cleanup(proc)
    cfg,port=setup(folder,'''
function OnPlayerText(id,text)
    local oversized=string.rep("x", 20*1024*1024)
    EngineLog(oversized)
end
''')
    proc,startup=start(cfg,2)
    try:
        with contextlib.closing(connect(port)) as a:
            token=join(a,"MemoryTest")
            assert ask(a,"SAY "+token+" allocate")=="ME1 OK"
            assert ask(a,"PING "+token)=="ME1 PONG"
        out=finish(proc,startup)
        assert "not enough memory" in out and "Gamemode disabled" in out,out
    finally:
        cleanup(proc)
    cfg,port=setup(folder,'this is not valid Lua @')
    bad=subprocess.run([str(BINARY),"--config",str(cfg),"--duration","1"],
                       capture_output=True,text=True,timeout=5)
    assert bad.returncode!=0 and "initialization failed" in bad.stderr,bad
print("PASS: real Lua 5.4 VM, callbacks, player API, text, timers, cancellation, normal shutdown, instruction/memory limits and script failure handling.")
