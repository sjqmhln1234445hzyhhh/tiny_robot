#!/usr/bin/env python3
"""Build the offline 考研 vocabulary files used by 小眠.

Wordbooks
---------
full : 考研英语大纲词汇·乱序（5532 条，固定种子随机打乱）
       词表、英式音标、真题例句来自 exam-data/NETEMVocabulary（CC BY-NC-SA 4.0）。
core : 考研英语真题核心·乱序（3051 条，固定种子随机打乱）
       词条集合取自 NETEMVocabulary 的 data/core/netem_core_reranked.json，
       同样用固定种子随机打乱，方便按序号/单词查找。
释义 : 使用 YanWords 内置的考研释义（MIT 项目）并按中文标点整理；每条比原始
       NETEM 简短释义更完整，覆盖全部 5532 词。

Outputs (LittleFS /vocab/):
  kaoyan.tsv - full list body: word, ipa, meaning, example, example_zh
  full.idx   - uint32 little-endian byte offsets for full list (5532 + 1)
  core.idx   - uint32 little-endian byte offsets for core list (3051 + 1)
  full.words / core.words - one word per line, same order as the indexes
  meta.json  - available lists, default list, file names
"""

from __future__ import annotations

import argparse
import json
import random
import re
import struct
import urllib.request
from pathlib import Path

DEFAULT_FULL = "https://cdn.jsdelivr.net/gh/exam-data/NETEMVocabulary@master/netem_full_list.json"
DEFAULT_CORE = "https://cdn.jsdelivr.net/gh/exam-data/NETEMVocabulary@master/data/core/netem_core_reranked.json"
DEFAULT_YANWORDS = "https://cdn.jsdelivr.net/gh/IKTNF/YanWords@main/www/js/wordlist.js"

FULL_NAME = "考研英语大纲词汇·乱序"
CORE_NAME = "考研英语真题核心·乱序"

# Fixed seeds make the shuffled wordbooks reproducible on every build/machine.
FULL_SHUFFLE_SEED = 20280501
CORE_SHUFFLE_SEED = 20280502

POS_RE = re.compile(
    r"^(n|v|vt|vi|adj|adv|prep|conj|pron|art|num|aux|int|abbr|modal|det|pl|phr|a|ad)\.",
    re.I,
)

BAD_FIXES = [
    ("啰嗦", "唠叨"),
    ("烦乁", "烦躁"),
    ("犠牲", "牺牲"),
    ("蹚水", "趟水"),
    ("·", "-"),
]

# YanWords merges the proper noun and common word; keep the capitalised month separate.
SPECIAL_MEANINGS = {
    "May": "n. 五月",
    "may": "aux. 可以，能够；可能；祝愿，祈使；v. 可能",
    "March": "n. 三月",
    "march": "n. 行进，行军；进行曲；v. 行进，行军",
}


def load_text(source: str) -> str:
    path = Path(source)
    if path.exists():
        return path.read_text(encoding="utf-8")
    req = urllib.request.Request(source, headers={"User-Agent": "xiaomian-vocab-builder/2.0"})
    with urllib.request.urlopen(req, timeout=120) as resp:
        return resp.read().decode("utf-8")


def clean_field(value: object) -> str:
    text = "" if value is None else str(value)
    text = text.replace("\u00a0", " ")
    text = re.sub(r"[\t\r\n]+", " ", text)
    text = re.sub(r" {2,}", " ", text)
    return text.strip()


def extract_list(document: dict, preferred_key: str | None = None) -> list[dict]:
    if preferred_key and isinstance(document.get(preferred_key), list):
        return document[preferred_key]
    for value in document.values():
        if isinstance(value, list):
            return value
    raise SystemExit("source JSON has no word list")


