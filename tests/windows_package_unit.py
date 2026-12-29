"""Run header validation unit cases, even on Linux.
Fixtures are in-memory synthetic header bytes, not runnable executables.
"""
from pathlib import Path
import importlib.util
import struct
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("package_windows", Path(__file__).resolve().parents[1] / "tools/package_windows.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

def fixture(machine=0x8664, magic=0x20B, flags=0x0002):
    data = bytearray(512)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 60, 64)
    data[64:68] = b"PE\0\0"
    struct.pack_into("<HHIIIHHH", data, 68, machine, 1, 0, 0, 0, 240, flags, magic)
    return bytes(data)

class HeaderTests(unittest.TestCase):
    def verify(self, data, dll=False):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "header.fixture"
            p.write_bytes(data)
            mod.inspect_pe(p, dll=dll)

    def test_x64_executable(self): self.verify(fixture())
    def test_x64_dll(self): self.verify(fixture(flags=0x2002), dll=True)
    def test_x86(self):
        with self.assertRaises(ValueError): self.verify(fixture(machine=0x14C, magic=0x10B))
    def test_arm64(self):
        with self.assertRaises(ValueError): self.verify(fixture(machine=0xAA64))
    def test_dll_as_exe(self):
        with self.assertRaises(ValueError): self.verify(fixture(flags=0x2002))
    def test_elf(self):
        with self.assertRaises(ValueError): self.verify(b"\x7fELF"+bytes(508))
    def test_truncated(self):
        with self.assertRaises(ValueError): self.verify(fixture()[:100])
    def test_host_guard(self):
        if mod.sys.platform == "win32": self.skipTest("Windows host")
        with self.assertRaises(RuntimeError):
            mod.package(Path("."), Path("."), Path("."), Path("never.zip"), None, None)

if __name__ == "__main__": unittest.main(verbosity=2)
