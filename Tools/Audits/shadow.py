"""Shadow audit: no variable shadows another. Unreal 5.5 treats shadowing as an error by default
(ShadowVariableWarningLevel), and the stand-in build compiles with warnings off, so this recompiles every game
source with -Wshadow and reports any warning that points into the game's own code.

Usage:  python3 Tools/Audits/shadow.py        exit code 0 = clean, 1 = findings
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common

def main():
    gen, inc = common.prepare()
    files = sorted(f for f in os.listdir(gen) if f.endswith(".cpp"))
    jobs = [(f, [common.CXX, "-std=c++20", "-fsyntax-only", "-Wshadow", "-I", common.MOCK, "-I", inc, "-I", gen,
                 os.path.join(gen, f)]) for f in files]
    findings, broken = [], []
    for f, p in common.compile_many(jobs):
        if p.returncode != 0:
            broken.append((f, p.stderr[:2000]))
        lines = p.stderr.splitlines()
        for i, line in enumerate(lines):
            if "[-Wshadow" in line and gen in line:
                note = next((l for l in lines[i + 1:i + 6] if "note: shadowed declaration" in l), "")
                item = line.replace(gen + "/", "Source/Delve/")
                if note:
                    item += "\n    " + note.replace(gen + "/", "Source/Delve/").strip()
                if item not in findings:
                    findings.append(item)
    for f, err in broken:
        print(f"compile failed: {f}\n{err}")
    for f in findings:
        print(f)
    print(f"shadow: {len(files)} files, {len(findings)} findings")
    return 1 if findings or broken else 0

if __name__ == "__main__":
    sys.exit(main())
