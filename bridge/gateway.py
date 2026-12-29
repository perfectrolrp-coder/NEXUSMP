#!/usr/bin/env python3
"""Optional local transition gateway. Legacy server owns the game connection.

No SA-MP or open.mp transport is implemented here; HTTP events are converted to
standalone ME2 sessions. Bound to loopback only. Trusted filterscript only.
"""
from __future__ import annotations
import argparse
import hmac
import math
import re
import socket
import time
from dataclasses import dataclass
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from urllib.parse import parse_qs

NAME = re.compile(r"[A-Za-z0-9_]{3,24}\Z")
KEY = re.compile(r"[0-9a-f]{64}\Z")
MAX_SLOT = 1000
MAX_ACTIVE = 24
MAX_INT = 2**31-1
MAX_DIALOG_BODY=1024
EMPTY_DIALOG="0 0 0 - - - -"
EMPTY_GTEXT="0 0 0 -"
class GatewayError(Exception): pass

def uint(value: str, hi=MAX_INT):
    if not value or not value.isascii() or not value.isdecimal() or len(value)>10:
        raise GatewayError("invalid number")
    n=int(value)
    if n>hi: raise GatewayError("number too large")
    return n

def decode_text(raw: str, limit: int, multiline=False):
    if len(raw)>limit*2 or not re.fullmatch(r"(?:[0-9A-Fa-f]{2})*",raw):
        raise GatewayError("bad hex")
    result=bytes.fromhex(raw)
    if any((c<32 and not (multiline and c in (9,10,13))) or c==127 for c in result):
        raise GatewayError("invalid control byte")
    return result.decode("latin1")

@dataclass
class Entry:
    generation:int
    sequence:int
    sock:socket.socket|None=None
    engine_id:int=-1
    token:str=""
    updated:float=0
    closed:bool=False
    name:str=""
    message_base:int=0
    wire_sequence:int=0
    epoch:int=0
    ui_enabled:bool=False
    dialog_serial:int=0
    dialog_style:int=0
    def close(self):
        if self.sock:
            self.sock.close()
            self.sock=None

