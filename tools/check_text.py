"""Vérifie les tirets longs dans les fichiers texte suivis par Git."""
from pathlib import Path
import subprocess
import sys

files = subprocess.check_output(["git", "ls-files", "-z"]).decode().split("\0")
bad = []
for name in filter(None, files):
    path = Path(name)
    if path.name == "LICENSE":
        continue
    try:
        text = path.read_text(encoding="utf-8")
    except (UnicodeDecodeError, FileNotFoundError):
        continue
    for line_no, line in enumerate(text.splitlines(), 1):
        if "\u2013" in line or "\u2014" in line:
            bad.append(f"{name}:{line_no}")

for issue in bad:
    print(f"Tiret long interdit : {issue}", file=sys.stderr)
sys.exit(bool(bad))
