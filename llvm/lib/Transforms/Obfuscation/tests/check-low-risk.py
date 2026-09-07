"""Check zero probability, scalar replacement, and static alloca placement."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

libs, toolchain = map(Path, sys.argv[1:3])
root = Path(__file__).resolve().parent
out = Path(tempfile.mkdtemp(prefix="hanabi-low-risk-"))
sdk = subprocess.check_output(
    ["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
env = dict(os.environ, DYLD_INSERT_LIBRARIES=str(libs / "libLLVMHanabi.dylib"))

def compile_ir(name, flags):
    output = out / (name + ".ll")
    command = [str(toolchain / "usr/bin/clang"), "-isysroot", sdk,
               "-O0", "-S", "-emit-llvm", "-x", "ir", str(root / "low-risk.ll"),
               "-o", str(output)]
    for flag in ["-aesSeed=19"] + flags:
        command += ["-mllvm", flag]
    result = subprocess.run(command, env=env, capture_output=True, timeout=60)
    (out / (name + ".log")).write_bytes(result.stdout + result.stderr)
    assert result.returncode == 0, f"{name}: {out}"
    text = output.read_text()
    return re.search(r"define i32 @arithmetic.*?^}", text, re.M | re.S).group(), text

baseline, _ = compile_ir("baseline", [])
zero, _ = compile_ir("zero", ["-enable-subobf", "-sub_prob=0"])
assert baseline == zero, "sub_prob=0 changed arithmetic"
full, full_module = compile_ir("full", ["-enable-subobf", "-sub_prob=100"])
assert baseline != full, "sub_prob=100 did not replace arithmetic"
assert "%a = add <2 x i32> %x, %y" in full_module, "vector unexpectedly rewritten"
for seed in range(10):
    split, _ = compile_ir(f"split-{seed}", ["-enable-splitobf", "-split_num=10",
                                            f"-aesSeed={seed + 1}"])
    entry = split.split("entry:", 1)[1].split("\n\n", 1)[0]
    assert entry.count("alloca i32") == 2, f"static alloca moved: seed {seed}"
    assert ".split" in split, "split did not execute"
print("PASS: zero/full probability, vectors, and static allocas across 10 seeds")
_, encrypted = compile_ir("constenc", ["-enable-constenc"])
for name, value in [("escaped", 42), ("volatile_state", 43),
                    ("atomic_state", 44), ("partial_state", 45)]:
    assert f"@{name} = internal global i32 {value}" in encrypted, name
_, globals_zero = compile_ir("constenc-zero-prob",
                            ["-enable-constenc", "-constenc_togv",
                             "-constenc_togv_prob=0"])
assert "@CToGV" not in globals_zero, "zero probability generated storage"
zero_rounds, _ = compile_ir("constenc-zero-rounds",
                           ["-enable-constenc", "-constenc_times=0"])
assert zero_rounds == baseline, "zero rounds changed arithmetic"
print("PASS: escaped/volatile/atomic/partial globals, zero probability/rounds")
print("Logs:", out)
