"""Package an actually built AMD64 Windows server. Run only on Windows.
No download or remote execution; dependencies must be explicitly supplied locally.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import zipfile


def inspect_pe(path: Path, *, dll: bool = False) -> None:
    """Reject invalid headers, x86/ARM, non-PE32+, and wrong DLL flag."""
    with path.open("rb") as f:
        header = f.read(64)
        if len(header) != 64 or header[:2] != b"MZ":
            raise ValueError(f"{path.name}: missing DOS header")
        offset = struct.unpack_from("<I", header, 60)[0]
        if offset < 64 or offset > path.stat().st_size - 26:
            raise ValueError(f"{path.name}: invalid PE offset")
        f.seek(offset)
        pe = f.read(26)
        if len(pe) != 26 or pe[:4] != b"PE\0\0":
            raise ValueError(f"{path.name}: missing PE signature")
        machine, sections, _, _, _, optional_size, flags = struct.unpack_from("<HHIIIHH", pe, 4)
        magic = struct.unpack_from("<H", pe, 24)[0]
        if (machine != 0x8664 or magic != 0x20B or sections == 0 or optional_size < 112
                or not flags & 0x0002 or bool(flags & 0x2000) != dll
                or offset + 24 + optional_size + 40 * sections > path.stat().st_size):
            raise ValueError(f"{path.name}: not a valid AMD64 PE32+ {'DLL' if dll else 'EXE'} header")


def run(args: list[str], cwd: Path, markers: tuple[str, ...]) -> str:
    result = subprocess.run(args, cwd=cwd, capture_output=True, text=True,
                            errors="replace", timeout=30)
    output = result.stdout + result.stderr
    print(output, end="")
    if result.returncode or any(marker not in output for marker in markers) or "Gamemode disabled" in output:
        raise RuntimeError(f"Smoke test failed: {args[0]} ({result.returncode})")
    return output


def package(root: Path, build: Path, bin_dir: Path, output: Path,
            lua: Path | None, sqlite: Path | None) -> None:
    if sys.platform != "win32":
        raise RuntimeError("Packaging requires Windows to run the staged executable")
    root, build, bin_dir, output = (p.resolve() for p in (root, build, bin_dir, output))
    output.parent.mkdir(parents=True, exist_ok=True)
    artifacts = [(bin_dir / "Nexus.exe", "Nexus.exe", False),
                 (bin_dir / "pawncc.exe", "pawncc.exe", False),
                 (bin_dir / "sample-plugin.dll", "sample-plugin.dll", True)]
    if lua: artifacts.append((lua.resolve(), "lua54.dll", True))
    if sqlite: artifacts.append((sqlite.resolve(), "sqlite3.dll", True))
    for src, _, dll in artifacts:
        inspect_pe(src, dll=dll)
    with tempfile.TemporaryDirectory(prefix="nexus-package-") as tmp:
        stage = Path(tmp) / "NEXUS-MP"
        binaries = stage / "release/windows-x64"
        binaries.mkdir(parents=True)
        for src, name, _ in artifacts:
            shutil.copy2(src, binaries / name)
        shutil.copytree(root / "sdk", stage / "sdk")
        (stage / "gamemodes").mkdir()
        # Explicit demo allowlist: never sweep arbitrary user gamemodes into a release.
        for name in ("demo", "compat_demo", "nexus_demo", "nlmp_scene_demo"):
            shutil.copy2(root / "gamemodes" / f"{name}.pwn", stage / "gamemodes")
            shutil.copy2(build / "gamemodes" / f"{name}.amx", stage / "gamemodes")
        for name in ("demo.lua", "observer.lua"):
            shutil.copy2(root / "gamemodes" / name, stage / "gamemodes")
        shutil.copytree(root / "third_party/pawn/include", stage / "third_party/pawn/include")
        for directory in ("configs", "data", "licenses"):
            (stage / directory).mkdir()
        (stage / "data/.keep").touch()
        for name in ("pawn-portable.cfg", "nexus-demo.cfg", "compat-demo.cfg", "lua-demo.cfg", "nlmp-scene.cfg"):
            shutil.copy2(root / "configs" / name, stage / "configs")
        for name in ("start-windows.bat", "start-nlmp-windows.bat", "README.md", "INICIO_RAPIDO.md"):
            shutil.copy2(root / name, stage)
        for name in ("pawn", "lua", "sqlite"):
            for src in (root / "third_party" / name).glob("*"):
                if src.is_file() and ("copyright" in src.name.lower() or "license" in src.name.lower()):
                    shutil.copy2(src, stage / "licenses" / f"{name}-{src.name}")
        server = str(binaries / "Nexus.exe")
        version = run([server, "--version"], stage, ("NEXUS-MP ",)).strip()
        run([server, "--check-config", "--config", "configs/pawn-portable.cfg"], stage,
            ("Configuration syntax and settings valid",))
        compiled = stage / "gamemodes/smoke.amx"
        run([str(binaries / "pawncc.exe"), "gamemodes/demo.pwn",
             "-isdk/pawn/include", "-ithird_party/pawn/include",
             "-psdk/pawn/include/engine_prefix.inc", "-d1", "-O2", "-o" + str(compiled)],
            stage, ("Pawn compiler",))
        if not compiled.is_file():
            raise RuntimeError("Compiled smoke AMX missing")
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        cfg = stage / "configs/smoke.cfg"
        base = f"bind=127.0.0.1\nport={port}\n"
        storage = ("storage_path=data/smoke.sqlite\n"
                   "storage_library=release/windows-x64/sqlite3.dll\n") if sqlite else ""
        cfg.write_text(base + "pawn_script=gamemodes/smoke.amx\n" + storage, encoding="ascii")
        db_marker = ("SQLite listo",) if sqlite else ()
        run([server, "--config", str(cfg), "--duration", "2"], stage,
            ("Gamemode Pawn iniciada", "[core] Ready.", "Stopped cleanly") + db_marker)
        if lua:
            cfg.write_text(base + "lua_script=gamemodes/demo.lua\n"
                           "lua_library=release/windows-x64/lua54.dll\n" + storage, encoding="ascii")
            run([server, "--config", str(cfg), "--duration", "2"], stage,
                ("Demo Lua iniciada", "[core] Ready.", "Stopped cleanly") + db_marker)
        cfg.unlink()
        compiled.unlink()
        for path in (stage / "data").glob("smoke.sqlite*"):
            path.unlink()
        # Record exact payload contents, not a claim of external client compatibility.
        manifest = {"engine_version": version, "architecture": "x86_64 PE32+",
                    "smoke_test": "passed: version, config, Pawn compile, demo startup/shutdown",
                    "optional_lua_dll": lua is not None, "optional_sqlite_dll": sqlite is not None,
                    "files": {}}
        for path in sorted(stage.rglob("*")):
            if path.is_file():
                manifest["files"][path.relative_to(stage).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()
        (stage / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        # Publish only after validation; replace atomically, never a partial ZIP.
        with tempfile.NamedTemporaryFile(dir=output.parent, suffix=".zip", delete=False) as temp:
            temporary = Path(temp.name)
        try:
            with zipfile.ZipFile(temporary, "w", compression=zipfile.ZIP_DEFLATED) as archive:
                for path in sorted(stage.rglob("*")):
                    if path.is_file():
                        archive.write(path, Path(stage.name) / path.relative_to(stage))
            with zipfile.ZipFile(temporary) as archive:
                if archive.testzip() is not None:
                    raise RuntimeError("ZIP CRC verification failed")
            temporary.replace(output)
        finally:
            temporary.unlink(missing_ok=True)
        print(f"Verified Windows package: {output}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--bin", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--lua", type=Path)
    parser.add_argument("--sqlite", type=Path)
    args = parser.parse_args()
    package(Path(__file__).resolve().parents[1], args.build, args.bin, args.output, args.lua, args.sqlite)
