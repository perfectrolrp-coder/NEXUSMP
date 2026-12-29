import pathlib,socket,subprocess,sys,tempfile
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from legacy_browser import query,decode
for op,payload in [('i',b'\0'),('r',b'\1\0\xff'),('c',b'\0\0x'),('d',b'\1\0'),('r',b'\2\0\1a\1b\1a\1c')]:
    try: decode(op,payload)
    except ValueError: pass
    else: raise AssertionError('malformed packet accepted')
assert decode('c',b'\1\0\1\xe9\xff\xff\xff\xff')==[{'name':'\xe9','score':-1}]
for op,payload in [('i',b'x'*1190),('r',b'x'*1200)]:
    try: decode(op,payload)
    except ValueError as e: assert 'oversized' in str(e)
    else: raise AssertionError('oversized payload accepted')
for port,timeout in [(0,1),(65536,1),(7777,0),(7777,float('nan'))]:
    try: query('127.0.0.1',port,'i',timeout)
    except ValueError: pass
    else: raise AssertionError('invalid arguments accepted')
with tempfile.TemporaryDirectory() as tmp:
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
        s.bind(('127.0.0.1',0)); port=s.getsockname()[1]
    cfg=pathlib.Path(tmp)/'server.cfg'; cfg.write_text(f'port={port}\nlegacy_player_queries=true\n')
    proc=subprocess.Popen([sys.argv[1],'--config',str(cfg),'--duration','15'],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    try:
        for line in proc.stdout:
            if '[core] Ready.' in line: break
        else: raise AssertionError('startup failed')
        assert query('127.0.0.1',port,'i')['players']==0
        assert query('127.0.0.1',port,'r')['legacy_gameplay']=='unsupported'
        assert query('127.0.0.1',port,'p')['rtt_ms']>=0
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
            s.settimeout(2); s.connect(('127.0.0.1',port)); s.send(b'ME1 HELLO BrowserTest'); challenge=s.recv(1200).split()[2]; s.send(b'ME1 JOIN '+challenge); assert s.recv(1200).startswith(b'ME1 WELCOME')
            assert query('127.0.0.1',port,'i')['players']==1
            assert query('127.0.0.1',port,'c')==[{'name':'BrowserTest','score':0}]
            assert query('127.0.0.1',port,'d')[0]['id']==0
    finally: proc.terminate(); proc.wait(timeout=5); proc.stdout.close()
print('PASS browser UDP and malformed decoder')
