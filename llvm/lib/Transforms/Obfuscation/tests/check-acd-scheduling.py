"""Check class scheduling once per class, including a reversed class list."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

libs, toolchain = map(Path, sys.argv[1:3])
out = Path(tempfile.mkdtemp(prefix="hanabi-acd-scheduling-"))
sdk = subprocess.check_output(
    ["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
env = dict(os.environ)
env.pop("DYLD_INSERT_LIBRARIES", None)
injected = dict(env, DYLD_INSERT_LIBRARIES=str(libs / "libLLVMHanabi.dylib"))
clang = toolchain / "usr/bin/clang"
source = out / "classes.m"
lines = ["#import <Foundation/Foundation.h>"]
for i in range(8):
    parent = f"ACDSchedule{i - 1}" if i else "NSObject"
    lines += [f"@interface ACDSchedule{i} : {parent}",
              "- (NSInteger)value;", "@end",
              f"@implementation ACDSchedule{i}",
              f"- (NSInteger)value {{ return {i}; }}", "@end"]
lines += ["int main(void) { @autoreleasepool {",
          "  return [[[ACDSchedule7 alloc] init] value] != 7;", "} }"]
source.write_text("\n".join(lines))

def run(args, name, environment=env):
    result = subprocess.run(list(map(str, args)), env=environment,
                            capture_output=True, timeout=60)
    (out / f"{name}.log").write_bytes(result.stdout + result.stderr)
    assert result.returncode == 0, f"{name}: {out}"
    return result.stderr.decode(errors="replace")

original = out / "original.ll"
run([clang, "-isysroot", sdk, "-O0", "-fobjc-arc", "-S", "-emit-llvm",
     source, "-o", original], "baseline")
ir = original.read_text()
match = re.search(r'^(@"OBJC_LABEL_CLASS_\$"[^\n]*\[8 x ptr\] )\[([^\n]+)\]',
                  ir, re.M)
assert match, out
entries = match[2].split(", ")
assert len(entries) == 8, out
reversed_ir = (ir[:match.start(2)] + ", ".join(reversed(entries)) +
               ir[match.end(2):])
for name, text in (("ordered", ir), ("reversed", reversed_ir)):
    fixture = out / f"{name}.ll"
    fixture.write_text(text)
    obj, binary = out / f"{name}.o", out / name
    log = run([clang, "-isysroot", sdk, "-O0", "-c", "-x", "ir", fixture,
               "-o", obj, "-mllvm", "-enable-acdobf"], name, injected)
    handled = re.findall(r"Handling Instance Methods For Class:(ACDSchedule\d+)", log)
    assert handled == [f"ACDSchedule{i}" for i in range(8)], handled
    assert log.count("Creating initializer") == 8, out
    run([clang, "-isysroot", sdk, obj, "-framework", "Foundation", "-o", binary],
        name + "-link")
    run([binary], name + "-run")
print("PASS: eight classes handled once each, base-first even with reversed input")
print("Logs:", out)
