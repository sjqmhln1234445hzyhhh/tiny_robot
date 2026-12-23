#!/usr/bin/env python3
"""Re-subset the variable Noto Serif SC font embedded in docs/current-features.html.

The feature page is a standalone offline HTML file: its CSS embeds a WOFF as a
base64 data URI. After changing the visible text, run this script so the subset
covers every character used on the page while keeping the file small.

Requires: fonttools, and the full font NotoSerifSC-VF.ttf (default Windows path).
"""

from __future__ import annotations

import argparse
import base64
import io
import re
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont

DATA_URI_RE = re.compile(r"data:font/woff;base64,[A-Za-z0-9+/=]+")


def collect_codepoints(html: str) -> list[int]:
    # Drop the binary font data so CSS/base64 bytes don't pollute the subset.
    text = DATA_URI_RE.sub("DATA_URI", html)
    return sorted({ord(ch) for ch in text if ord(ch) >= 0x20 and ch not in "\x7f"})


def subset_font(font_path: Path, codepoints: list[int]) -> bytes:
    font = TTFont(str(font_path))
    options = subset.Options()
    options.layout_features = ["*"]
    options.name_IDs = ["*"]
    options.name_languages = ["*"]
    options.notdef_outline = True
    options.recommended_glyphs = True
    options.glyph_names = False
    subsetter = subset.Subsetter(options=options)
    subsetter.populate(unicodes=codepoints)
    subsetter.subset(font)
    font.flavor = "woff"
    buf = io.BytesIO()
    font.save(buf)
    return buf.getvalue()


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--html", default="docs/current-features.html")
    ap.add_argument("--font", default=r"C:\Windows\Fonts\NotoSerifSC-VF.ttf")
    args = ap.parse_args()

    html_path = Path(args.html)
    font_path = Path(args.font)
    html = html_path.read_text(encoding="utf-8")
    if not DATA_URI_RE.search(html):
        raise SystemExit("no embedded WOFF data URI found")

    codepoints = collect_codepoints(html)
    woff = subset_font(font_path, codepoints)
    b64 = base64.b64encode(woff).decode("ascii")
    new_uri = "data:font/woff;base64," + b64
    updated = DATA_URI_RE.sub(lambda _m: new_uri, html, count=1)

    # Verify all page characters are present in the generated subset.
    check = TTFont(io.BytesIO(woff))
    cmap = check.getBestCmap()
    missing = [chr(cp) for cp in codepoints if cp not in cmap and cp != 0x20]
    if missing:
        raise SystemExit("subset still missing characters: " + "".join(missing[:50]))

    html_path.write_text(updated, encoding="utf-8")
    print(f"characters: {len(codepoints)}")
    print(f"woff bytes: {len(woff)}  base64 chars: {len(b64)}")
    print(f"glyphs: {check['maxp'].numGlyphs}  cmap: {len(cmap)}")
    print(f"updated {html_path}")


if __name__ == "__main__":
    main()
