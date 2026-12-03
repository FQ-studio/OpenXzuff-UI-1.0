# Gravity AI dataset acquisition

This directory contains the acquisition pipeline for the planned **8B-token training corpus** for a **0.5B-parameter Gravity Brain**.

## Use curl to fetch data

The repository includes `scripts/fetch_hf_dataset.sh`. It uses `curl` to retrieve the Hugging Face dataset metadata, dataset card, and one explicitly selected shard. It records the dataset revision, license metadata, and SHA-256 digest.

Example:

```bash
bash ai/gravity/data/scripts/fetch_hf_dataset.sh HuggingFaceFW/fineweb-2 PATH/TO/ONE/PARQUET/SHARD ./data/raw
```

Replace the path with an actual file path listed in the dataset repository. The script requires `curl`, `jq`, and `sha256sum`, and asks for explicit confirmation after showing the license metadata.

## Candidate public datasets to review

These are candidates, not pre-approved training inputs:

- [FineWeb](https://huggingface.co/datasets/HuggingFaceFW/fineweb) — large English web corpus, ODC-By 1.0; also subject to Common Crawl terms.
- [FineWeb2](https://huggingface.co/datasets/HuggingFaceFW/fineweb-2) — multilingual web corpus, ODC-By 1.0; also subject to Common Crawl terms.
- [CommonLingua-Train](https://huggingface.co/datasets/PleIAs/CommonLingua-Train) — multilingual corpus with per-row source and license metadata. Preserve each row's `license`, `creator`, and `identifier` fields.
- [Wikimedia Wikipedia](https://huggingface.co/datasets/wikimedia/wikipedia) — multilingual article text; check the applicable Wikimedia text license and attribution/share-alike obligations.

Dataset cards and terms can change. Review the current upstream card and license before acquisition and before redistribution or training. A dataset repository's overall license label does not necessarily replace per-record licensing obligations.

## Safe acquisition rules

- Fetch one explicitly selected shard at a time; do not blindly download a multi-terabyte corpus.
- Keep raw files outside Git. Never commit downloaded corpus shards, private data, credentials, or access tokens.
- Keep provenance sidecars and immutable source manifests.
- Reject unknown licenses, missing provenance, personal/private data, corrupted files, and unapproved sources.
- Preserve per-record attribution and license fields where supplied.
- Deduplicate before token counting. Count with the pinned Gravity tokenizer, not file size or word count.
- Keep validation and test sources held out from training.
- Do not use unreviewed model-generated answers as ground-truth data.

## 8B-token target mix

| Family | Target |
|---|---:|
| English | 2.0B |
| Malay and Indonesian | 2.0B |
| Other languages | 1.2B |
| STEM and engineering | 1.2B |
| Instruction and dialogue | 0.8B |
| Programming and documentation | 0.8B |
| **Total** | **8.0B** |

These are allocation targets, not acquired or verified token counts. Report actual counts only after cleaning, deduplication, and tokenization with a fixed tokenizer revision.

## Current status

The downloader script and acquisition documentation provide a reproducible starting point. They do **not** mean that the 8B-token corpus has been downloaded or that Gravity Brain has been trained.
