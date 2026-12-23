#!/usr/bin/env python3
"""Build the offline 考研 core vocabulary files used by 小眠.

Source:
  exam-data/NETEMVocabulary (CC BY-NC-SA 4.0)
  https://github.com/exam-data/NETEMVocabulary
  netem_beyond_ks3000.json: 2025 考研英语大纲中高中课标以外的 2699 词，
  按考研/四六级/专四专八真题词频降序排列。

Outputs (LittleFS /vocab/):
  meta.json  - list name / count / data file names
  core.tsv   - word, ipa, meaning, example, example_zh (tab separated, UTF-8)
  core.idx   - uint32 little-endian byte offset for each line start + EOF
"""

from __future__ import annotations

import argparse
import json
import re
import struct
import urllib.request
from pathlib import Path

DEFAULT_SOURCE = (
    "https://cdn.jsdelivr.net/gh/exam-data/NETEMVocabulary@master/"
    "netem_beyond_ks3000.json"
)
LIST_NAME = "考研核心高频词"


def load_source(source: str) -> list[dict]:
    path = Path(source)
    if path.exists():
        raw = path.read_text(encoding="utf-8")
    else:
        req = urllib.request.Request(source, headers={"User-Agent": "xiaomian-vocab-builder/1.0"})
        with urllib.request.urlopen(req, timeout=60) as resp:
            raw = resp.read().decode("utf-8")
    doc = json.loads(raw)
    words = next((v for v in doc.values() if isinstance(v, list)), None)
    if not words:
        raise SystemExit("source JSON has no word list")
    return words


def clean_text(value: object) -> str:
    text = "" if value is None else str(value)
    text = text.replace("\u00a0", " ")
    text = re.sub(r"[\t\r\n]+", " ", text)
    text = re.sub(r" {2,}", " ", text)
    return text.strip()


def build(words: list[dict], limit: int):
    entries: list[tuple[str, str, str, str, str]] = []
    seen: set[str] = set()
    skipped = 0
    for item in words:
        if len(entries) >= limit:
            break
        word = clean_text(item.get("单词")).lower()
        ipa = clean_text(item.get("英式音标"))
        meaning = clean_text(item.get("释义"))
        example = clean_text(item.get("例句"))
        example_zh = clean_text(item.get("例句翻译"))

        # The source lists alternative pronunciations separated by "; ".
        # One clean IPA is enough for the 128x64 OLED.
        if ";" in ipa:
            ipa = ipa.split(";", 1)[0].strip()

        if not word or not ipa or not meaning or not example or not example_zh:
            skipped += 1
            continue
        if word in seen:
            skipped += 1
            continue
        seen.add(word)
        entries.append((word, ipa, meaning, example, example_zh))
    return entries, skipped


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", default=DEFAULT_SOURCE, help="URL or local source JSON")
    ap.add_argument("--limit", type=int, default=1500)
    ap.add_argument("--out-dir", default="data/vocab")
    args = ap.parse_args()

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    entries, skipped = build(load_source(args.source), args.limit)
    if len(entries) < args.limit:
        raise SystemExit(f"only {len(entries)} valid entries, expected {args.limit}")

    data_path = out_dir / "core.tsv"
    index_path = out_dir / "core.idx"
    meta_path = out_dir / "meta.json"

    offsets: list[int] = []
    offset = 0
    with data_path.open("wb") as f:
        for row in entries:
            offsets.append(offset)
            line = ("\t".join(row) + "\n").encode("utf-8")
            f.write(line)
            offset += len(line)
        offsets.append(offset)

    with index_path.open("wb") as f:
        for value in offsets:
            f.write(struct.pack("<I", value))

    meta = {
        "name": LIST_NAME,
        "count": len(entries),
        "data": "core.tsv",
        "index": "core.idx",
        "source": "exam-data/NETEMVocabulary",
        "license": "CC BY-NC-SA 4.0",
    }
    meta_text = json.dumps(meta, ensure_ascii=False, separators=(",", ":")) + "\n"
    with meta_path.open("w", encoding="utf-8", newline="\n") as f:
        f.write(meta_text)

    meta_bytes = meta_path.stat().st_size
    print(f"wrote {len(entries)} entries (skipped {skipped})")
    print(f"meta.json: {meta_bytes} bytes")
    print(f"core.tsv:  {data_path.stat().st_size} bytes")
    print(f"core.idx:  {index_path.stat().st_size} bytes")
    print(f"total:     {meta_bytes + data_path.stat().st_size + index_path.stat().st_size} bytes")
    print("first:", entries[0][0], entries[0][1], entries[0][2])
    print("last: ", entries[-1][0], entries[-1][1], entries[-1][2])


if __name__ == "__main__":
    main()
