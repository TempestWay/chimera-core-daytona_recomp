"""Check input transitions before the first load in one RaceMovie session."""
from pathlib import Path
import re
import sys

log = Path(sys.argv[1]).read_text(errors="replace")
session = log.split("embedded " + sys.argv[2] + "\n")[-1].split("embedded ")[0]
if "embedded " + sys.argv[2] + "\n" not in log:
    raise SystemExit("Session not found")
events = {}
for actual, sent, tick in re.findall(r"buttons (\d+) input (\d+) tick (\d+)", session.split("restore ")[0]):
    if actual != sent:
        raise SystemExit(f"Chimera sent {sent} but game got {actual} at {tick}")
    events[int(tick)-1] = int(actual)
for start, end, mask, released in [
    (1200,1212,1024,0), (1560,1572,16,0),
    (3600,5280,8192,4096), (4500,4510,8196,8192),
    (4740,4750,8200,8192), (5280,5580,4096,0), (5600,5612,512,0),
]:
    if events.get(start)!=mask or events.get(end)!=released:
        raise SystemExit(f"Unexpected or missing transition at {start}..{end}")
print("Input transitions OK")
for line in session.splitlines():
    if line.startswith("restore "):
        print(line)
        if not line.endswith("verified 1"):
            raise SystemExit("Memory verification failed")
divergence = re.search(r"^replay divergence .*$", session, re.M)
if divergence:
    raise SystemExit(divergence.group(0))
if "replay match " not in session:
    print("No replay comparison recorded. Determinism not tested.")
