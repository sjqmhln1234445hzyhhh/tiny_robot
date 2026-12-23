#!/usr/bin/env python3
"""Generate src/vocab_fonts.h (custom U8g2 pixel fonts for the study screen).

Pipeline:
  1. Rasterize DejaVu Sans Bold 14px + 13px fallback (ASCII words) and
     DejaVu Sans 11px (ASCII + IPA) from TTF into BDF bitmaps using Pillow.
  2. Convert each BDF with U8g2's bdfconv tool (not included in this repo).
  3. Concatenate the generated arrays into src/vocab_fonts.h.

Only the IPA characters actually used by data/vocab/core.tsv are added to the
IPA font, keeping the firmware small. DejaVu fonts are distributed under the
Bitstream Vera / DejaVu license; see https://dejavu-fonts.github.io/License.html
"""

from __future__ import annotations

import argparse
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ASCII = [chr(c) for c in range(32, 127)]


def make_bdf(ttf_path: Path, pixel_size: int, chars: list[str], out_path: Path,
             ps_name: str, threshold: int) -> None:
    font = ImageFont.truetype(str(ttf_path), pixel_size)
    ascent, descent = font.getmetrics()

    glyphs = []
    max_w = 0
    max_top = 0
    max_bottom = 0

    for ch in sorted(set(chars), key=ord):
        cp = ord(ch)
        advance = max(1, int(round(font.getlength(ch))))
        if ch == " ":
            glyphs.append(dict(cp=cp, name="space", advance=advance, w=0, h=0,
                               xoff=0, yoff=0, rows=[]))
            continue

        left, top, right, bottom = font.getbbox(ch, anchor="ls")
        w = max(0, right - left)
        h = max(0, bottom - top)
        if w == 0 or h == 0:
            glyphs.append(dict(cp=cp, name=f"u{cp:04X}", advance=advance, w=0, h=0,
                               xoff=0, yoff=0, rows=[]))
            continue

        img = Image.new("L", (w, h), 0)
        ImageDraw.Draw(img).text((-left, -top), ch, font=font, fill=255, anchor="ls")
        pixels = img.load()
        rows = []
        for y in range(h):
            row = ""
            byte = 0
            bits = 0
            for x in range(w):
                byte = (byte << 1) | (1 if pixels[x, y] >= threshold else 0)
                bits += 1
                if bits == 8:
                    row += f"{byte:02X}"
                    byte = 0
                    bits = 0
            if bits:
                row += f"{byte << (8 - bits):02X}"
            rows.append(row)

        max_w = max(max_w, w)
        max_top = max(max_top, -top)
        max_bottom = max(max_bottom, bottom)
        glyphs.append(dict(cp=cp, name=f"u{cp:04X}", advance=advance, w=w, h=h,
                           xoff=left, yoff=-bottom, rows=rows))

    font_ascent = max(ascent, max_top)
    font_descent = max(descent, max_bottom)
    max_w = max(max_w, 1)
    font_h = font_ascent + font_descent

    with out_path.open("w", encoding="ascii", newline="\n") as f:
        f.write("STARTFONT 2.1\n")
        f.write(f"FONT -misc-{ps_name}-Medium-R-Normal--{pixel_size}-{pixel_size * 10}-"
                f"72-72-P-{pixel_size * 10}-ISO10646-1\n")
        f.write(f"SIZE {pixel_size} 72 72\n")
        f.write(f"FONTBOUNDINGBOX {max_w} {font_h} 0 {-font_descent}\n")
        f.write("STARTPROPERTIES 4\n")
        f.write(f"FONT_ASCENT {font_ascent}\n")
        f.write(f"FONT_DESCENT {font_descent}\n")
        f.write(f"PIXEL_SIZE {pixel_size}\n")
        f.write('FONT_NAME "XiaoMian-Vocab"\n')
        f.write("ENDPROPERTIES\n")
        f.write(f"CHARS {len(glyphs)}\n")
        for g in glyphs:
            f.write(f"STARTCHAR {g['name']}\n")
            f.write(f"ENCODING {g['cp']}\n")
            f.write(f"SWIDTH {g['advance'] * 1000 // pixel_size} 0\n")
            f.write(f"DWIDTH {g['advance']} 0\n")
            f.write(f"BBX {g['w']} {g['h']} {g['xoff']} {g['yoff']}\n")
            f.write("BITMAP\n")
            for row in g["rows"]:
                f.write(row + "\n")
            f.write("ENDCHAR\n")
        f.write("ENDFONT\n")


