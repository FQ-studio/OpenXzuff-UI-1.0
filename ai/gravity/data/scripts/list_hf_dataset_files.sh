#!/usr/bin/env bash
set -Eeuo pipefail

# Inventory files under a Hugging Face dataset folder using curl.
# Does not download shards. HF tree endpoints return one folder listing at a time.

usage() {
  echo "Usage: list_hf_dataset_files.sh OWNER/DATASET [REVISION] [DATASET_FOLDER] [OUTPUT_JSON]"
}

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" || $# -lt 1 || $# -gt 4 ]]; then
  usage
  exit 2
fi

repo_id="$1"
revision="${2:-main}"
dataset_folder="${3:-data/zsm_Latn/train}"
out="${4:-./dataset-files.json}"

[[ "$repo_id" =~ ^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$ ]] || { echo "ERROR: invalid dataset repo id" >&2; exit 2; }
[[ "$revision" =~ ^[A-Za-z0-9_.-]+$ ]] || { echo "ERROR: invalid revision" >&2; exit 2; }
[[ "$dataset_folder" != /* && "$dataset_folder" != *".."* && "$dataset_folder" != *$'\n'* ]] || { echo "ERROR: unsafe dataset folder" >&2; exit 2; }
command -v curl >/dev/null || { echo "ERROR: curl is required" >&2; exit 2; }
command -v jq >/dev/null || { echo "ERROR: jq is required" >&2; exit 2; }

meta="$(mktemp)"
tree="$(mktemp)"
trap 'rm -f "$meta" "$tree"' EXIT

echo "[1/2] Fetching dataset metadata..."
curl --fail --location --retry 3 --retry-delay 2 \
  "https://huggingface.co/api/datasets/$repo_id" -o "$meta"
license="$(jq -r '.cardData.license // .cardData.license_name // "unknown"' "$meta")"
sha="$(jq -r '.sha // "unknown"' "$meta")"

echo "[2/2] Listing files in $dataset_folder..."
curl --fail --location --retry 3 --retry-delay 2 \
  "https://huggingface.co/api/datasets/$repo_id/tree/$revision/$dataset_folder?recursive=true&expand=true" -o "$tree"

jq -e 'type == "array"' "$tree" >/dev/null || {
  echo "ERROR: Hugging Face tree API did not return a file list" >&2
  cat "$tree" >&2
  exit 5
}

jq --arg repo "$repo_id" --arg revision "$revision" --arg folder "$dataset_folder" --arg license "$license" --arg sha "$sha" '
  {
    dataset_repo:$repo,
    requested_revision:$revision,
    resolved_revision:$sha,
    dataset_folder:$folder,
    license_metadata:$license,
    files:[
      .[] | select(.type == "file") |
      {path:.path, size:(.size // null), oid:(.oid // null), lfs:(.lfs // null)}
    ]
  }
' "$tree" > "$out"

count="$(jq '.files | length' "$out")"
parquet="$(jq '[.files[] | select(.path | endswith(".parquet"))] | length' "$out")"
echo "Found $count file(s), including $parquet Parquet shard(s)."
echo "License metadata: $license"
echo "Inventory: $out"
if [[ "$license" == "unknown" || "$license" == "null" ]]; then
  echo "WARNING: no machine-readable license; do not download for training until manually reviewed."
fi
