#!/usr/bin/env bash
set -Eeuo pipefail

# List public files in a Hugging Face dataset repository using curl.
# This only inventories metadata; it does not download corpus data.

usage() {
  echo "Usage: list_hf_dataset_files.sh OWNER/DATASET [REVISION] [OUTPUT_JSON]"
}

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" || $# -lt 1 || $# -gt 3 ]]; then
  usage
  exit 2
fi

repo_id="$1"
revision="${2:-main}"
out="${3:-./dataset-files.json}"

[[ "$repo_id" =~ ^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$ ]] || { echo "ERROR: invalid dataset repo id" >&2; exit 2; }
[[ "$revision" =~ ^[A-Za-z0-9_.-]+$ ]] || { echo "ERROR: invalid revision" >&2; exit 2; }
command -v curl >/dev/null || { echo "ERROR: curl is required" >&2; exit 2; }
command -v jq >/dev/null || { echo "ERROR: jq is required" >&2; exit 2; }

tmp="$(mktemp)"
trap 'rm -f "$tmp"' EXIT

echo "[1/2] Fetching dataset metadata..."
curl --fail --location --retry 3 --retry-delay 2 \
  "https://huggingface.co/api/datasets/$repo_id" -o "$tmp"
license="$(jq -r '.cardData.license // .cardData.license_name // "unknown"' "$tmp")"
sha="$(jq -r '.sha // "unknown"' "$tmp")"

echo "[2/2] Listing repository files..."
tree_tmp="$(mktemp)"
trap 'rm -f "$tmp" "$tree_tmp"' EXIT
curl --fail --location --retry 3 --retry-delay 2 \
  "https://huggingface.co/api/datasets/$repo_id/tree/$revision?recursive=true&expand=true" -o "$tree_tmp"

jq --arg repo "$repo_id" --arg revision "$revision" --arg license "$license" --arg sha "$sha" '
  {
    dataset_repo:$repo,
    requested_revision:$revision,
    resolved_revision:$sha,
    license_metadata:$license,
    parquet_files:[
      .[] | select(.type == "file" and (.path | endswith(".parquet"))) |
      {path:.path, size:(.size // null), oid:(.oid // null)}
    ]
  }
' "$tree_tmp" > "$out"

count="$(jq '.parquet_files | length' "$out")"
echo "Found $count Parquet file(s)."
echo "License metadata: $license"
echo "Inventory: $out"
if [[ "$license" == "unknown" || "$license" == "null" ]]; then
  echo "WARNING: no machine-readable license; do not download for training until manually reviewed."
fi
