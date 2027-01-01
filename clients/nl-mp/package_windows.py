"""Build and verify a standalone x64 Windows client, then package it."""
import argparse
import hashlib
import importlib.metadata
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import zipfile

ROOT=Path(__file__).resolve().parents[2]
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT/"tools"))
from package_windows import inspect_pe

def package(server,output):
    if sys.platform!="win32":raise RuntimeError("Requires genuine Windows")
    server,output=server.resolve(),output.resolve()
    inspect_pe(server)
    output.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="nlmp-") as work:
        work=Path(work)
        dist=work/"dist"
        subprocess.run([sys.executable,"-m","PyInstaller","--noconfirm","--clean","--onefile","--windowed",
                        "--name","NL-MP","--distpath",str(dist),"--workpath",str(work/"build"),
                        "--specpath",str(work),"--add-data",str(HERE/"models")+os.pathsep+"models",str(HERE/"nlmp.py")],check=True,timeout=300,cwd=HERE)
        exe=dist/"NL-MP.exe"
        inspect_pe(exe)
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as probe:
            probe.bind(("127.0.0.1",0));port=probe.getsockname()[1]
        amx=work/"nlmp_scene_demo.amx"
        cc=server.parent/"pawncc.exe";inspect_pe(cc)
        subprocess.run([str(cc),str(ROOT/"gamemodes/nlmp_scene_demo.pwn"),"-i"+str(ROOT/"sdk/pawn/include"),"-i"+str(ROOT/"third_party/pawn/include"),"-p"+str(ROOT/"sdk/pawn/include/engine_prefix.inc"),"-d1","-O2","-o"+str(amx)],check=True,timeout=30)
        cfg=work/"server.cfg";cfg.write_text(f"bind=127.0.0.1\nport={port}\ntimeout_seconds=30\nchat_radius=20\nnative_physics=true\nphysics_floor_z=13.691\ncollision_models=60001:0.9:0.65:1.22,60002:0.5:0.5:2.1\npawn_script={amx}\n")
        report=work/"smoke.json"
        with subprocess.Popen([str(server),"--config",str(cfg),"--duration","75"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,cwd=work) as process:
            try:
                for line in process.stdout:
                    print(line,end="",flush=True)
                    if "[core] Ready." in line:break
                else:raise RuntimeError("Server not ready")
                try:
                    subprocess.run([str(exe),"--smoke-test",str(report),"--port",str(port)],check=True,timeout=50,cwd=work)
                except (subprocess.CalledProcessError,subprocess.TimeoutExpired):
                    error=report.with_suffix(".error.txt")
                    if error.is_file():print(error.read_text(encoding="utf-8"),flush=True)
                    raise
                result=json.loads(report.read_text(encoding="utf-8"))
                assert result["version"]=="0.3.0" and result["custom_models"]>=3 and all(result[k] is True for k in ("connection","scene","movement","chat","gui","roleplay","render3d","second_scene","authoritative","jump","teleport_rejected"))
                print("NL-MP WINDOWS SMOKE:",json.dumps(result),flush=True)
            finally:
                process.terminate()
                try:process.wait(timeout=5)
                except subprocess.TimeoutExpired:process.kill();process.wait()
        stage=work/"NL-MP";stage.mkdir()
        shutil.copy2(exe,stage/exe.name);shutil.copy2(HERE/"README.md",stage/"README.md")
        shutil.copy2(report,stage/"smoke.json")
        shutil.copytree(HERE/"models",stage/"models")
        licenses=stage/"licenses";licenses.mkdir()
        base=Path(sys.base_prefix)
        for candidate in (base/"LICENSE.txt",base/"LICENSE"):
            if candidate.is_file():shutil.copy2(candidate,licenses/"Python-LICENSE.txt");break
        distribution=importlib.metadata.distribution("pyinstaller")
        for file in distribution.files or []:
            if "license" in file.name.lower() or "copying" in file.name.lower():
                src=Path(distribution.locate_file(file))
                if src.is_file():shutil.copy2(src,licenses/("PyInstaller-"+file.name))
        for candidate in (base/"tcl").rglob("license.terms"):
            shutil.copy2(candidate,licenses/(candidate.parent.name+"-license.terms"))
        manifest={"version":"0.3.0","architecture":"x86_64 PE32+","smoke_test":result,
                  "files":{str(p.relative_to(stage)).replace("\\","/"):hashlib.sha256(p.read_bytes()).hexdigest() for p in stage.rglob("*") if p.is_file()}}
        (stage/"manifest.json").write_text(json.dumps(manifest,indent=2),encoding="utf-8")
        with zipfile.ZipFile(output,"w",zipfile.ZIP_DEFLATED) as z:
            for p in sorted(stage.rglob("*")):
                if p.is_file():z.write(p,p.relative_to(work).as_posix())
        print("Packaged:",output,flush=True)

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--server",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    args=parser.parse_args()
    package(args.server,args.output)
