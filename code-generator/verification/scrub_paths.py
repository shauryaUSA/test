"""Replace absolute paths in stdin with <build>/<repo>/<home> placeholders.

Usage: scrub_paths.py REPO BUILD HOME PROFILE < in > out
"""
import re, sys
repo, build, home, profile = sys.argv[1:5]
text = sys.stdin.read()
def variants(p):
    if not p:
        return []
    out = {p, p.replace("\\", "/"), p.replace("/", "\\")}
    m = re.match(r"^/([a-zA-Z])/(.*)$", p.replace("\\", "/"))
    if m:  # MSYS /c/... -> C:/...
        win = f"{m.group(1).upper()}:/{m.group(2)}"
        out |= {win, win.replace("/", "\\")}
    m = re.match(r"^([a-zA-Z]):[/\\](.*)$", p)
    if m:
        out.add(f"/{m.group(1).lower()}/{m.group(2)}".replace("\\", "/"))
    return sorted(out, key=len, reverse=True)
for path, tag in ((build, "<build>"), (repo, "<repo>"), (profile, "<home>"), (home, "<home>")):
    for v in variants(path):
        text = re.sub(re.escape(v), tag, text, flags=re.IGNORECASE)
sys.stdout.write(text)
