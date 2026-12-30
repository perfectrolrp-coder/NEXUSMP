#!/usr/bin/env python3
"""Cross-compile native Windows x64 binaries with Zig 0.15.x from Linux.
This is not a Windows execution test. No download, no secret discovery.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from importlib.util import spec_from_file_location, module_from_spec

ROOT = Path(__file__).resolve().parents[1]
PAWN = "third_party/pawn/source"
AMX = [f"{PAWN}/amx/{name}.c" for name in ("amx", "amxcore", "amxfloat")]
PAWNCC = [f"{PAWN}/compiler/{name}.c" for name in
          "pawncc libpawnc lstring memfile sc1 sc2 sc3 sc4 sc5 sc6 sc7 sci18n sclist scmemfil scstate scvars hashtable/wrap_hashtable".split()]
SERVER = [f"src/{name}.cpp" for name in
          "main config network world scene player_gameplay legacy_ui gameplay storage mysql entities streamer module timers scripting/lua_runtime scripting/pawn_runtime".split()] + ["protocols/native.cpp", "protocols/legacy_query.cpp", "protocols/legacy_handshake.cpp", "protocols/legacy_reliability.cpp", "protocols/legacy_auth.cpp", "protocols/legacy_rpc.cpp"]
TARGET = ["-target", "x86_64-windows-gnu", "-O2"]
PAWN_FLAGS = ["-DPAWN_CELL_SIZE=32", "-DsNAMEMAX=63", "-DHAVE_STDINT_H=1", "-DHAVE_ALLOCA_H=0",
              "-D__WIN32__=1", "-D_Windows=1", "-DNOMINMAX", f"-I{PAWN}/amx", f"-I{PAWN}/linux"]

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zig", default="zig", help="Zig executable path")
    parser.add_argument("--output", type=Path, default=ROOT/"out-cross-windows")
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    if args.jobs < 1 or args.jobs > 16:
        parser.error("--jobs must be 1..16")
    zig = shutil.which(args.zig)
    if not zig:
        parser.error("Zig not found")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    version = subprocess.check_output([zig, "version"], text=True).strip()
    print("Zig version", version, flush=True)
    spec = spec_from_file_location("package_windows", ROOT/"tools/package_windows.py")
    pe = module_from_spec(spec)
    spec.loader.exec_module(pe)
    with tempfile.TemporaryDirectory(prefix="nexus-cross-", dir=output) as directory:
        work = Path(directory)
        def object_path(source):
            return work / (source.replace("/", "_")+".obj")
        def run(command, label):
            proc = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, errors="replace")
            print(label, proc.returncode, flush=True)
            if proc.stdout: print(proc.stdout, end="")
            if proc.stderr: print(proc.stderr, end="", file=sys.stderr)
            return proc.returncode
        def compile_one(item):
            kind, source = item
            if kind == "cpp":
                driver, flags = "c++", ["-std=c++20", "-Iinclude"]
            else:
                driver, flags = "cc", ["-std=gnu99", "-Werror=implicit-function-declaration"]
                if kind == "amx":
                    flags += ["-DAMX_NODYNALOAD", "-DAMX_NOPROPLIST", "-DENGINE_AMX_GUARD"]
                else:
                    flags += ["-DNO_MAIN"]
            return run([zig, driver, *TARGET, *PAWN_FLAGS, *flags, "-c", source, "-o", str(object_path(source))], "COMPILE "+source)
        units = [("amx", p) for p in AMX] + [("cpp", p) for p in SERVER] + [("pawn", p) for p in PAWNCC]
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            if any(list(pool.map(compile_one, units))):
                return 1
        for name, driver, sources, libs in [
            ("Nexus.exe", "c++", AMX+SERVER, ["-lws2_32"]),
            ("pawncc.exe", "cc", PAWNCC, ["-luser32"]),
        ]:
            if run([zig, driver, *TARGET, *(str(object_path(s)) for s in sources), *libs, "-o", str(work/name)], "LINK "+name):
                return 1
        if run([zig, "c++", *TARGET, "-std=c++20", "-Iinclude", "-shared", "plugins/sample.cpp", "-o", str(work/"sample-plugin.dll")], "LINK sample-plugin.dll"):
            return 1
        for name in ("Nexus.exe", "pawncc.exe", "sample-plugin.dll"):
            pe.inspect_pe(work/name, dll=name.endswith(".dll"))
        for name in ("Nexus.exe", "pawncc.exe", "sample-plugin.dll"):
            shutil.copy2(work/name, output/name)
            print("VERIFIED PE32+ AMD64:", output/name, flush=True)
    print("Cross-compiled only; run Windows integration tests before claiming runtime compatibility.", flush=True)
    return 0

if __name__ == "__main__":
    sys.exit(main())