def clean_meaning(raw: str, fallback: str) -> str:
    lines = [ln.strip() for ln in raw.replace("\r", "").split("\n") if ln.strip()]
    if len(lines) > 1 and not POS_RE.match(lines[-1]):
        lines = lines[:-1]  # drop the redundant short summary line
    text = "；".join(lines) if lines else fallback
    for bad, good in BAD_FIXES:
        text = text.replace(bad, good)
    # The OLED uses U8g2's GB2312 subset font. Ensure every non-ASCII char exists in GB2312.
    out = []
    for ch in text:
        if ord(ch) < 128:
            out.append(ch)
            continue
        try:
            ch.encode("gb2312")
        except UnicodeEncodeError:
            raise SystemExit(f"meaning contains non-GB2312 character {ch!r} (U+{ord(ch):04X}): {text}")
        out.append(ch)
    return clean_field("".join(out)) or clean_field(fallback)


def load_yanwords(source: str) -> tuple[dict[str, list], dict[str, list]]:
    text = load_text(source)
    start = text.find("[")
    end = text.rfind("]")
    if start < 0 or end < start:
        raise SystemExit("unexpected YanWords wordlist.js format")
    rows = json.loads(text[start:end + 1])
    exact: dict[str, list] = {}
    lower: dict[str, list] = {}
    for row in rows:
        if not isinstance(row, list) or len(row) < 5:
            continue
        word = str(row[0]).strip()
        exact[word] = row
        lower.setdefault(word.lower(), row)
    return exact, lower


