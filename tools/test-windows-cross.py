#!/usr/bin/env python3
"""Run the cross-built Windows executables on a genuine Windows host."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]

def check(command, env=None):
    print("RUN:", " ".join(map(str, command)), flush=True)
    subprocess.run(list(map(str, command)), cwd=ROOT, env=env, check=True, timeout=100)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin", type=Path, required=True)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if sys.platform != "win32":
        parser.error("this test requires genuine Windows")
    binary = args.bin.resolve()
    build = args.build.resolve()
    exe, cc, plugin = map(lambda n: binary/n, ("Nexus.exe", "pawncc.exe", "sample-plugin.dll"))
    demos = build/"gamemodes"
    demos.mkdir(parents=True, exist_ok=True)
    check([exe, "--version"])
    check([exe, "--check-config", "--config", ROOT/"configs/pawn-portable.cfg"])
    for name in ("demo", "compat_demo", "nexus_demo", "nlmp_scene_demo"):
        check([cc, ROOT/"gamemodes"/(name+".pwn"), "-i"+str(ROOT/"sdk/pawn/include"),
               "-i"+str(ROOT/"third_party/pawn/include"), "-p"+str(ROOT/"sdk/pawn/include/engine_prefix.inc"),
               "-d1", "-O2", "-o"+str(demos/(name+".amx"))])
    env = dict(os.environ)
    env["NEXUS_TEST_PAWN_ONLY"] = "1"
    env.pop("ENGINE_TEST_LUA_LIBRARY", None)
    cases = [("integration", [exe, plugin]), ("browser_integration", [exe]), ("legacy_handshake_integration", [exe]), ("legacy_auth_integration", [exe]), ("legacy_join_integration", [exe, cc]), ("legacy_init_integration", [exe, cc]), ("legacy_spawn_integration", [exe, cc]), ("legacy_chat_integration", [exe, cc])]
    cases.extend((name+"_integration", [exe, cc]) for name in
                 "pawn entity compat bridge nexus reliable scene mobility bridge_ui amx_shift snapshot spatial nlmp physics".split())
    check([sys.executable, ROOT/"tests/render3d_unit.py"],env)
    for name, arguments in cases:
        check([sys.executable, ROOT/"tests"/(name+".py"), *arguments], env)
    print(f"WINDOWS INTEGRATION: {len(cases)}/{len(cases)} passed (Pawn-only; no Lua/SQLite/MySQL DLL tests).", flush=True)
    check([sys.executable, ROOT/"tools/package_windows.py", "--build", build, "--bin", binary, "--output", args.output.resolve()])

if __name__ == "__main__":
    main()
