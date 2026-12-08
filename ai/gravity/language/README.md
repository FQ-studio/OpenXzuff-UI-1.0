# Gravity Language — UK & US English Foundation (Batch 001)

This directory contains an initial AI-generated seed dataset for British English (en-GB) and American English (en-US).

## Contents
- `UA-UK/lexicon/seed-001.jsonl`: regional vocabulary records for en-GB.
- `UA-US/lexicon/seed-001.jsonl`: paired regional vocabulary records for en-US.
- `UA-UK/grammar/seed-001.jsonl`: British English usage notes.
- `UA-US/grammar/seed-001.jsonl`: American English usage notes.
- `UA-UK/manifest.json`, `UA-US/manifest.json`: record counts and dataset metadata.

## Data status
All records in this batch are AI-generated draft material. They are not a licensed dictionary, not a complete language reference, and have not yet received independent human review. The `review_status` field is therefore `needs_human_review`.

## Schema principles
- Locale tags use BCP 47 conventions: `en-GB` and `en-US`.
- Country/variety folders are project-specific GMSE identifiers, not official language codes.
- Regional equivalents are linked explicitly; they are not assumed to be perfectly interchangeable.
- Keep British and American records separate so each can be expanded and validated independently.

## Next validation
1. Run JSONL schema validation.
2. Check duplicate IDs and headwords.
3. Review regional equivalence and example naturalness.
4. Add source/licence metadata for any externally sourced records in future batches.
5. Generate SHA-256 checksums in the GMSE build pipeline.
