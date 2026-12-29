#!/usr/bin/env python3
"""Generate private local config and compile legacy host filterscript."""
from pathlib import Path
import argparse,os,secrets,subprocess
ROOT=Path(__file__).resolve().parents[1]
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--port",type=int,default=8765)
    p.add_argument("--pawncc",type=Path,default=ROOT/"release/linux-x86_64/pawncc")
    p.add_argument("--ui",action="store_true",help="opt-in; reserve host dialogs 30000..32767 for bridge and permit GameText")
    args=p.parse_args()
    if not 1024<=args.port<=65535:p.error("port out of range")
    dest=args.output.resolve();dest.mkdir(parents=True,exist_ok=True)
    key_file,inc,amx=dest/"bridge.key",dest/"gateway_config.inc",dest/"engine_gateway.amx"
    if any(x.exists() for x in (key_file,inc,amx)):p.error("use an empty output directory (keys are never overwritten)")
    key=secrets.token_hex(32)
    for f,content in [(key_file,key+"\n"),(inc,f'#define BRIDGE_KEY "{key}"\n#define BRIDGE_URL "127.0.0.1:{args.port}/event"\n#define BRIDGE_UI {int(args.ui)}\n')]:
        with os.fdopen(os.open(f,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600),"w") as out:out.write(content)
    cmd=[str(args.pawncc.resolve()),str(ROOT/"bridge/engine_gateway.pwn"),f"-i{ROOT/'bridge'}",f"-i{dest}",f"-i{ROOT/'third_party/pawn/include'}",f"-p{ROOT/'sdk/pawn/include/engine_prefix.inc'}","-O1","-C-","-d1",f"-o{amx}"]
    subprocess.run(cmd,check=True)
    if not amx.is_file():raise SystemExit("Pawn compiler did not create filterscript")
    os.chmod(amx,0o600)
    print(f"Private bridge config and filterscript generated in {dest}")
if __name__=="__main__":main()
