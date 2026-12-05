"""Shared helpers for the audits: find the repo, prepare the sources the way the logic tests do, compile checks."""
import glob, os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SRC = os.path.join(ROOT, "Source", "Delve")
TESTS = os.path.join(ROOT, "Tools", "LogicTests")
MOCK = os.path.join(TESTS, "mock")
CXX = shutil.which("g++") or shutil.which("clang++")
WORK = os.path.join(TESTS, "build", "audits")   # git-ignored with the rest of build/

def prepare():
    """Runs the logic tests' own prepare(), so the audits see exactly what the tests compile.
    Returns (gen, inc): the prepared game sources and the stand-in engine headers."""
    if not CXX:
        sys.exit("Needs g++ or clang++.")
    sys.path.insert(0, TESTS)
    import run_tests
    return run_tests.prepare()

def sources(pattern="*"):
    return sorted(glob.glob(os.path.join(SRC, pattern)))

def strip_comments_and_strings(text, keep_strings=False):
    """Blanks out comments (and string/char literals unless keep_strings), keeping line numbers."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i)); i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"[^\n]", " ", text[i:j])); i = j
        elif c in "\"'":
            # raw strings R"( ... )"
            if c == '"' and i > 0 and text[i - 1] == "R":
                m = re.match(r'"([^(]*)\(', text[i:])
                end = text.find(")" + m.group(1) + '"', i) if m else -1
                j = n if end < 0 else end + len(m.group(1)) + 2
            else:
                j = i + 1
                while j < n and text[j] != c:
                    j += 2 if text[j] == "\\" else 1
                j += 1
            lit = text[i:j]
            out.append(lit if keep_strings else c + re.sub(r"[^\n]", " ", lit[1:-1]) + c if len(lit) >= 2 else lit)
            i = j
        else:
            out.append(c); i += 1
    return "".join(out)

def compile_many(jobs, workers=None):
    """jobs: list of (label, argv). Returns list of (label, CompletedProcess)."""
    workers = workers or max(1, min(4, os.cpu_count() or 2))
    def one(job):
        env = dict(os.environ, LC_ALL="C")   # plain ASCII quotes in compiler messages
        return job[0], subprocess.run(job[1], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env)
    with ThreadPoolExecutor(max_workers=workers) as pool:
        return list(pool.map(one, jobs))

def rel(path):
    return os.path.relpath(path, ROOT)
