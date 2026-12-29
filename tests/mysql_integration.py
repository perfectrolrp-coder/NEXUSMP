#!/usr/bin/env python3
"""Real AMX + real dynamically loaded Connector/C against a fixture MySQL wire peer.
Not a real SQL server: responses are fixed to validate the interface and network path."""
import ctypes, socket, struct, subprocess, sys, tempfile, threading, time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
BIN,CC=map(lambda x:Path(x).resolve(),sys.argv[1:3])
try: ctypes.CDLL("libmariadb.dll" if sys.platform=="win32" else "libmariadb.so.3")
except OSError:
    print("SKIP: MariaDB Connector/C absent");sys.exit(77)

def exact(s,n):
    out=b""
    while len(out)<n:
        chunk=s.recv(n-len(out))
        if not chunk:raise EOFError
        out+=chunk
    return out
def read(s):
    h=exact(s,4);return h[3],exact(s,int.from_bytes(h[:3],"little"))
def send(s,n,data):
    s.sendall(len(data).to_bytes(3,"little")+bytes([n])+data)
def ls(x):return bytes([len(x)])+x
def ok(affected=0,insert=0):return b"\x00"+bytes([affected,insert])+b"\x02\x00\x00\x00"
def result(s,columns,rows):
    send(s,1,bytes([len(columns)]))
    for i,col in enumerate(columns,2):
        body=b"".join(ls(x) for x in (b"def",b"db",b"t",b"t",col,col))
        body+=b"\x0c"+struct.pack("<HIBHB",63,8191,253,0,0)+b"\x00\x00"
        send(s,i,body)
    seq=2+len(columns)
    send(s,seq,b"\xfe\x00\x00\x02\x00");seq+=1
    for row in rows:
        send(s,seq,b"".join(b"\xfb" if x is None else ls(x) for x in row));seq+=1
    send(s,seq,b"\xfe\x00\x00\x02\x00")
class Fixture:
    def __init__(self):
        self.listener=socket.socket();self.listener.bind(("127.0.0.1",0));self.listener.listen(1)
        self.port=self.listener.getsockname()[1];self.error=None;self.queries=[];self.slow=threading.Event()
        self.thread=threading.Thread(target=self.run,daemon=True);self.thread.start()
    def run(self):
        try:
            self.listener.settimeout(10)
            with self.listener.accept()[0] as conn:
                conn.settimeout(10)
                caps=0x0008a20d
                greet=b"\x0a10.11.0-MariaDB-fixture\x00"+struct.pack("<I",1)+b"12345678\x00"+struct.pack("<H",caps&65535)+b"\x2d\x02\x00"+struct.pack("<H",caps>>16)+b"\x15"+b"\x00"*10+b"abcdefghijkL\x00mysql_native_password\x00"
                send(conn,0,greet)
                _,auth=read(conn)
                assert len(auth)>=32 and b"tester\x00" in auth
                send(conn,2,ok())
                while True:
                    _,data=read(conn)
                    if data[0]==1:return
                    if data[0]==2:send(conn,1,ok());continue
                    assert data[0]==3,data
                    sql=data[1:];self.queries.append(sql)
                    if sql==b"SELECT slow":
                        self.slow.set();time.sleep(.7)
                        result(conn,[b"id",b"name",b"ratio",b"nullable"],[[b"42",b"\xe9\xf1",b"1.25",None]])
                    elif sql==b"SELECT error":
                        send(conn,1,b"\xff"+struct.pack("<H",1064)+b"#42000fixture syntax error")
                    elif sql==b"SELECT sync":
                        result(conn,[b"score"],[[b"17"]])
                    elif sql==b"INSERT fixture":send(conn,1,ok(1,42))
                    else:send(conn,1,ok())
        except EOFError: pass
        except Exception as e:self.error=e
        finally:self.listener.close()
    def check(self):
        self.thread.join(5)
        assert not self.thread.is_alive(),"fixture still running"
        assert self.error is None,self.error
        assert self.queries.count(b"SELECT slow")==1
        assert self.queries.count(b"SELECT error")==1
        assert b"SELECT sync" in self.queries and b"INSERT fixture" in self.queries