def used_ipa_chars(vocab_path: Path) -> str:
    chars = set()
    for line in vocab_path.read_text(encoding="utf-8").splitlines():
        parts = line.split("\t")
        if len(parts) >= 2:
            chars.update(ch for ch in parts[1] if ord(ch) > 126)
    return "".join(sorted(chars))


def run_bdfconv(bdfconv: Path, bdf: Path, name: str, out: Path,
                unicode_file: Path | None = None) -> str:
    cmd = [str(bdfconv), "-f", "1", "-b", "0", "-m", "*"]
    if unicode_file:
        cmd += ["-u", str(unicode_file)]
    cmd += ["-n", name, str(bdf), "-o", str(out)]
    subprocess.run(cmd, check=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = out.read_text(encoding="utf-8")
    # Keep the generated array declaration but drop the long comments for a tidy header.
    start = text.find("const uint8_t ")
    if start < 0:
        raise RuntimeError(f"unexpected bdfconv output for {name}")
    return "\n".join(line.rstrip() for line in text[start:].strip().splitlines())


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--bdfconv", required=True, help="path to U8g2 bdfconv executable")
    ap.add_argument("--word-ttf", default=r"C:\Windows\Fonts\DejaVuSans-Bold.ttf")
    ap.add_argument("--ipa-ttf", default=r"C:\Windows\Fonts\DejaVuSans.ttf")
    ap.add_argument("--vocab", default="data/vocab/core.tsv")
    ap.add_argument("--out", default="src/vocab_fonts.h")
    args = ap.parse_args()

    ipa_extra = used_ipa_chars(Path(args.vocab))
    with tempfile.TemporaryDirectory(prefix="xiaomian_fonts_") as tmp:
        tmp_dir = Path(tmp)
        word14_bdf = tmp_dir / "word14.bdf"
        word13_bdf = tmp_dir / "word13.bdf"
        ipa_bdf = tmp_dir / "ipa11.bdf"
        ipa_chars = tmp_dir / "ipa_chars.txt"
        word14_c = tmp_dir / "word14.c"
        word13_c = tmp_dir / "word13.c"
        ipa_c = tmp_dir / "ipa11.c"

        make_bdf(Path(args.word_ttf), 14, ASCII, word14_bdf, "XiaoMianWord14", threshold=96)
        make_bdf(Path(args.word_ttf), 13, ASCII, word13_bdf, "XiaoMianWord13", threshold=96)
        make_bdf(Path(args.ipa_ttf), 11, ASCII + list(ipa_extra), ipa_bdf,
                 "XiaoMianIpa11", threshold=48)
        ipa_chars.write_text(ipa_extra, encoding="utf-8")

        word14_font = run_bdfconv(Path(args.bdfconv), word14_bdf, "vocab_font_word14", word14_c)
        word13_font = run_bdfconv(Path(args.bdfconv), word13_bdf, "vocab_font_word13", word13_c)
        ipa_font = run_bdfconv(Path(args.bdfconv), ipa_bdf, "vocab_font_ipa11", ipa_c,
                               unicode_file=ipa_chars)

    header = (
        "#pragma once\n"
        "// Subset pixel fonts generated for 小眠's vocabulary study screen.\n"
        "// Source glyphs: DejaVu Sans (Bitstream Vera / DejaVu license, free to use).\n"
        "// Word: DejaVuSans-Bold 14px/13px ASCII; IPA: DejaVuSans 11px ASCII + IPA/IPA Extensions.\n"
        "// Generated with tools/build_vocab_fonts.py + U8g2 bdfconv; see README.md.\n\n"
        + word14_font + "\n\n" + word13_font + "\n\n" + ipa_font + "\n"
    )
    Path(args.out).write_text(header, encoding="utf-8")
    print(f"IPA extra chars ({len(ipa_extra)}): {ipa_extra}")
    print(f"wrote {args.out} ({len(header)} bytes)")


if __name__ == "__main__":
    main()
