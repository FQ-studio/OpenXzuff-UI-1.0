#!/usr/bin/env python3
"""Prepare a licensed Parquet text shard as deduplicated JSONL.GZ.

Preprocessing only: no Gravity token count and no model training.
"""
from __future__ import annotations

import argparse
import gzip
import hashlib
import json
import re
import sqlite3
from pathlib import Path

from pyarrow.parquet import ParquetFile


def clean_text(value: str) -> str:
    value = value.replace("\x00", " ")
    return re.sub(r"\s+", " ", value).strip()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", required=True, help="Parquet file or directory")
    parser.add_argument("--output", required=True, help="Output .jsonl.gz")
    parser.add_argument("--manifest", required=True, help="Output manifest JSON")
    parser.add_argument("--text-column", default="text")
    parser.add_argument("--min-chars", type=int, default=40)
    parser.add_argument("--max-chars", type=int, default=200000)
    args = parser.parse_args()

    if args.min_chars < 1 or args.max_chars < args.min_chars:
        raise SystemExit("Invalid character limits")

    source = Path(args.input)
    files = [source] if source.is_file() else sorted(source.rglob("*.parquet"))
    if not files:
        raise SystemExit(f"No Parquet files found under: {source}")

    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    db_path = output.with_suffix(output.suffix + ".dedup.sqlite3")
    rows_read = rows_kept = duplicate_rows = rejected_rows = output_bytes = 0

    try:
        with sqlite3.connect(db_path) as db:
            db.execute("PRAGMA journal_mode=OFF")
            db.execute("PRAGMA synchronous=OFF")
            db.execute("CREATE TABLE seen (digest TEXT PRIMARY KEY)")
            with gzip.open(output, "wt", encoding="utf-8", newline="\n", compresslevel=6) as out:
                for file_path in files:
                    parquet = ParquetFile(file_path)
                    if args.text_column not in parquet.schema_arrow.names:
                        raise SystemExit(
                            f"Missing text column '{args.text_column}' in {file_path}; "
                            f"columns={parquet.schema_arrow.names}"
                        )
                    for batch in parquet.iter_batches(batch_size=1024, columns=[args.text_column]):
                        for item in batch.column(0).to_pylist():
                            rows_read += 1
                            if not isinstance(item, str):
                                rejected_rows += 1
                                continue
                            text = clean_text(item)
                            if len(text) < args.min_chars or len(text) > args.max_chars:
                                rejected_rows += 1
                                continue
                            digest = hashlib.sha256(text.encode("utf-8")).hexdigest()
                            inserted = db.execute(
                                "INSERT OR IGNORE INTO seen(digest) VALUES (?)", (digest,)
                            ).rowcount
                            if not inserted:
                                duplicate_rows += 1
                                continue
                            record = {
                                "text": text,
                                "source": "HuggingFaceFW/fineweb-2",
                                "language": "zsm_Latn",
                                "text_sha256": digest,
                            }
                            line = json.dumps(record, ensure_ascii=False, separators=(",", ":"))
                            out.write(line + "\n")
                            rows_kept += 1
                            output_bytes += len((line + "\n").encode("utf-8"))
    finally:
        db_path.unlink(missing_ok=True)

    manifest = {
        "pipeline": "gravity-ai-parquet-preprocess-v2",
        "source_dataset": "HuggingFaceFW/fineweb-2",
        "source_language_subset": "zsm_Latn",
        "input_files": [
            {"path": str(p), "bytes": p.stat().st_size, "sha256": sha256_file(p)}
            for p in files
        ],
        "text_column": args.text_column,
        "min_chars": args.min_chars,
        "max_chars": args.max_chars,
        "rows_read": rows_read,
        "rows_kept": rows_kept,
        "exact_duplicates_removed": duplicate_rows,
        "rejected_rows": rejected_rows,
        "uncompressed_jsonl_bytes": output_bytes,
        "output": str(output),
        "output_bytes": output.stat().st_size,
        "output_sha256": sha256_file(output),
        "token_count": None,
        "token_count_note": "Not measured: Gravity tokenizer is not integrated yet.",
        "training_performed": False,
    }
    Path(args.manifest).parent.mkdir(parents=True, exist_ok=True)
    Path(args.manifest).write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(manifest, indent=2))


if __name__ == "__main__":
    main()
