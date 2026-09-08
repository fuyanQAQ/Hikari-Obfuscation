"""Exercise configured dynamic lookup, not just the missing-config path."""
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile

libs, toolchain = map(Path, sys.argv[1:3])
out = Path(tempfile.mkdtemp(prefix="hanabi-fco-"))
sdk = subprocess.check_output(
    ["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
env = dict(os.environ, DYLD_INSERT_LIBRARIES=str(libs / "libLLVMHanabi.dylib"))
source = out / "lookup.c"
source.write_text("""#include <string.h>
int main(int argc, char **argv) {
  volatile int before = argc;
  return before != 1 || strlen(argv[0]) == 0;
}
""")
configs = {
    "valid": json.dumps({"strlen": "strlen"}),
    "missing": json.dumps({"strlen": "__hanabi_missing_symbol_9187"}),
    "malformed": '{"strlen":',
    "array": '["strlen"]',
    "wrong-type": '{"strlen": 123}',
    "empty": '{"strlen": ""}',
    "nul": json.dumps({"strlen": "str\0len"}),
}
for name, text in configs.items():
    config = out / f"{name}.json"
    config.write_text(text)
    for opt in ("-O0", "-O2"):
        stem = out / f"{name}{opt}"
        args = [str(toolchain / "usr/bin/clang"), "-isysroot", sdk,
                opt, "-fno-builtin", "-fno-optimize-sibling-calls", str(source),
                "-mllvm", "-enable-fco", "-mllvm", f"-fcoconfig={config}"]
        for emit in (True, False):
            dest = Path(str(stem) + (".ll" if emit else ""))
            result = subprocess.run(
                args + (["-S", "-emit-llvm"] if emit else []) + ["-o", str(dest)],
                env=env, capture_output=True, timeout=60)
            Path(str(dest) + ".log").write_bytes(result.stdout + result.stderr)
            assert result.returncode == 0, f"compile failed: {dest}"
            if emit:
                ir = dest.read_text()
                active = name in ("valid", "missing")
                assert ("call ptr @dlsym(" in ir) == active, dest
                if active:
                    assert "select i1" in ir and "@strlen" in ir, dest
            else:
                run = subprocess.run([str(dest)], capture_output=True, timeout=10)
                assert run.returncode == 0, f"runtime failed: {dest}"
config = out / "abi.json"
config.write_text(json.dumps({s: s for s in
                              ("ordinary", "swift_target", "objc_test", "aggregate")}))
dest = out / "abi.ll"
result = subprocess.run(
    [toolchain / "usr/bin/clang", "-isysroot", sdk, "-O0", "-S", "-emit-llvm",
     "-x", "ir", Path(__file__).with_name("fco-abi.ll"), "-o", dest,
     "-mllvm", "-enable-fco", "-mllvm", f"-fcoconfig={config}"],
    env=env, capture_output=True, timeout=60)
(out / "abi.log").write_bytes(result.stdout + result.stderr)
assert result.returncode == 0, out
ir = dest.read_text()
bodies = dict(re.findall(r"define [^\n]*@(\w+)\([^\n]*\).*?\{(.*?)^}", ir, re.M | re.S))
assert bodies["eligible"].index("store volatile") < bodies["eligible"].index("@dlopen")
assert "@dlsym" in bodies["eligible"]
for name in ("keep_tail", "keep_swift", "keep_objc", "keep_bundle", "keep_byval"):
    assert "@dlsym" not in bodies[name], name
# Different results distinguish successful resolution from always falling back.
helper = out / "helper.c"
helper.write_text("int original(void) { return 7; }\nint replacement(void) { return 9; }\n")
library = out / "liblookup.dylib"
subprocess.run([toolchain / "usr/bin/clang", "-isysroot", sdk,
                "-dynamiclib", helper, "-o", library], check=True,
               capture_output=True, timeout=60)
source.write_text("extern int original(void);\nint main(void) { return original(); }\n")
for mapping, expected in (("replacement", 9), ("__hanabi_missing_symbol_9187", 7)):
    config.write_text(json.dumps({"original": mapping}))
    for opt in ("-O0", "-O2"):
        dest = out / f"remap-{expected}{opt}"
        result = subprocess.run(
            [toolchain / "usr/bin/clang", "-isysroot", sdk, opt,
             "-fno-optimize-sibling-calls", source, library, "-o", dest,
             "-mllvm", "-enable-fco", "-mllvm", f"-fcoconfig={config}"],
            env=env, capture_output=True, timeout=60)
        Path(str(dest) + ".log").write_bytes(result.stdout + result.stderr)
        assert result.returncode == 0, dest
        result = subprocess.run([dest], capture_output=True, timeout=10)
        assert result.returncode == expected, dest
print("PASS: configured lookup, fallback, invalid config O0/O2, call placement and ABI exclusions")
print("Logs:", out)
