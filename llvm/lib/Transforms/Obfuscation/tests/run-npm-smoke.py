"""Compile each option with a fresh loader, then compare safe runtime cases.

Usage: python3 run-npm-smoke.py BUILD_LIB_DIR XCODE_TOOLCHAIN_DIR [--installed]
Default: inject into the unmodified Xcode toolchain.
--installed: run the already patched toolchain without environment injection.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sources = Path(__file__).resolve().parent
libs, toolchain = map(Path, sys.argv[1:3])
assert sys.argv[3:] in ([], ["--installed"]), "unknown arguments"
installed = sys.argv[3:] == ["--installed"]
out = Path(tempfile.mkdtemp(prefix="hanabi-npm-smoke-"))
sdk = subprocess.check_output(
    ["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
env = dict(os.environ)
env.pop("DYLD_INSERT_LIBRARIES", None)
injected = (env if installed else
            dict(env, DYLD_INSERT_LIBRARIES=str(libs / "libLLVMHanabi.dylib")))
options = [
    "enable-acdobf", "enable-adb", "enable-antihook", "enable-bcfobf",
    "enable-constenc", "enable-cffobf", "enable-fco", "enable-funcwra",
    "enable-indibran", "enable-splitobf", "enable-strcry", "enable-subobf",
    "enable-allobf",
]

def run(args, name, environment=env):
    result = subprocess.run(list(map(str, args)), env=environment,
                            capture_output=True, timeout=120)
    (out / (name + ".log")).write_bytes(result.stdout + result.stderr)
    if result.returncode:
        raise RuntimeError(f"{name}: exit {result.returncode}; logs: {out}")
    return result.stdout

for language in os.environ.get("HANABI_TEST_LANGUAGES", "c cpp m swift").split():
    for opt in (("-Onone", "-O") if language == "swift" else ("-O0", "-O2")):
        baseline = None
        for option in [None] + options:
            name = f"{language}-{opt}-{option or 'baseline'}"
            obj = out / (name + ".o")
            if language != "swift":
                compiler = "clang++" if language == "cpp" else "clang"
                args = [toolchain / ("usr/bin/" + compiler), "-isysroot", sdk, opt,
                        "-c", sources / ("npm-smoke." + language), "-o", obj]
                if language == "m":
                    args += ["-fobjc-arc"]
                if option:
                    args += ["-mllvm", "-" + option]
            else:
                args = [toolchain / "usr/bin/swift-frontend", "-sdk", sdk, opt,
                        "-module-name", "NPMSmoke", "-parse-as-library", "-emit-object",
                        sources / "npm-smoke.swift", "-o", obj]
                if option:
                    args += ["-Xllvm", "-" + option]
            run(args, name, injected if option else env)
            if option:
                assert "Running Hikari On" in (out / (name + ".log")).read_text()
            # Anti-debug/hook are intentionally not run inside this harness.
            if option not in ("enable-adb", "enable-antihook"):
                binary = out / name
                driver = ("swiftc" if language == "swift" else
                          "clang++" if language == "cpp" else "clang")
                sdk_flag = "-sdk" if language == "swift" else "-isysroot"
                link_flags = ["-framework", "Foundation"] if language == "m" else []
                run([toolchain / ("usr/bin/" + driver), sdk_flag, sdk,
                     obj, "-o", binary] + link_flags,
                    name + "-link")
                actual = run([binary], name + "-run")
                if option is None:
                    baseline = actual
                assert actual == baseline, f"Output mismatch: {name}; {out}"
            print("PASS", name, flush=True)
print("Logs:", out)
