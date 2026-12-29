#!/usr/bin/env python3
"""Development-only ME1 UDP client. No graphics or GTA integration."""
import argparse
import socket
import time
from scene_client import fetch_scene, SceneError

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--host",default="127.0.0.1")
    parser.add_argument("--port",type=int,default=7777)
    parser.add_argument("--name",default="Tester")
    parser.add_argument("--drive",action="store_true",help="Attempt to enter a visible vehicle, move and leave.")
    parser.add_argument("--interactive",action="store_true",help="Interactive ASCII commands after joining.")
    parser.add_argument("--reliable",action="store_true",help="Use ME2 with retransmission and duplicate suppression")
    args=parser.parse_args()
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
        sock.settimeout(2);sock.connect((args.host,args.port))
        seq=0
        uncertain=False
        def exchange(command):
            nonlocal seq,uncertain
            if not args.reliable:
                sock.send(("ME1 "+command).encode("ascii"))
                response=sock.recv(1200).decode("ascii")
            else:
                seq+=1
                prefix=f"ME2 {seq} "
                packet=(prefix+command).encode("ascii")
                for _ in range(4):
                    sock.send(packet);deadline=time.monotonic()+.6
                    while time.monotonic()<deadline:
                        sock.settimeout(max(.001,deadline-time.monotonic()))
                        try:raw=sock.recv(1232).decode("ascii")
                        except TimeoutError:break
                        if raw.startswith(prefix):
                            response=raw[len(prefix):];break
                    else:continue
                    if 'response' in locals():break
                else:
                    uncertain=True
                    raise TimeoutError("ME2 response unavailable; command outcome uncertain")
            print(response)
            return response
        challenge=exchange("HELLO "+args.name).split()
        if len(challenge)!=3 or challenge[:2]!=["ME1","CHALLENGE"]:raise SystemExit("Handshake rejected")
        welcome=exchange("JOIN "+challenge[2]).split()
        if len(welcome)!=4 or welcome[:2]!=["ME1","WELCOME"]:raise SystemExit("Join rejected")
        token=welcome[3]
        def view():
            cursor=0;rows=[]
            for _ in range(400):
                msg=exchange(f"VIEW {token} {cursor}").splitlines()
                header=msg[0].split()
                if len(header)!=6 or header[:2]!=["ME1","VIEW"]:return rows
                next_cursor=int(header[2])
                if int(header[5])!=len(msg)-1:raise RuntimeError("Invalid view page")
                rows.extend(line.split() for line in msg[1:])
                if not next_cursor:return rows
                if next_cursor<=cursor:raise RuntimeError("Invalid view cursor")
                cursor=next_cursor
            raise RuntimeError("Too many pages")
        def ui():
            cursor=0;after=ui.after
            for _ in range(40):
                response=exchange(f"UI {token} {cursor} {after}").splitlines()
                header=response[0].split()
                if header[:2]!=["ME1","UI"]:return
                next_cursor,after=map(int,header[2:]);ui.after=max(ui.after,after)
                for row in response[1:]:
                    fields=row.split()
                    def dec(value):return "" if value=="-" else bytes.fromhex(value).decode("utf-8",errors="replace")
                    if fields[0]=="D" and fields[1]!="-":print(f"Dialog #{fields[1]} (serial {fields[2]}): {dec(fields[3])} | {dec(fields[4])}")
                    elif fields[0]=="H":print(f"HUD {fields[1]} ({fields[2]}, {fields[3]}): {dec(fields[4])}")
                    elif fields[0]=="M":print(f"Message: {dec(fields[2])}")
                if not next_cursor:return
                if next_cursor<=cursor:raise RuntimeError("Invalid UI cursor")
                cursor=next_cursor
            raise RuntimeError("Too many UI pages")
        ui.after=0
        try:
            exchange("PING "+token)
            exchange("GETPOS "+token)
            exchange("STATE "+token)
            rows=view()
            vehicle=next((r for r in rows if r[0]=="V" and r[-1]=="-1"),None)
            if args.drive and vehicle and exchange("ENTER "+token+" "+vehicle[1])=="ME1 OK":
                x,y,z=map(float,vehicle[3:6])
                exchange(f"POS {token} {x+1} {y} {z}")
                exchange("STATE "+token)
                view()
                exchange("EXIT "+token)
            elif not args.drive:
                exchange("POS "+token+" 100 200 15")
            exchange("GETPOS "+token)
            exchange("SAY "+token+" Hello engine")
            exchange("PROFILE "+token)
            exchange("LOADOUT "+token)
            ui()
            if args.interactive:
                previous_scene=None
                print("Commands: profile, loadout, view, scene, dynamic, pickup ID, ui, ldialog, ptd, dresp SERIAL 0|1 ITEM TEXT, pos X Y Z, say TEXT, command /help, resp SERIAL 0|1 TEXT, select ID, attack ID, spawn, enter ID, exit, ping, quit. Send ping before idle timeout.")
                while True:
                    try:line=input("me1> ").strip()
                    except (EOFError,KeyboardInterrupt):break
                    if not line:continue
                    cmd,_,rest=line.partition(" ");cmd=cmd.lower()
                    if cmd=="quit":break
                    if cmd=="view":view();continue
                    if cmd=="scene":
                        try:
                            current=fetch_scene(exchange,token)
                            added,removed,changed=current.delta(previous_scene)
                            previous_scene=current
                            print(f"Scene {current.serial}: {len(current.rows)} entities; +{len(added)} -{len(removed)} ~{len(changed)}")
                        except SceneError as e:
                            print(f"Scene discarded: {e}")
                        continue
                    if cmd=="dynamic":
                        cursor=0
                        for _ in range(8192):
                            response=exchange(f"DYNAMIC {token} {cursor}")
                            header=response.split(" | ")[0].split()
                            if len(header)!=3 or header[:2]!=["ME1","DYNAMIC"]:break
                            nxt=int(header[2])
                            if not nxt:break
                            if nxt<=cursor:raise RuntimeError("Invalid dynamic cursor")
                            cursor=nxt
                        continue
                    if cmd=="pickup" and len(line.split())==2:
                        exchange(f"PICKUP {token} {line.split()[1]}");continue
                    if cmd=="ui":ui();continue
                    if cmd=="ldialog":
                        cursor=0;fragments=[]
                        for _ in range(16):
                            row=exchange(f"LDIALOG {token} {cursor}").split()
                            if len(row)<10:break
                            decode=lambda value:"" if value=="-" else bytes.fromhex(value).decode("utf-8",errors="replace")
                            fragments.append(decode(row[9]))
                            cursor=int(row[5])
                            if not cursor:
                                print(f"Legacy dialog id={row[2]}, serial={row[3]}, style={row[4]}: {decode(row[6])}")
                                print("".join(fragments));break
                        continue
                    if cmd=="ptd":
                        cursor=0
                        for _ in range(256):
                            row=exchange(f"PTD {token} {cursor}").split()
                            if row[:2]!=["ME1","PTD"] or len(row)<5:break
                            print("PTD",row[3],"" if row[-1]=="-" else bytes.fromhex(row[-1]).decode("utf-8",errors="replace"))
                            cursor=int(row[2])
                            if not cursor:break
                        continue
                    if cmd not in {"profile","loadout","pos","say","command","resp","dresp","select","attack","spawn","enter","exit","ping","detail","state","getpos"}:
                        print("Unknown command");continue
                    exchange(cmd.upper()+" "+token+(" "+rest if rest else ""))
        finally:
            if not uncertain:
                try:exchange("QUIT "+token)
                except (TimeoutError,OSError):pass
if __name__=="__main__":
    main()