class Bridge:
    def __init__(self,server_port:int,allow_ui=False):
        self.server_port=server_port
        self.allow_ui=allow_ui
        self.boot=None
        self.entries:dict[int,Entry]={}

    @staticmethod
    def ask(entry:Entry,command:str):
        if not entry.sock:raise GatewayError("not connected")
        if entry.wire_sequence>=MAX_INT:
            entry.close();raise GatewayError("sequence exhausted")
        seq=entry.wire_sequence+1
        prefix=f"ME2 {seq} "
        wire=(prefix+command).encode("ascii")
        if len(wire)>336:raise GatewayError("packet too large")
        entry.wire_sequence=seq
        try:
            for _ in range(3):
                entry.sock.send(wire)
                end=time.monotonic()+.25
                while time.monotonic()<end:
                    entry.sock.settimeout(max(.001,end-time.monotonic()))
                    try:raw=entry.sock.recv(1220)
                    except socket.timeout:break
                    if len(raw)>1216:raise GatewayError("oversized response")
                    reply=raw.decode("ascii")
                    if reply.startswith(prefix+"ME1 "):return reply[len(prefix):]
            raise GatewayError("engine response uncertain; session closed")
        except (OSError,GatewayError,UnicodeError):
            # Never replay a mutation on a new connection after an uncertain outcome.
            entry.close();entry.token="";entry.engine_id=-1
            raise

    def disconnect(self,e:Entry):
        try:
            if e.sock and e.token:self.ask(e,"QUIT "+e.token)
        except (OSError,GatewayError,UnicodeError):pass
        finally:e.close();e.token="";e.engine_id=-1

    def connect(self,e:Entry,name:str):
        if sum(x.sock is not None for x in self.entries.values())>=MAX_ACTIVE:
            raise GatewayError("gateway full")
        e.close()
        s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.settimeout(.8);s.connect(("127.0.0.1",self.server_port))
        e.sock=s;e.token="";e.engine_id=-1;e.wire_sequence=0;e.ui_enabled=False;e.dialog_serial=0
        try:
            r=self.ask(e,"HELLO "+name).split()
            if len(r)!=3 or r[:2]!=["ME1","CHALLENGE"]:raise GatewayError("engine rejected hello")
            r=self.ask(e,"JOIN "+r[2]).split()
            if len(r)!=4 or r[:2]!=["ME1","WELCOME"]:raise GatewayError("engine rejected join")
            e.engine_id=uint(r[2],255);e.token=r[3];e.name=name
            if e.epoch>=MAX_INT:raise GatewayError("epoch exhausted")
            e.epoch+=1
        except Exception:
            e.close();raise

    def expire(self):
        now=time.monotonic()
        for e in self.entries.values():
            if e.sock and now-e.updated>10:
                self.disconnect(e) # allow reconnect for active generation
    @staticmethod
    def field(raw,limit,multiline=False):
        """Return validated hexadecimal token and its decoded byte count."""
        if raw=="-":return "",0
        value=decode_text(raw,limit,multiline)
        if not value:raise GatewayError("empty token")
        return raw.lower(),len(value)

    def legacy_dialog(self,e:Entry):
        # Gather bounded pages atomically by checking immutable metadata and serial.
        cursor=0;meta=None;body=[];total=0
        for _ in range(4):
            raw=self.ask(e,f"LDIALOG {e.token} {cursor}").split()
            if raw==["ME1","LDIALOG","-"]:return EMPTY_DIALOG,0,0
            if len(raw)!=10 or raw[:2]!=["ME1","LDIALOG"]:raise GatewayError("invalid dialog page")
            did,serial,style,nxt=(uint(raw[2],32767),uint(raw[3],MAX_INT),uint(raw[4],5),uint(raw[5],4096))
            # Never relay password dialogs, and never truncate an oversized body.
            if not serial or style==3:return EMPTY_DIALOG,0,0
            header=tuple(self.field(v,lim)[0] or "-" for v,lim in zip(raw[6:9],(64,32,32)))
            current=(did,serial,style,*header)
            if meta is None:meta=current
            elif meta!=current:return EMPTY_DIALOG,0,0
            chunk,count=self.field(raw[9],350,True)
            if total+count>MAX_DIALOG_BODY:return EMPTY_DIALOG,0,0
            total+=count;body.append(chunk)
            if not nxt:
                h1,h2,h3=header
                return f"{serial} {did} {style} {h1} {h2} {h3} {''.join(body) or '-'}",serial,style
            if not count or nxt!=cursor+count or nxt>=MAX_DIALOG_BODY:return EMPTY_DIALOG,0,0
            cursor=nxt
        return EMPTY_DIALOG,0,0

    def game_text(self,e:Entry):
        raw=self.ask(e,f"GTEXT {e.token}").split()
        if raw==["ME1","GTEXT","-"]:return EMPTY_GTEXT
        if len(raw)!=6 or raw[:2]!=["ME1","GTEXT"]:raise GatewayError("invalid gametext")
        serial=uint(raw[2],MAX_INT);remaining=uint(raw[3],60000);style=uint(raw[4],6)
        text,count=self.field(raw[5],144)
        if not serial or not remaining or not count:return EMPTY_GTEXT
        return f"{serial} {remaining} {style} {text}"

    def sync(self,fields:dict[str,str]):
        boot=uint(fields["boot"])
        slot=uint(fields["slot"],MAX_SLOT-1)
        gen=uint(fields["gen"])
        seq=uint(fields["seq"])
        after=uint(fields.get("after","0"))
        op=fields["op"]
        if op not in {"sync","leave","chat","command","dialog"} or not boot or not gen or not seq:
            raise GatewayError("invalid event")
        # Validate payload before mutating session state, including tombstones.
        name="";position=None;text="";ui_request=False
        if op=="sync":
            ui=fields.get("ui","0")
            if ui not in ("0","1") or (ui=="1" and not self.allow_ui):raise GatewayError("UI mode unavailable")
            ui_request=ui=="1"
            name=decode_text(fields["name"],24)
            if not NAME.fullmatch(name):raise GatewayError("unsupported name")
            position=tuple(float(fields[k]) for k in ("x","y","z"))
            if any(not math.isfinite(n) or abs(n)>20000 for n in position):raise GatewayError("bad position")
        elif op in {"chat","command"}:
            text=decode_text(fields["text"],120)
            if not text.strip() or (op=="command" and not text.startswith("/")):raise GatewayError("bad text")
        elif op=="dialog":
            if not self.allow_ui:raise GatewayError("UI mode unavailable")
            epoch=uint(fields["epoch"]);serial=uint(fields["serial"]);accepted=uint(fields["accepted"],1)
            item=fields["listitem"]
            listitem=-1 if item=="-1" else uint(item,4096)
            encoded=fields["text"]
            if encoded=="-":text=""
            else:text=decode_text(encoded,120)
            if not epoch or not serial:raise GatewayError("bad dialog")
        if self.boot is None:self.boot=boot
        if boot!=self.boot:raise GatewayError("restart gateway for new host instance")
        cur=self.entries.get(slot)
        if cur and gen<cur.generation:raise GatewayError("stale generation")
        if cur and gen==cur.generation and (seq<=cur.sequence or cur.closed):raise GatewayError("stale event")
        if op=="dialog" and (cur is None or gen!=cur.generation or not cur.sock or not cur.ui_enabled or
                               epoch!=cur.epoch or serial!=cur.dialog_serial):
            raise GatewayError("dialog not exposed in active session")
        if cur is None or gen!=cur.generation:
            if cur:self.disconnect(cur)
            cur=Entry(gen,0);self.entries[slot]=cur
        cur.sequence=seq;cur.updated=time.monotonic()
        if op=="leave":
            self.disconnect(cur);cur.closed=True
            return f"OK {gen} {seq} -1 0 -"
        if op in {"chat","command"}:
            if not cur.sock:raise GatewayError("synchronize first")
            result=self.ask(cur,("SAYHEX" if op=="chat" else "COMMANDHEX")+" "+cur.token+" "+fields["text"])
            if result=="ME1 ERR SESSION":self.disconnect(cur);raise GatewayError("session expired")
            if result!="ME1 OK":raise GatewayError("engine rejected event")
            return f"OK {gen} {seq} {cur.engine_id} 0 -"
        if op=="dialog":
            # The engine is authoritative for the serial, acceptance and list index.
            cur.dialog_serial=0
            result=self.ask(cur,f"DRESPHEX {cur.token} {serial} {accepted} {listitem} {encoded or '-'}")
            if result!="ME1 OK":raise GatewayError("engine rejected dialog response")
            return f"OK {gen} {seq} {cur.engine_id} 0 -"
        assert position is not None
        if cur.sock and cur.name!=name:self.disconnect(cur)
        if not cur.sock:
            self.connect(cur,name);cur.message_base=after
        reply=self.ask(cur,"POS "+cur.token+" "+" ".join(f"{n:.4f}" for n in position))
        if reply=="ME1 ERR SESSION":self.disconnect(cur);raise GatewayError("session expired")
        # Frozen/dead may legitimately reject movement; still poll messages.
        if reply not in ("ME1 OK","ME1 ERR BAD_POSITION"):raise GatewayError("engine rejected position")
        ui=self.ask(cur,f"UI {cur.token} 0 {max(0,after-cur.message_base)}")
        if ui=="ME1 ERR SESSION":self.disconnect(cur);raise GatewayError("session expired")
        if not ui.startswith("ME1 UI "):raise GatewayError("engine UI response")
        # Existing UI may omit messages when a large dialog/HUD fills the page.
        # One public message per response, acknowledged by next host sync.
        message_seq=0;msg="-";color=0xffffffff
        for row in ui.splitlines()[1:]:
            parts=row.split()
            if len(parts) in (3,4) and parts[0]=="M":
                candidate=uint(parts[1])+cur.message_base;encoded=parts[2]
                if after<candidate<=MAX_INT and len(encoded)<=400 and re.fullmatch(r"[0-9a-f]{2,400}",encoded) and len(encoded)%2==0:
                    message_seq=candidate;msg=encoded
                    color=uint(parts[3],2**32-1) if len(parts)==4 else 0xffffffff
                    break
        if not ui_request:
            cur.ui_enabled=False;cur.dialog_serial=0
            return f"OK {gen} {seq} {cur.engine_id} {message_seq} {msg}"+(f" {color:08x}" if message_seq else "")
        dialog,serial,style=self.legacy_dialog(cur)
        gtext=self.game_text(cur)
        cur.ui_enabled=True;cur.dialog_serial=serial;cur.dialog_style=style
        return f"OKUI {gen} {seq} {cur.engine_id} {cur.epoch} {message_seq} {msg} {color:08x} {dialog} {gtext}"

