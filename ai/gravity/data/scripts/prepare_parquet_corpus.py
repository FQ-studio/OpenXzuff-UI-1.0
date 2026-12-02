#!/usr/bin/env python3
"""Prepare a licensed Parquet text shard as deduplicated JSONL.GZ.

This is preprocessing only. It does not tokenize with Gravity's tokenizer,
estimate true model tokens, or train a model.
"""
from __future__ import annotations

import argparse
import gzip
import hashlib
import json
import re
from pathlib import Path

from pyarrow.parquet import ParquetFile


def clean_text(value: str) -> str:
    value = value.replace("\\x00", " ")
    value = re.sub(r"\\s+", " ", value).strip()
    return value


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", required=True, help="Parquet file or directory")
    parser.add_argument("--output", required=True, help="Output .jsonl.gz")
    parser.add_argument("--manifest", required=True, help="Output manifest JSON")
    parser.add_argument("--text-column", default="text")
    parser.add_argument("--min-chars", type=int, default=40)
    parser.add_argument("--max-chars", type=int, default=200000)
    args = parser.parse_args()

    source = Path(args.input)
    files = [source] if source.is_file() else sorted(source.rglob("*.parquet"))
    if not files:
        raise SystemExit(f"No Parquet files found under: {source}")

    seen: set[str] = set()
    rows_read = rows_kept = duplicate_rows = rejected_rows = output_bytes = 0
    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)

    with gzip.open(output, "wt", encoding="utf-8", newline="\n", compresslevel=6) as out:
        for file_path in files:
            parquet = ParquetFile(file_path)
            if args.text_column not in parquet.schema_arrow.names:
                raise SystemExit(
                    f"Missing text column '{args.text_column}' in {file_path}; "
                    f"columns={parquet.schema_arrow.names}"
                )
            for batch in parquet.iter_batches(batch_size=1024, columns=[args.text_column]):
                column = batch.column(0)
                for item in column.to_pylist():
                    rows_read += 1
                    if not isinstance(item, str):
                        rejected_rows += 1
                        continue
                    text = clean_text(item)
                    if len(text) < args.min_chars or len(text) > args.max_chars:
                        rejected_rows += 1
                        continue
                    digest = hashlib.sha256(text.encode("utf-8")).hexdigest()
                    if digest in seen:
                        duplicate_rows += 1
                        continue
                    seen.add(digest)
                    record = {"text": text, "source": "HuggingFaceFW/fineweb-2",
                              "language": "zsm_Latn", "text_sha256": digest}
                    line = json.dumps(record, ensure_ascii=False, separators=(",", ":"))
                    out.write(line + "\n")
                    rows_kept += 1
                    output_bytes += len((line + "\n").encode("utf-8"))

    manifest = {
        "pipeline": "gravity-ai-parquet-preprocess-v1",
        "source_dataset": "HuggingFaceFW/fineweb-2",
        "source_language_subset": "zsm_Latn",
        "input_files": [str(p) for p in files],
        "text_column": args.text_column,
        "min_chars": args.min_chars,
        "max_chars": args.max_chars,
        "rows_read": rows_read,
        "rows_kept": rows_kept,
        "exact_duplicates_removed": duplicate_rows,
        "rejected_rows": rejected_rows,
        "uncompressed_jsonl_bytes": output_bytes,
        "output": str(output),
        "token_count": None,
        "token_count_note": "Not measured: Gravity tokenizer is not integrated yet.",
        "training_performed": False,
    }
    Path(args.manifest).parent.mkdir(parents=True, exist_ok=True)
    Path(args.manifest).write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(manifest, indent=2))


if __name__ == "__main__":
    main()
