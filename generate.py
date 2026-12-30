from pathlib import Path
import re
from PIL import Image, ImageDraw, ImageFont

src = Path("upstream/src")
digest = re.search(r'kGameSha1\[\] = "([0-9a-f]{40})"', (src/'dt_game_files.h').read_text())[1]
Path("build/expected.h").write_text("static const unsigned char expected[20]={"+",".join(map(str,bytes.fromhex(digest)))+"};")
table = (src/'dt_game_files.cpp').read_text().split('constexpr Known kFiles[] = {')[1].split('};')[0]
assert table.count('{"media/') > 50
Path('build/table.h').write_text(table)
font = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf', 18)
atlas = Image.new("1",(12,24*95))
draw = ImageDraw.Draw(atlas)
for i in range(95):
    draw.text((0,i*24),chr(i+32),fill=1,font=font)
Path("build/font.h").write_text("static const unsigned char font[]={"+",".join(str(int(bool(p))) for p in atlas.getdata())+"};")

