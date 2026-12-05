"""Builds and runs the logic tests: the game's real C++ compiled against a stand-in engine (mock/UEMock.h).
Needs g++ or clang++ (C++20).   python3 run_tests.py          run the tests
                                python3 run_tests.py --dump   also write floors.json and rooms.json for the maps"""
import glob, os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "..", "Source", "Delve")
BUILD = os.path.join(HERE, "build")
MOCK = os.path.join(HERE, "mock")
CXX = shutil.which("g++") or shutil.which("clang++")

def prepare():
    """Copies the game sources, giving each class what Unreal's header tool would (Super, StaticClass)."""
    gen = os.path.join(BUILD, "src")
    shutil.rmtree(gen, ignore_errors=True)
    os.makedirs(gen)
    inc = os.path.join(BUILD, "engine")
    os.makedirs(inc, exist_ok=True)
    for f in glob.glob(SRC + "/*.h") + glob.glob(SRC + "/*.cpp"):
        s = open(f, encoding="utf-8").read()
        for header in re.findall(r'#include "([^"]+)"', s):
            if header.endswith(".generated.h"):
                open(os.path.join(gen, header), "w").write("")
            elif not os.path.exists(os.path.join(SRC, header)):
                p = os.path.join(inc, header)
                os.makedirs(os.path.dirname(p), exist_ok=True)
                open(p, "w").write('#pragma once\n#include "UEMock.h"\n')
        if f.endswith(".h"):
            out, base = [], None
            for line in s.split("\n"):
                m = re.match(r"\s*class\s+DELVE_API\s+(\w+)\s*:\s*public\s+(\w+)", line)
                if m:
                    base = m.group(2)
                if "GENERATED_BODY()" in line:
                    line = line.replace("GENERATED_BODY()", f"public: using Super = {base}; static UClass* StaticClass() {{ return nullptr; }} private:" if base else "")
                    base = None
                out.append(line)
            s = "\n".join(out)
        open(os.path.join(gen, os.path.basename(f)), "w", encoding="utf-8").write(s)
    return gen, inc

def build(gen, inc):
    objs = []
    flags = ["-std=c++20", "-O1", "-w", "-I", MOCK, "-I", inc, "-I", gen]
    procs = []
    for cpp in sorted(glob.glob(gen + "/*.cpp")) + [os.path.join(HERE, "tests.cpp")]:
        obj = os.path.join(BUILD, os.path.basename(cpp) + ".o")
        objs.append(obj)
        procs.append((cpp, [CXX] + flags + ["-c", cpp, "-o", obj]))
    ok = True
    # A few at a time, so a small machine doesn't run out of memory.
    from concurrent.futures import ThreadPoolExecutor
    def compile_one(job):
        return job[0], subprocess.run(job[1], stderr=subprocess.PIPE, text=True)
    with ThreadPoolExecutor(max_workers=max(1, min(6, (os.cpu_count() or 2) * 2))) as pool:
        for cpp, p in pool.map(compile_one, procs):
            if p.returncode != 0:
                ok = False
                print("compile failed:", os.path.basename(cpp)); print(p.stderr[:3000])
    if not ok:
        sys.exit(2)
    exe = os.path.join(BUILD, "delve_tests")
    r = subprocess.run([CXX] + objs + ["-o", exe], capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stderr[:4000]); sys.exit(2)
    return exe

if __name__ == "__main__":
    if not CXX:
        sys.exit("Needs g++ or clang++.")
    exe = build(*prepare())
    code = subprocess.run([exe]).returncode
    if "--dump" in sys.argv:
        subprocess.run([exe, "--dump", os.path.join(HERE, "floors.json")])
        subprocess.run([exe, "--rooms", os.path.join(HERE, "rooms.json")])
        subprocess.run([exe, "--keys", os.path.join(HERE, "keys.json")])
        subprocess.run([exe, "--icons", os.path.join(HERE, "icons.json")])
    sys.exit(code)
