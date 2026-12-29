#!/usr/bin/env python3
import contextlib
import pathlib
import socket
import struct
import subprocess
import sys
import tempfile
import time

binary = pathlib.Path(sys.argv[1]).resolve()
plugin = pathlib.Path(sys.argv[2]).resolve()
def new_socket():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(1.5)
    s.connect(("127.0.0.1", port))
    return s
def ask(sock, data):
    sock.send(data)
    return sock.recv(1200)
def silent(sock, data):
    sock.send(data)
    sock.settimeout(0.2)
    try:
        result=sock.recv(1200)
        raise AssertionError(f"Unexpected response: {result!r}")
    except socket.timeout:
        pass
    finally:
        sock.settimeout(1.5)
def query(sock, opcode, suffix=b""):
    header=b"SAMP"+socket.inet_aton("127.0.0.1")+struct.pack("<H",port)+opcode
    response=ask(sock,header+suffix)
    assert response.startswith(header)
    return response[11:]
def info(s):
    data=query(s,b"i")
    password,count,capacity=struct.unpack_from("<BHH",data)
    assert password==0 and capacity==2
    offset=5; values=[]
    for _ in range(3):
        n=struct.unpack_from("<I",data,offset)[0]; offset+=4
        values.append(data[offset:offset+n].decode()); offset+=n
    assert offset==len(data)
    assert values==["Integration test","Native prototype","Espanol"]
    return count
def join(s,name):
    r=ask(s,b"ME1 HELLO "+name); assert r.startswith(b"ME1 CHALLENGE ")
    r=ask(s,b"ME1 JOIN "+r.split()[2]); assert r.startswith(b"ME1 WELCOME ")
    return r.split()[3]
with tempfile.TemporaryDirectory() as tmp:
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1",0));port=probe.getsockname()[1]
    config=pathlib.Path(tmp)/"test.cfg"
    config.write_text(f"bind=127.0.0.1\nport={port}\nmax_players=2\ntick_rate=40\ntimeout_seconds=5\nhostname=Integration test\nplugin={plugin}\n",encoding="utf-8")
    proc=subprocess.Popen([str(binary),"--config",str(config),"--duration","12"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    try:
        # The startup marker follows a successful bind/module init.
        startup=[]
        while True:
            line=proc.stdout.readline()
            if not line: raise AssertionError("Server exited during startup: "+''.join(startup))
            startup.append(line)
            if "[core] Ready." in line:break
        with contextlib.closing(new_socket()) as a, contextlib.closing(new_socket()) as b, contextlib.closing(new_socket()) as c:
            assert info(a)==0
            assert query(a,b"p",b"abcd")==b"abcd"
            rules=query(a,b"r")
            assert b"legacy_gameplay" in rules and b"unsupported" in rules
            silent(a,b"SAMP")
            silent(a,b"x"*1300)
            silent(a,b"ME1 HELLO name\x00")
            assert ask(a,b"ME1 JOIN bad")==b"ME1 ERR CHALLENGE"
            assert ask(a,b"ME1 HELLO invalid!")==b"ME1 ERR BAD_NAME"
            challenge=ask(a,b"ME1 HELLO First").split()[2]
            assert ask(b,b"ME1 JOIN "+challenge)==b"ME1 ERR CHALLENGE"
            welcome=ask(a,b"ME1 JOIN "+challenge)
            assert welcome.startswith(b"ME1 WELCOME 0 ")
            token=welcome.split()[3]
            assert ask(a,b"ME1 PING "+token)==b"ME1 PONG"
            assert ask(b,b"ME1 PING "+token)==b"ME1 ERR SESSION"
            assert ask(b,b"ME1 HELLO first")==b"ME1 ERR NAME_IN_USE"
            assert ask(a,b"ME1 POS "+token+b" 1 2 3")==b"ME1 OK"
            result=ask(a,b"ME1 GETPOS "+token).split()
            assert result[:2]==[b"ME1",b"POSITION"] and list(map(float,result[2:]))==[1,2,3]
            assert ask(a,b"ME1 POS "+token+b" 999999 0 0")==b"ME1 ERR BAD_POSITION"
            assert ask(a,b"ME1 POS "+token+b" nan 0 0")==b"ME1 ERR BAD_POSITION"
            token2=join(b,b"Second")
            assert info(c)==2
            assert ask(c,b"ME1 HELLO Third")==b"ME1 ERR FULL"
            assert ask(b,b"ME1 QUIT "+token2)==b"ME1 BYE"
            assert info(c)==1
            time.sleep(5.3)
            assert info(c)==0
            assert ask(a,b"ME1 PING "+token)==b"ME1 ERR SESSION"
            token3=join(c,b"Third")
            assert ask(c,b"ME1 QUIT "+token3)==b"ME1 BYE"
        proc.wait(timeout=15)
        output=''.join(startup)+proc.stdout.read()
        assert proc.returncode==0,output
        for marker in ["Sample plugin initialized","First tick received","Sample plugin stopped","Stopped cleanly"]:
            assert marker in output,output
    finally:
        if proc.poll() is None:
            proc.kill();proc.wait()
    config.write_text("port=0\n")
    result=subprocess.run([str(binary),"--config",str(config),"--duration","1"],capture_output=True,text=True,timeout=3)
    assert result.returncode!=0 and "Invalid number" in result.stderr
    config.write_text(f"port={port}\nlegacy_queries=false\n")
    result=subprocess.run([str(binary),"--config",str(config)],input="status\nplayers\nquit\n",capture_output=True,text=True,timeout=3)
    assert result.returncode==0 and "Players 0/" in result.stdout and "No players" in result.stdout and "Stopped cleanly" in result.stdout
print("PASS: queries, malformed packets, challenge, peer/session isolation, player limits, positions, expiry, plugin lifecycle, console and config.")