PAWN=r'''
#include <nexus>
new MySQL:db;
new Cache:saved;
forward Loaded(number, const text[]);
public Loaded(number, const text[])
{
    assert(number==7 && !strcmp(text,"copied"));
    assert(cache_num_rows()==1 && cache_num_fields()==4 && cache_num_results()==1);
    new value, string[16], Float:ratio, bool:isnull;
    assert(cache_get_value_name_int(0,"id",value) && value==42);
    assert(cache_get_value_name(0,"name",string) && string[0]==233 && string[1]==241 && string[2]==0);
    assert(cache_get_value_index_float(0,2,ratio) && ratio==1.25);
    assert(cache_is_value_name_null(0,"nullable",isnull) && isnull);
    assert(!cache_get_value_name_int(8,"id",value) && value==42);
    assert(!cache_get_value_name_int(0,"ratio",value) && value==42);
    assert(cache_get_field_name(1,string) && !strcmp(string,"name"));
    saved=cache_save();assert(saved!=MYSQL_INVALID_CACHE);
    EngineLog("ASYNC_OK");
    assert(mysql_tquery(db,"SELECT error"));
    return 1;
}
public OnQueryError(errorid,const error[],const callback[],const query[],MySQL:handle)
{
    assert(errorid==1064 && handle==db && !strcmp(query,"SELECT error"));
    assert(!cache_is_any_active() && !strcmp(callback,"") && strlen(error));
    assert(mysql_errno(db)==1064);
    assert(cache_set_active(saved));
    new v;assert(cache_get_value_name_int(0,"id",v) && v==42);
    assert(cache_delete(saved) && !cache_is_valid(saved));
    assert(mysql_unprocessed_queries(db)==0);
    assert(mysql_close(db));EngineLog("ERROR_OK");return 1;
}
main(){}
public OnGameModeInit()
{
    new MySQLOpt:opt=mysql_init_options();
    assert(mysql_set_option(opt,SERVER_PORT,TESTPORT));
    assert(!mysql_set_option(opt,MULTI_STATEMENTS,1));
    assert(mysql_connect("192.0.2.1","tester","pass","db",opt)==MYSQL_INVALID_HANDLE);
    db=mysql_connect("127.0.0.1","tester","pass","db",opt);
    if(db==MYSQL_INVALID_HANDLE){new message[200];mysql_error(message,sizeof message,MYSQL_INVALID_HANDLE);EngineLog(message);}
    assert(db!=MYSQL_INVALID_HANDLE && mysql_errno(db)==0);
    new charset[32]; assert(mysql_set_charset("latin1",db));
    assert(mysql_get_charset(charset,sizeof charset,db) && !strcmp(charset,"latin1"));
    new Cache:c=mysql_query(db,"SELECT sync");
    assert(c!=MYSQL_INVALID_CACHE && cache_num_rows()==1);
    new value;assert(cache_get_value_index_int(0,0,value) && value==17);
    assert(cache_delete(c));
    c=mysql_query(db,"INSERT fixture");
    assert(c!=MYSQL_INVALID_CACHE && cache_insert_id()==42 && cache_affected_rows()==1);
    assert(cache_delete(c));
    new escaped[32], query[64], text[]="copied";
    assert(mysql_escape_string("O'Reilly",escaped,sizeof escaped,db));
    assert(mysql_format(db,query,sizeof query,"SELECT '%e', %d","O'Reilly",7)>0);
    assert(strfind(query,escaped)>=0);
    new num=7;assert(mysql_tquery(db,"SELECT slow","Loaded","is",num,text));
    num=99;text[0]='X';
    assert(!mysql_close(db));
    EngineLog("SQL_START");return 1;
}
'''
def port_udp():
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:s.bind(("127.0.0.1",0));return s.getsockname()[1]
with tempfile.TemporaryDirectory() as d:
    p=Path(d);fixture=Fixture();port=port_udp()
    src=p/"test.pwn";src.write_text(PAWN.replace("TESTPORT",str(fixture.port)),encoding="ascii")
    amx=p/"test.amx"
    cmd=[str(CC),str(src),f"-i{ROOT/'sdk/pawn/include'}",f"-i{ROOT/'third_party/pawn/include'}",f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-d2","-O2",f"-o{amx}"]
    out=subprocess.run(cmd,capture_output=True,text=True);assert out.returncode==0,out.stdout+out.stderr
    cfg=p/"server.cfg";cfg.write_text(f"bind=127.0.0.1\nport={port}\npawn_script={amx}\nmysql_enabled=true\n",encoding="ascii")
    proc=subprocess.Popen([str(BIN),"--config",str(cfg),"--duration","3"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    prefix=""
    try:
        until=time.monotonic()+12
        while time.monotonic()<until:
            line=proc.stdout.readline();prefix+=line
            if "[core] Ready." in line:break
            if not line:raise AssertionError(prefix)
        assert "SQL_START" in prefix and fixture.slow.wait(2),prefix
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
            s.settimeout(.4);s.sendto(b"ME1 HELLO sqltester",("127.0.0.1",port))
            reply=s.recv(256);assert reply.startswith(b"ME1 CHALLENGE "),reply
        log=prefix+proc.communicate(timeout=12)[0];assert proc.returncode==0 and "ASYNC_OK" in log and "ERROR_OK" in log and "Gamemode disabled" not in log,log
        fixture.check()
        print("PASS real connector, sync/async AMX, responsive UDP, errors, cache, copied parameters, extended bytes")
    finally:
        if proc.poll() is None:proc.kill();proc.wait()
