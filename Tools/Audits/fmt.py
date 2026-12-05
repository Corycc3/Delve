"""Format-string audit: every FString::Printf, UE_LOG and printf-family call has a format that matches its arguments.

Unreal checks Printf/UE_LOG formats at compile time (UE 5.5), so a mismatch there, such as a %s given an
FString instead of *Str, fails the real build. The stand-in engine compiles with warnings off, so this audit
recompiles every game source and tests.cpp with GCC's format checking on, and also routes UE_LOG through the
checked Printf (the stand-in otherwise throws UE_LOG away unchecked).

One platform difference is filtered out: on Linux int64 is 'long', on Unreal's Windows build it's 'long long',
so a correct %lld for an int64 would be reported here. Those reports are dropped (the script still counts them).

Usage:  python3 Tools/Audits/fmt.py        exit code 0 = clean, 1 = findings
"""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common

WRAPPER = """#pragma once
// Audit-only wrapper: the real stand-in engine, then UE_LOG routed through the format-checked Printf.
#include_next "UEMock.h"
#undef UE_LOG
#define UE_LOG(Cat, Verbosity, Fmt, ...) ((void)sizeof(FString::Printf(Fmt, ##__VA_ARGS__)))
"""

# '%lld' expects 'long long int', but argument has type 'int64' {aka 'long int'} (and the unsigned twin)
INT64_NOISE = re.compile(r"expects argument of type 'long long (unsigned )?int'.*has type '[^']*' \{aka '(const )?long (unsigned )?int'\}")

def main():
    gen, inc = common.prepare()
    wrap = os.path.join(common.WORK, "fmt_include")
    os.makedirs(wrap, exist_ok=True)
    open(os.path.join(wrap, "UEMock.h"), "w").write(WRAPPER)
    files = sorted(f for f in os.listdir(gen) if f.endswith(".cpp"))
    jobs = []
    for f in files + ["tests.cpp"]:
        path = os.path.join(common.TESTS, f) if f == "tests.cpp" else os.path.join(gen, f)
        jobs.append((f, [common.CXX, "-std=c++20", "-fsyntax-only", "-Wformat=2", "-Wformat-signedness",
                         "-I", wrap, "-I", common.MOCK, "-I", inc, "-I", gen, path]))
    findings, dropped, broken = [], 0, []
    for f, p in common.compile_many(jobs):
        if p.returncode != 0:
            broken.append((f, p.stderr[:2000]))
        for line in p.stderr.splitlines():
            if "[-Wformat" not in line:
                continue
            if INT64_NOISE.search(line):
                dropped += 1
                continue
            # The stand-in engine itself isn't the game's code.
            if "/mock/" in line or "/fmt_include/" in line:
                continue
            findings.append(line.replace(gen + "/", "Source/Delve/").replace(common.TESTS + "/", "Tools/LogicTests/"))
    for f, err in broken:
        print(f"compile failed: {f}\n{err}")
    for line in findings:
        print(line)
    print(f"fmt: {len(jobs)} files, {len(findings)} findings, {dropped} int64/long-long platform reports ignored")
    return 1 if findings or broken else 0

if __name__ == "__main__":
    sys.exit(main())
