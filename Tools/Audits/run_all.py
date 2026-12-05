"""Runs every audit in turn and gives one summary. Exit code 0 only if all are clean.

Usage:  python3 Tools/Audits/run_all.py
"""
import os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
AUDITS = ["fmt.py", "anon.py", "iwyu.py", "shadow.py"]

def main():
    results = []
    for a in AUDITS:
        print(f"== {a}", flush=True)
        code = subprocess.run([sys.executable, os.path.join(HERE, a)]).returncode
        results.append((a, code))
        print(flush=True)
    for a, code in results:
        print(f"{'clean   ' if code == 0 else 'FINDINGS'}  {a}")
    return 0 if all(code == 0 for _, code in results) else 1

if __name__ == "__main__":
    sys.exit(main())
