"""Unity-build audit: the game's .cpp files still compile when merged into one file, as Unreal does.

Unreal's unity build pastes several .cpp files into one translation unit. Two files that each define a helper
with the same name in an anonymous namespace (or as a file-level static) then clash, and a file-level
'using namespace' or an un-#undef'd #define leaks into every file pasted after it.

Checks:
  1. Compiles one unity file holding every game .cpp, in name order and again in reverse order (Unreal's
     grouping and order vary, and an order-dependent leak can show up only one way round). Any error fails.
  2. Reports a 'using namespace' at file scope in any .cpp or header.
  3. Reports a #define in a .cpp that isn't #undef'd later in the same file.

Usage:  python3 Tools/Audits/anon.py        exit code 0 = clean, 1 = findings
"""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common

def unity_errors(gen, inc, files, name):
    path = os.path.join(common.WORK, name)
    with open(path, "w") as f:
        f.write("// Audit-only unity file, as Unreal's build would make it.\n")
        for c in files:
            f.write(f'#include "{os.path.join(gen, c)}"\n')
    argv = [common.CXX, "-std=c++20", "-fsyntax-only", "-w", "-fmax-errors=50",
            "-I", common.MOCK, "-I", inc, "-I", gen, path]
    (_, p), = common.compile_many([(name, argv)])
    errs = [l.replace(gen + "/", "Source/Delve/") for l in p.stderr.splitlines() if "error" in l or "note: previous" in l or "note: '" in l]
    return p.returncode, errs

def scope_checks(path):
    raw = open(path, encoding="utf-8").read()
    text = common.strip_comments_and_strings(raw)
    found, depth = [], 0
    for ln, line in enumerate(text.split("\n"), 1):
        if depth == 0 and re.search(r"\busing\s+namespace\b", line):
            found.append(f"{common.rel(path)}:{ln}: file-scope 'using namespace' leaks into later unity files")
        depth += line.count("{") - line.count("}")
    if path.endswith(".cpp"):
        lines = text.split("\n")
        for ln, line in enumerate(lines, 1):
            m = re.match(r"\s*#\s*define\s+(\w+)", line)
            if m and m.group(1) not in ("LOCTEXT_NAMESPACE",):
                rest = "\n".join(lines[ln:])
                if not re.search(r"#\s*undef\s+" + m.group(1) + r"\b", rest):
                    found.append(f"{common.rel(path)}:{ln}: #define {m.group(1)} is never #undef'd, so it leaks into later unity files")
            elif m and not re.search(r"#\s*undef\s+LOCTEXT_NAMESPACE\b", "\n".join(lines[ln:])):
                found.append(f"{common.rel(path)}:{ln}: LOCTEXT_NAMESPACE is never #undef'd")
    return found

def main():
    gen, inc = common.prepare()
    os.makedirs(common.WORK, exist_ok=True)
    files = sorted(f for f in os.listdir(gen) if f.endswith(".cpp"))
    findings = []
    for order, name in ((files, "unity_forward.cpp"), (files[::-1], "unity_reverse.cpp")):
        code, errs = unity_errors(gen, inc, order, name)
        if code != 0:
            findings.append(f"unity build ({name}) failed:")
            findings += ["  " + e for e in errs] or ["  (no error lines captured; rerun the compile by hand)"]
    for path in common.sources("*.cpp") + common.sources("*.h"):
        findings += scope_checks(path)
    for f in findings:
        print(f)
    count = sum(1 for f in findings if not f.endswith("failed:") and not f.startswith("  note"))
    print(f"anon: {len(files)} .cpp files merged both ways, {count} findings")
    return 1 if findings else 0

if __name__ == "__main__":
    sys.exit(main())
