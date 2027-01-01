"""NL-MP native session. One worker owns each socket and sequence."""
import math
import re
import socket
import time
from scene_wire import fetch_scene
from motion_wire import parse_motion

class ProtocolError(RuntimeError):
    pass

class SessionLost(ProtocolError):
    pass

class ClientSession:
    def __init__(self, host, port, name):
        if not re.fullmatch(r"[A-Za-z0-9_]{3,24}", name):
            raise ValueError("Nombre: 3-24 letras, números o guiones bajos.")
        if host not in ("127.0.0.1", "localhost") or not 1 <= int(port) <= 65535:
            raise ValueError("Esta versión experimental solo conecta por loopback IPv4.")
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.seq = 0
        self.token = None
        self.lost = False
        self.cursor = 0
        self.name = name
        self.player_id = None
        try:
            self.socket.connect(("127.0.0.1", int(port)))
            challenge = self.exchange("HELLO " + name).split()
            if challenge[:2] != ["ME1", "CHALLENGE"] or len(challenge) != 3 or not re.fullmatch("[0-9a-f]{32}", challenge[2]):
                raise ProtocolError("Respuesta de ingreso inválida.")
            welcome = self.exchange("JOIN " + challenge[2]).split()
            if welcome[:2] != ["ME1", "WELCOME"] or len(welcome) != 4 or not welcome[2].isdigit() or not 0 <= int(welcome[2]) < 256 or not re.fullmatch("[0-9a-f]{32}", welcome[3]):
                raise ProtocolError("Ingreso no confirmado.")
            self.player_id, self.token = int(welcome[2]), welcome[3]
        except BaseException:
            self.socket.close()
            raise

    def exchange(self, command):
        if self.lost or self.socket is None or self.seq >= 2147483647:
            raise SessionLost("Sesión cerrada; vuelve a conectar.")
        if not command.isascii() or len(command) > 316 or any(not 32 <= ord(c) <= 126 for c in command):
            raise ValueError("Solicitud inválida.")
        self.seq += 1
        prefix = f"ME2 {self.seq} "
        packet = (prefix + command).encode("ascii")
        try:
            for _ in range(4):
                self.socket.send(packet)
                deadline = time.monotonic() + .6
                while time.monotonic() < deadline:
                    self.socket.settimeout(max(.001, deadline-time.monotonic()))
                    try:
                        response = self.socket.recv(1233)
                    except TimeoutError:
                        break
                    if len(response) > 1232 or not response.startswith(prefix.encode("ascii")):
                        continue
                    try:
                        reply = response[len(prefix):].decode("ascii")
                    except UnicodeError:
                        continue
                    if not reply.startswith("ME1 "):
                        continue
                    if reply in ("ME1 ERR SESSION", "ME1 ERR SEQUENCE", "ME1 ERR CHALLENGE"):
                        self.lost = True
                        raise SessionLost("Sesión vencida o secuencia inválida.")
                    if reply.startswith("ME1 ERR "):
                        raise ProtocolError(reply[8:])
                    return reply
        except OSError as exc:
            self.lost = True
            raise SessionLost("No se pudo comunicar con el servidor.") from exc
        self.lost = True
        raise SessionLost("Servidor sin respuesta; resultado no confirmado.")

    def request(self, action, args=""):
        return self.exchange(f"{action} {self.token}" + (" " + args if args else ""))

    def capabilities(self):
        try:fields=self.request("CAPS").split()
        except ProtocolError as exc:
            if isinstance(exc,SessionLost) or str(exc)!="UNKNOWN":raise
            return False,0.0
        if len(fields)!=4 or fields[:2]!=["ME1","CAPS"] or fields[2] not in ("0","1"):
            raise ProtocolError("Capacidades inválidas.")
        floor=float(fields[3])
        if not math.isfinite(floor) or abs(floor)>19000:raise ProtocolError("Suelo inválido.")
        return fields[2]=="1",floor

    def motion(self,x=0,y=0,jump=0):
        if not all(isinstance(v,int) for v in (x,y,jump)) or not -1000<=x<=1000 or not -1000<=y<=1000 or jump not in (0,1):
            raise ValueError("Intención de movimiento inválida.")
        try:return parse_motion(self.request("MOTION",f"{x} {y} {jump}"),self.player_id)
        except ValueError as exc:raise ProtocolError("Respuesta de movimiento inválida.") from exc

    def position(self):
        reply = self.request("GETPOS").split()
        if len(reply) != 5 or reply[:2] != ["ME1", "POSITION"]:
            raise ProtocolError("Posición inválida.")
        result = tuple(map(float, reply[2:]))
        if any(not math.isfinite(x) or abs(x) > 20000 for x in result):
            raise ProtocolError("Coordenadas inválidas.")
        return result

    def set_position(self, x, y, z):
        if any(not math.isfinite(v) or abs(v) > 20000 for v in (x,y,z)):
            raise ValueError("Posición fuera del límite.")
        if self.request("POS", f"{x:.5f} {y:.5f} {z:.5f}") != "ME1 OK":
            raise ProtocolError("Movimiento rechazado.")
        return self.position()

    def move(self, dx, dy):
        x,y,z = self.position()
        return self.set_position(x+dx,y+dy,z)

    def send_text(self, text):
        try:
            encoded = text.encode("cp1252")
        except UnicodeEncodeError as exc:
            raise ValueError("Texto no compatible con Windows-1252.") from exc
        if not text.strip() or not 1 <= len(encoded) <= 120 or any(x < 32 or x == 127 for x in encoded):
            raise ValueError("Escribe entre 1 y 120 caracteres válidos.")
        action = "COMMANDHEX" if text.startswith("/") else "SAYHEX"
        if self.request(action,encoded.hex()) != "ME1 OK":
            raise ProtocolError("Mensaje no confirmado.")

    def messages(self):
        # UI pages are bounded; read chat serial independently of HUD pagination.
        lines = self.request("UI", f"0 {self.cursor}").splitlines()
        header = lines[0].split()
        if len(header) != 4 or header[:2] != ["ME1","UI"] or not all(s.isdigit() for s in header[2:]):
            raise ProtocolError("Respuesta de chat inválida.")
        latest = int(header[3])
        if not self.cursor <= latest <= 4294967295:
            raise ProtocolError("Cursor de chat inválido.")
        messages = []
        previous = self.cursor
        for line in lines[1:]:
            fields = line.split()
            if not fields or fields[0] != "M":
                continue
            if len(fields) not in (3,4) or not fields[1].isdigit() or not previous < int(fields[1]) <= latest or len(fields[2]) > 400:
                raise ProtocolError("Mensaje inválido.")
            previous = int(fields[1])
            data = bytes.fromhex(fields[2])
            try:
                value = data.decode("utf-8")
            except UnicodeDecodeError:
                value = data.decode("cp1252", errors="replace")
            color = int(fields[3]) if len(fields) == 4 else 0xffffffff
            if not 0 <= color <= 0xffffffff:
                raise ProtocolError("Color inválido.")
            messages.append((previous,value,color))
        if previous != latest:
            raise ProtocolError("Cursor de chat incompleto.")
        self.cursor = latest
        return messages

    def scene(self):
        return fetch_scene(self.exchange, self.token)

    def close(self):
        if self.socket is None:
            return
        try:
            if self.token and not self.lost:
                self.request("QUIT")
        except (ProtocolError, OSError):
            pass
        finally:
            self.socket.close()
            self.socket = None
