"""Build and repeatedly execute a concurrent first-use string fixture."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

libs, toolchain = map(Path, sys.argv[1:3])
out = Path(tempfile.mkdtemp(prefix="hanabi-string-race-"))
source = Path(__file__).with_name("string-race.c")
sdk = subprocess.check_output(
    ["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
env = dict(os.environ)
env.pop("DYLD_INSERT_LIBRARIES", None)
injected = dict(env, DYLD_INSERT_LIBRARIES=str(libs / "libLLVMHanabi.dylib"))
clang = toolchain / "usr/bin/clang"
for opt in ("-O0", "-O2"):
    for option in ("baseline", "enable-strcry", "enable-allobf"):
        name = opt + "-" + option
        obj, exe = out / (name + ".o"), out / name
        flags = [] if option == "baseline" else [
            "-mllvm", "-" + option, "-mllvm", "-aesSeed=19"]
        result = subprocess.run(
            [clang, "-isysroot", sdk, opt, "-c", source, "-o", obj] + flags,
            env=env if option == "baseline" else injected,
            capture_output=True, timeout=120)
        (out / (name + ".log")).write_bytes(result.stdout + result.stderr)
        assert result.returncode == 0, f"compile {name}: {out}"
        subprocess.run([clang, "-isysroot", sdk, obj, "-o", exe],
                       env=env, check=True, capture_output=True, timeout=60)
        for repetition in range(20):
            result = subprocess.run([exe], env=env, capture_output=True, timeout=20)
            assert result.returncode == 0, f"runtime {name}/{repetition}: {out}"
            assert result.stdout == b"shared string OK\n"
        print("PASS", name, flush=True)
print("Logs:", out)
