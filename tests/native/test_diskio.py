"""Disk transfer counters in a stall log (service/diskio.c)."""
import subprocess
from tests.native.build import ROOT, compile_modules


def test_disk_counters(tmp_path):
    binary = tmp_path / "diskio"
    compile_modules(binary, ["native/service/diskio.c"], flags=("-I", str(ROOT / "build/native")),
                    extra_sources=(ROOT / "tests/native/unit/test_diskio.c",))
    run = subprocess.run([str(binary), str(tmp_path / "counters")], capture_output=True, text=True, timeout=10)
    assert run.returncode == 0, run.stderr