def build_entries(full_words: list[dict], exact_defs: dict[str, list],
                  lower_defs: dict[str, list], core_words: list[dict]):
    # Detect key names by position from NETEM's documented schema.
    keys = list(full_words[0].keys())
    if len(keys) < 15:
        raise SystemExit("unexpected NETEM schema")
    if "原序号" in keys:
        names = ["seq", "orig", "freq", "word", "ipa", "defn", "alt", "cat",
                 "cefr", "academic", "advanced", "score", "example", "example_zh",
                 "source", "exam_count"]
    else:
        names = ["seq", "freq", "word", "ipa", "defn", "alt", "cat",
                 "cefr", "academic", "advanced", "score", "example", "example_zh",
                 "source", "exam_count"]
    K = dict(zip(names, keys))

    entries: dict[str, dict] = {}
    for item in full_words:
        word = clean_field(item.get(K["word"]))
        if not word:
            continue
        ipa = clean_field(item.get(K["ipa"]))
        if ";" in ipa:
            ipa = ipa.split(";", 1)[0].strip()
        netem_def = clean_field(item.get(K["defn"]))
        yan = exact_defs.get(word) or lower_defs.get(word.lower())
        if word in SPECIAL_MEANINGS:
            meaning = SPECIAL_MEANINGS[word]
        elif yan:
            meaning = clean_meaning(str(yan[4]), netem_def)
        else:
            meaning = netem_def
        example = clean_field(item.get(K["example"]))
        example_zh = clean_field(item.get(K["example_zh"]))
        if not ipa or not meaning or not example or not example_zh:
            raise SystemExit(f"missing field for {word!r}")
        entries[word] = {
            "word": word,
            "ipa": ipa,
            "meaning": meaning,
            "example": example,
            "example_zh": example_zh,
        }

    # Full list: alphabetical A-Z (case-insensitive, deterministic).
    full_sorted = sorted(entries.values(), key=lambda e: (e["word"].lower(), e["word"]))

    # Core list: word set comes from NETEM's core list; sort alphabetically too.
    core_seen: set[str] = set()
    core_sorted = []
    for item in core_words:
        word = clean_field(item.get(K["word"]))
        if not word or word in core_seen:
            continue
        if word not in entries:
            match = next((w for w in entries if w.lower() == word.lower()), None)
            if not match:
                raise SystemExit(f"core word not in full list: {word!r}")
            word = match
        core_seen.add(word)
        core_sorted.append(entries[word])
    core_sorted.sort(key=lambda e: (e["word"].lower(), e["word"]))
    return full_sorted, core_sorted


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--netem-full", default=DEFAULT_FULL, help="URL or local netem_full_list.json")
    ap.add_argument("--netem-core", default=DEFAULT_CORE, help="URL or local netem_core(_reranked).json")
    ap.add_argument("--yanwords", default=DEFAULT_YANWORDS, help="URL or local YanWords wordlist.js")
    ap.add_argument("--out-dir", default="data/vocab")
    args = ap.parse_args()

    full_doc = json.loads(load_text(args.netem_full))
    core_doc = json.loads(load_text(args.netem_core))
    full_words = extract_list(full_doc, "词汇表")
    core_words = extract_list(core_doc, "词汇表")
    exact_defs, lower_defs = load_yanwords(args.yanwords)

    full_entries, core_entries = build_entries(full_words, exact_defs, lower_defs, core_words)

    # Randomize both books deterministically; output order is no longer alphabetical.
    random.Random(FULL_SHUFFLE_SEED).shuffle(full_entries)
    random.Random(CORE_SHUFFLE_SEED).shuffle(core_entries)

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    tsv_path = out_dir / "kaoyan.tsv"
    full_idx_path = out_dir / "full.idx"
    core_idx_path = out_dir / "core.idx"
    full_words_path = out_dir / "full.words"
    core_words_path = out_dir / "core.words"
    meta_path = out_dir / "meta.json"

    offsets: dict[str, int] = {}
    end_offset = 0
    with tsv_path.open("wb") as f:
        for entry in full_entries:
            offsets[entry["word"]] = end_offset
            line = "\t".join([
                entry["word"], entry["ipa"], entry["meaning"],
                entry["example"], entry["example_zh"],
            ]) + "\n"
            data = line.encode("utf-8")
            f.write(data)
            end_offset += len(data)

    def write_index_and_words(entries: list[dict], idx_path: Path, words_path: Path) -> None:
        with idx_path.open("wb") as f:
            for entry in entries:
                f.write(struct.pack("<I", offsets[entry["word"]]))
            f.write(struct.pack("<I", end_offset))
        with words_path.open("w", encoding="utf-8", newline="\n") as f:
            for entry in entries:
                f.write(entry["word"] + "\n")

    write_index_and_words(full_entries, full_idx_path, full_words_path)
    write_index_and_words(core_entries, core_idx_path, core_words_path)

    meta = {
        "default": "core",
        "lists": [
            {
                "id": "core",
                "name": CORE_NAME,
                "count": len(core_entries),
                "data": "kaoyan.tsv",
                "index": "core.idx",
                "words": "core.words",
            },
            {
                "id": "full",
                "name": FULL_NAME,
                "count": len(full_entries),
                "data": "kaoyan.tsv",
                "index": "full.idx",
                "words": "full.words",
            },
        ],
        "source": "exam-data/NETEMVocabulary + IKTNF/YanWords",
        "license": "CC BY-NC-SA 4.0 / MIT (see README)",
        "order": "shuffled",
        "seeds": {"full": FULL_SHUFFLE_SEED, "core": CORE_SHUFFLE_SEED},
    }
    with meta_path.open("w", encoding="utf-8", newline="\n") as f:
        f.write(json.dumps(meta, ensure_ascii=False, separators=(",", ":")) + "\n")

    # Remove obsolete single-list files if they exist.
    for old in ("core.tsv",):
        old_path = out_dir / old
        if old_path.exists():
            old_path.unlink()

    total = sum(p.stat().st_size for p in out_dir.iterdir() if p.is_file())
    def_lens = [len(e["meaning"]) for e in full_entries]
    print(f"full list: {len(full_entries)} words, shuffled (seed {FULL_SHUFFLE_SEED}): "
          f"{full_entries[0]['word']} ... {full_entries[-1]['word']}")
    print(f"core list: {len(core_entries)} words, shuffled (seed {CORE_SHUFFLE_SEED}): "
          f"{core_entries[0]['word']} ... {core_entries[-1]['word']}")
    print(f"meaning chars: avg={sum(def_lens)/len(def_lens):.1f} max={max(def_lens)}")
    for p in sorted(out_dir.iterdir()):
        if p.is_file():
            print(f"{p.name}: {p.stat().st_size} bytes")
    print(f"total: {total} bytes")


if __name__ == "__main__":
    main()