def handler(bridge:Bridge,key:str):
    class Handler(BaseHTTPRequestHandler):
        def setup(self):
            super().setup();self.connection.settimeout(2)
        def log_message(self,*args):pass # request bodies and key never logged
        def reply(self,status:int,body:str):
            data=body.encode("ascii")
            self.send_response(status);self.send_header("Content-Type","text/plain");self.send_header("Content-Length",str(len(data)));self.end_headers();self.wfile.write(data)
        def do_POST(self):
            if self.path!="/event" or self.headers.get("Transfer-Encoding"):self.reply(404,"ERR");return
            try:
                raw_len=self.headers.get("Content-Length","")
                if len(raw_len)>4 or not raw_len.isdecimal():raise GatewayError("bad length")
                n=int(raw_len)
                if n<1 or n>2048:raise GatewayError("bad length")
                body=self.rfile.read(n).decode("ascii")
                items=parse_qs(body,strict_parsing=True,keep_blank_values=True,max_num_fields=16)
                if any(len(v)!=1 for v in items.values()):raise GatewayError("duplicate key")
                f={k:v[0] for k,v in items.items()}
                if not hmac.compare_digest(f.pop("key",""),key):self.reply(403,"ERR");return
                bridge.expire()
                output=bridge.sync(f)
                self.reply(200,output)
            except (ValueError,KeyError,GatewayError,UnicodeError,OSError):
                self.reply(409,"ERR")
    return Handler

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--key-file",type=Path,required=True)
    p.add_argument("--port",type=int,default=8765);p.add_argument("--engine-port",type=int,default=7777)
    p.add_argument("--ui",action="store_true",help="explicitly allow bridge-owned dialogs and GameText")
    args=p.parse_args();key=args.key_file.read_text(encoding="ascii").strip()
    if not KEY.fullmatch(key):p.error("invalid key file; run prepare_gateway.py")
    if not (1024<=args.port<=65535 and 1<=args.engine_port<=65535):p.error("bad port")
    b=Bridge(args.engine_port,args.ui)
    with HTTPServer(("127.0.0.1",args.port),handler(b,key)) as server:
        server.timeout=.25
        print(f"Gateway ready on 127.0.0.1:{args.port} -> ME2 :{args.engine_port}",flush=True)
        try:
            while True:server.handle_request();b.expire()
        except KeyboardInterrupt:pass
        finally:
            for e in b.entries.values():b.disconnect(e)
if __name__=="__main__":main()
