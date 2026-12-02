#!/usr/bin/env bash
set -Eeuo pipefail

# Download one explicitly selected Hugging Face dataset file with curl.
# This is intentionally not an unattended 8B-token bulk downloader.

usage() {
  cat <<'USAGE'
Usage:
  fetch_hf_dataset.sh OWNER/DATASET PATH/INSIDE/DATASET [OUTPUT_DIR]

Example:
  fetch_hf_dataset.sh HuggingFaceFW/fineweb-2 data/eng_Latn/train-00000-of-00010.parquet ./data/raw

Requirements: curl, jq, sha256sum
The caller must review and accept the dataset license/terms before downloading.
USAGE
}

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" || $# -lt 2 || $# -gt 3 ]]; then
  usage
  exit 2
fi

repo_id="$1"
dataset_path="$2"
out_dir="${3:-./data/raw}"

if [[ ! "$repo_id" =~ ^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$ ]]; then
  echo "ERROR: invalid dataset repository id" >&2
  exit 2
fi
if [[ "$dataset_path" == /* || "$dataset_path" == *".."* || "$dataset_path" == *$'\n'* ]]; then
  echo "ERROR: dataset path must be a safe relative path" >&2
  exit 2
fi
command -v curl >/dev/null || { echo "ERROR: curl is required" >&2; exit 2; }
command -v jq >/dev/null || { echo "ERROR: jq is required" >&2; exit 2; }
command -v sha256sum >/dev/null || { echo "ERROR: sha256sum is required" >&2; exit 2; }

mkdir -p "$out_dir"
safe_name="${repo_id//\//__}"
meta="$out_dir/${safe_name}.metadata.json"
card="$out_dir/${safe_name}.README.md"
# Keep path separators intact for Hugging Face's /resolve/ route.
file_name="${dataset_path##*/}"
dest="$out_dir/$file_name"

echo "[1/4] Fetching dataset metadata with curl..."
curl --fail --location --retry 3 --retry-delay 2 \
  "https://huggingface.co/api/datasets/$repo_id" -o "$meta"

license="$(jq -r '.cardData.license // .cardData.license_name // "unknown"' "$meta")"
revision="$(jq -r '.sha // "unknown"' "$meta")"
if [[ "$license" == "unknown" || "$license" == "null" ]]; then
  echo "ERROR: no machine-readable license found. Review the dataset card manually; refusing download." >&2
  exit 3
fi

echo "Dataset: $repo_id"
echo "License metadata: $license"
echo "Revision: $revision"
echo "Review the dataset card and upstream terms before continuing."
read -r -p "Have you reviewed and accepted the applicable license/terms? Type YES: " accepted
if [[ "$accepted" != "YES" ]]; then
  echo "Cancelled; no dataset shard downloaded."
  exit 4
fi

echo "[2/4] Fetching dataset card..."
curl --fail --location --retry 3 --retry-delay 2 \
  "https://huggingface.co/datasets/$repo_id/resolve/main/README.md" -o "$card"

echo "[3/4] Downloading the explicitly selected file..."
curl --fail --location --retry 3 --retry-delay 2 \
  "https://huggingface.co/datasets/$repo_id/resolve/main/$dataset_path" -o "$dest"

echo "[4/4] Recording provenance and SHA-256..."
sha="$(sha256sum "$dest" | awk '{print $1}')"
jq -n \
  --arg repo "$repo_id" \
  --arg path "$dataset_path" \
  --arg license "$license" \
  --arg revision "$revision" \
  --arg sha256 "$sha" \
  --arg file "$file_name" \
  '{dataset_repo:$repo, dataset_path:$path, license_metadata:$license, dataset_revision:$revision, file:$file, sha256:$sha256, review_required:true}' \
  > "$dest.provenance.json"

echo "Downloaded: $dest"
echo "SHA-256: $sha"
echo "Provenance: $dest.provenance.json"
echo "NOTE: this shard is not yet cleaned, deduplicated, tokenizer-counted, or approved for training."
