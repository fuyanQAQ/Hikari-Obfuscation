"""Check local selector rewriting and preservation of Objective-C metadata."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

libs, toolchain = map(Path, sys.argv[1:3])
sources = Path(__file__).resolve().parent
out = Path(tempfile.mkdtemp(prefix="hanabi-fco-objc-"))
sdk = subprocess.check_output(
    ["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
env = dict(os.environ)
env.pop("DYLD_INSERT_LIBRARIES", None)
injected = dict(env, DYLD_INSERT_LIBRARIES=str(libs / "libLLVMHanabi.dylib"))
clang = toolchain / "usr/bin/clang"
config = out / "empty.json"
config.write_text("{}")
flags = ["-mllvm", "-enable-fco", "-mllvm", f"-fcoconfig={config}"]

def run(args, name, environment=env):
    result = subprocess.run(list(map(str, args)), env=environment,
                            capture_output=True, timeout=120)
    (out / f"{name}.log").write_bytes(result.stdout + result.stderr)
    assert result.returncode == 0, f"{name} failed: {out}"
    return result.stdout

dest = out / "objc.ll"
run([clang, "-isysroot", sdk, "-O0", "-S", "-emit-llvm", "-x", "ir",
     sources / "fco-objc.ll", "-o", dest] + flags, "ir", injected)
ir = dest.read_text()
bodies = dict(re.findall(r"define [^\n]*@(\w+)\([^\n]*\).*?\{(.*?)^}", ir, re.M | re.S))
assert "call ptr @sel_registerName" in bodies["selected"], out
for name, body in bodies.items():
    if name != "selected":
        assert "@sel_registerName" not in body, name
        assert "load " in body, name
for root, count in (("llvm.compiler.used", 3), ("llvm.used", 1)):
    line = next(s for s in ir.splitlines() if s.startswith("@" + root + " ="))
    assert f"[{count} x ptr]" in line and "ptr null" not in line, line
assert "@objc_getClass" not in ir, out

# A conflicting pre-existing runtime declaration must not be called via a cast.
conflict = out / "conflict.ll"
conflict.write_text((sources / "fco-objc.ll").read_text() +
                    "\ndeclare i32 @sel_registerName(i32)\n")
run([clang, "-isysroot", sdk, "-O0", "-S", "-emit-llvm", "-x", "ir",
     conflict, "-o", dest] + flags, "conflict", injected)
assert "call ptr @sel_registerName" not in dest.read_text(), out

for opt in ("-O0", "-O2"):
    for mode in ("baseline", "fco", "allobf"):
        stem = f"{mode}{opt}"
        obj = out / f"{stem}.o"
        options = ([] if mode == "baseline" else flags if mode == "fco" else
                   ["-mllvm", "-enable-allobf", "-mllvm", f"-fcoconfig={config}"])
        run([clang, "-isysroot", sdk, opt, "-fobjc-arc", "-c",
             sources / "fco-objc.m", "-o", obj] + options, stem + "-compile",
            env if mode == "baseline" else injected)
        binary = out / stem
        run([clang, "-isysroot", sdk, obj, "-framework", "Foundation",
             "-o", binary], stem + "-link")
        for repeat in range(5):
            assert run([binary], f"{stem}-run-{repeat}") == b"objc-fco-ok\n"
print("PASS: selector scope, metadata roots, malformed shapes, class preservation, runtime O0/O2")
print("Logs:", out)
