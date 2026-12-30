"""Create a separate native Chimera input movie for the 12/12 regression test."""
import json
import secrets
import sys
import zipfile

with zipfile.ZipFile(sys.argv[1]) as source:
    project = json.loads(source.read("project.json"))
if project["core"]["name"] != "daytona_recomp":
    raise ValueError("Expected Daytona project")
project.update(id=secrets.token_hex(8), rerecords=0, branches=[], markers=[])
def row(frame):
    buttons = list("..............")
    if 1200 <= frame < 1212 or 1440 <= frame < 1452:
        buttons[10] = "S"
    if 1560 <= frame < 3540 and (frame-1560)%180 < 12:
        buttons[4] = "A"
    if 3600 <= frame < 5280:
        buttons[13] = "r"
    if 4500 <= frame < 4510:
        buttons[2] = "L"
    if 4740 <= frame < 4750:
        buttons[3] = "R"
    if 5280 <= frame < 5580:
        buttons[12] = "l"
    if 5600 <= frame < 5612:
        buttons[9] = "q"
    return "||    0," + "".join(buttons) + "|\n"

with zipfile.ZipFile(sys.argv[2], "x", zipfile.ZIP_DEFLATED) as out:
    out.writestr("project.json", json.dumps(project))
    out.writestr("input.input", "".join(map(row, range(6200))))
