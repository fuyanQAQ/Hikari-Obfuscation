"""Verify wrapper ABI and exclusions in emitted IR."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

libs, toolchain = map(Path, sys.argv[1:3])
out = Path(tempfile.mkdtemp(prefix="hanabi-wrapper-"))
sdk = subprocess.check_output(
    ["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
env = dict(os.environ, DYLD_INSERT_LIBRARIES=str(libs / "libLLVMHanabi.dylib"))
for probability in (0, 100):
    output = out / f"wrapper-{probability}.ll"
    args = [toolchain / "usr/bin/clang", "-isysroot", sdk,
            "-O0", "-S", "-emit-llvm", "-x", "ir",
            Path(__file__).with_name("wrapper-abi.ll"), "-o", output,
            "-mllvm", "-enable-funcwra", "-mllvm", f"-fw_prob={probability}",
            "-mllvm", "-fw_times=2"]
    result = subprocess.run(args, env=env, capture_output=True, timeout=60)
    (out / f"{probability}.log").write_bytes(result.stdout + result.stderr)
    assert result.returncode == 0, f"compile failed: {out}"
    ir = output.read_text()
    if probability == 0:
        assert "HikariFunctionWrapper" not in ir
        continue
    wrappers = re.findall(r"define internal signext i8 @HikariFunctionWrapper.*?^}",
                          ir, re.M | re.S)
    assert len(wrappers) == 2, f"unexpected wrappers: {out}"
    for wrapper in wrappers:
        assert "i8 signext" in wrapper
        assert "call signext i8" in wrapper
    for name in ("keep_swift", "keep_arc", "keep_special"):
        body = re.search(r"define .*?@" + name + r"\(.*?^}", ir, re.M | re.S).group()
        body = body[body.rfind("define "):]
        assert "HikariFunctionWrapper" not in body, name
print("PASS: signext forwarding, zero probability, Swift/ARC/byval/vararg exclusions")
print("Logs:", out)
