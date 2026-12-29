#!/usr/bin/env python3
"""Read-only legacy browser diagnostic, not a game client."""
import argparse, json, socket, struct, secrets, time

def decode(op, data):
    if len(data)>1189: raise ValueError('oversized response')
    pos=0
    def take(n):
        nonlocal pos
        if n>len(data)-pos: raise ValueError('truncated response')
        value=data[pos:pos+n]; pos+=n; return value
    def num(n,signed=False): return int.from_bytes(take(n),'little',signed=signed)
    def string(n): return take(num(n)).decode('latin-1')
    if op=='i':
        result=dict(password=num(1),players=num(2),capacity=num(2),hostname=string(4),gamemode=string(4),language=string(4))
    elif op=='r':
        result={}
        for _ in range(num(2)):
            k,v=string(1),string(1)
            if k in result: raise ValueError('duplicate rule')
            result[k]=v
    elif op in ('c','d'):
        result=[]
        for _ in range(num(2)):
            row={'id':num(1)} if op=='d' else {}
            row.update(name=string(1),score=num(4,True))
            if op=='d': row['ping_ms']=num(4)
            result.append(row)
    else: raise ValueError('unsupported opcode')
    if pos!=len(data): raise ValueError('trailing bytes')
    return result

def query(host,port,op,timeout=1):
    if op not in ('i','r','c','d','p'): raise ValueError('unsupported opcode')
    if not isinstance(port,int) or not 1<=port<=65535: raise ValueError("invalid port")
    if not 0<timeout<=60: raise ValueError("invalid timeout")
    ip=socket.gethostbyname(host)
    header=b'SAMP'+socket.inet_aton(ip)+struct.pack('<H',port)+op.encode('ascii')
    nonce=secrets.token_bytes(4) if op=='p' else b''
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
        s.settimeout(timeout); s.connect((ip,port)); start=time.monotonic()
        s.send(header+nonce); response=s.recv(1201)
    if len(response)>1200: raise ValueError("oversized response")
    if not response.startswith(header): raise ValueError('header mismatch')
    if op=='p':
        if response[11:]!=nonce: raise ValueError('nonce mismatch')
        return {'rtt_ms':round((time.monotonic()-start)*1000,2)}
    return decode(op,response[11:])

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('--host',default='127.0.0.1'); p.add_argument('--port',type=int,default=7777); p.add_argument('--players',action='store_true'); a=p.parse_args()
    if not 1<=a.port<=65535: p.error('invalid port')
    result={}; failed=False
    for op in ('i','r','p','d') if a.players else ('i','r','p'):
        try: result[op]=query(a.host,a.port,op)
        except (OSError,ValueError) as e: result[op]={'error':str(e)}; failed=True
    print(json.dumps(result,indent=2)); return int(failed)
if __name__=='__main__': raise SystemExit(main())
