"""Check complete table retention, runtime targets, and large branch sets."""
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile
import time

libs, toolchain = map(Path, sys.argv[1:3])
out = Path(tempfile.mkdtemp(prefix="hanabi-indirect-retention-"))
sdk = subprocess.check_output(
    ["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
env = dict(os.environ)
env.pop("DYLD_INSERT_LIBRARIES", None)
injected = dict(env, DYLD_INSERT_LIBRARIES=str(libs / "libLLVMHanabi.dylib"))
clang = toolchain / "usr/bin/clang"

def run(args, name, environment=env):
    peak = 0
    start = time.monotonic()
    with (out / f"{name}.log").open("wb") as log:
        child = subprocess.Popen(list(map(str, args)), env=environment,
                                 stdout=log, stderr=log, start_new_session=True)
        try:
            while child.poll() is None:
                rows = subprocess.check_output(
                    ["ps", "-axo", "pgid=,rss="], text=True)
                rss = sum(int(cols[1]) for row in rows.splitlines()
                          if len(cols := row.split()) == 2 and int(cols[0]) == child.pid)
                peak = max(peak, rss)
                assert rss < 1024 * 1024, f"1 GiB RSS budget exceeded: {out}"
                assert time.monotonic() - start < 60, f"timeout: {out}"
                time.sleep(0.05)
        finally:
            if child.poll() is None:
                os.killpg(child.pid, signal.SIGKILL)
            child.wait()
        assert child.returncode == 0, f"{name}: {out}"
    return round(peak / 1024, 1)

def fixture(count):
    lines = ['target triple = "arm64-apple-macosx26.0.0"',
             "declare i32 @opaque(i32)",
             "define i32 @branch_stress(i32 %x) {",
             "entry:", "  br label %b0"]
    for i in range(count):
        next_block = f"b{i + 1}" if i + 1 < count else "miss"
        lines += [f"b{i}:"]
        value = "%x"
        if count == 4000:
            value = f"%value{i}"
            lines += [f"  {value} = call i32 @opaque(i32 %x)"]
        lines += [f"  %test{i} = icmp eq i32 {value}, {i}",
                  f"  br i1 %test{i}, label %hit, label %{next_block}"]
    return "\n".join(lines + ["hit:", "  ret i32 7", "miss:", "  ret i32 5", "}"])

source = out / "branches.ll"
driver = out / "driver.c"
driver.write_text("""extern int branch_stress(int);
int main(void) {
  return branch_stress(-1) != 5 || branch_stress(0) != 7 ||
         branch_stress(63) != 7 || branch_stress(64) != 5;
}
""")
for count, stack, encrypted in ((64, 0, 0), (64, 0, 1), (64, 1, 0),
                                 (64, 1, 1), (4000, 1, 0)):
    name = f"{count}-{stack}-{encrypted}"
    source.write_text(fixture(count))
    dest = out / f"{name}.ll"
    args = [clang, "-isysroot", sdk, "-O0", "-x", "ir", source,
            "-mllvm", "-enable-indibran", "-mllvm", "-aesSeed=73",
            "-mllvm", f"-indibran-use-stack={stack}",
            "-mllvm", f"-indibran-enc-jump-target={encrypted}"]
    if count == 4000:
        args += ["-mllvm", "-enable-funcwra", "-mllvm", "-fw_prob=100",
                 "-mllvm", "-fw_times=2"]
    peak = run(args + ["-S", "-emit-llvm", "-o", dest], name, injected)
    ir = dest.read_text()
    tables = re.findall(r"^@((?:HikariConditionalLocalIndirectBranchingTable|"
                        r"IndirectBranchingGlobalTable|IndirectBranchingIndex|"
                        r"IndirectBranchingAddressEncryptKey)[.\w]*) =", ir, re.M)
    root = next(line for line in ir.splitlines()
                if line.startswith("@llvm.compiler.used ="))
    retained = re.findall(r"ptr @([.\w]+)", root)
    wrappers = re.findall(r"^define internal [^\n]*@(HikariFunctionWrapper[.\w]*)\(",
                          ir, re.M)
    assert len(tables) == count + 1 + (count + 2 if encrypted else 0), out
    assert len(wrappers) == (2 * count if count == 4000 else 0), out
    assert len(retained) == len(set(retained)) == len(tables) + len(wrappers), out
    assert set(retained) == set(tables + wrappers), out
    assert len(re.findall(r"^\s+indirectbr ", ir, re.M)) == count + 1, out
    body = re.search(r"define i32 @branch_stress.*?^}", ir, re.M | re.S)[0]
    entry = re.search(r"^entry:.*?(?=^\w+:|^})", body, re.M | re.S)[0]
    if stack:
        assert body.count("alloca ") == entry.count("alloca "), out
    if count == 64:
        obj, binary = out / f"{name}.o", out / name
        run(args + ["-c", "-o", obj], name + "-object", injected)
        assembly = subprocess.check_output(["otool", "-tvV", obj], text=True)
        (out / f"{name}.asm").write_text(assembly)
        assert len(re.findall(r"\bbr\s+x\d+", assembly)) >= count, out
        run([clang, "-isysroot", sdk, driver, obj, "-o", binary], name + "-link")
        run([binary], name + "-run")
    print(f"PASS {name}: {len(tables)} tables, {len(wrappers)} wrappers, "
          f"sampled RSS {peak} MiB",
          flush=True)
print("Logs:", out)
