#!/usr/bin/env python3
"""Makes assets/icons.ttf: the icons VitaMoon draws, and nothing else.

The menus use a dozen icons of a Nerd Font (4365 characters, 864 KB), which the
Vita read whole from its memory card at every start-up (0.2 s). This keeps the
characters written in src/gui/guilib.h, and the ASCII ones, drawn as a last
resort when the text fonts are missing.

  python3 tools/art/make_icons.py <a Nerd Font>.ttf

The full font was assets/nerdfont.ttf up to 2.0.0-beta.2 ("mononoki Nerd Font
Complete Mono Windows Compatible", v2). Needs fonttools.
"""
import pathlib
import re
import sys

from fontTools import subset
from fontTools.ttLib import TTFont

root = pathlib.Path(__file__).resolve().parent.parent.parent


def icons():
    text = (root / "src/gui/guilib.h").read_text(encoding="utf-8")
    found = re.findall(r'#define (ICON_\w+)\s+"((?:\\x[0-9a-fA-F]{2})+)"', text)
    return {name: bytes.fromhex(code.replace("\\x", "")).decode("utf-8") for name, code in found}


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    wanted = icons()
    font = TTFont(sys.argv[1])
    known = font.getBestCmap()
    missing = [name for name, char in wanted.items() if ord(char) not in known]
    if missing:
        sys.exit(f"not in this font: {', '.join(missing)}")
    options = subset.Options(hinting=False, layout_features=[], name_IDs=[], notdef_outline=True, glyph_names=False)
    s = subset.Subsetter(options)
    s.populate(unicodes=[ord(c) for c in wanted.values()] + list(range(0x20, 0x7F)))
    s.subset(font)
    # a derived font does not keep the name of the original (SIL Open Font License)
    font["name"].names = []
    for number, value in ((1, "VitaMoon Icons"), (2, "Regular"), (4, "VitaMoon Icons"), (6, "VitaMoonIcons")):
        font["name"].setName(value, number, 3, 1, 0x409)
    out = root / "assets/icons.ttf"
    font.save(out)
    print(f"{out.relative_to(root)}: {len(wanted)} icons, {out.stat().st_size} bytes")


main()
