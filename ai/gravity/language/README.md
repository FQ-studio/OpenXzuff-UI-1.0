# Gravity Language Collections

This directory contains locale-specific language seed datasets for Gravity AI.

## Locale coverage

| Project folder | BCP 47 locale | Variety |
|---|---|---|
| `UA-MY/` | `ms-MY` | Malaysian Malay |
| `UA-ID/` | `id-ID` | Indonesian |
| `UA-UK/` | `en-GB` | British English |
| `UA-US/` | `en-US` | American English |
| `UA-AU/` | `en-AU` | Australian English |
| `UA-CA/` | `en-CA` | Canadian English |
| `UA-NZ/` | `en-NZ` | New Zealand English |
| `UA-IE/` | `en-IE` | Irish English |

The `UA-*` folder identifiers are project-specific GMSE identifiers, not official language codes.

## Dataset layout

Each locale uses JSONL seed files under `lexicon/`, `grammar/`, `phrases/`, and `dialogues/`, plus a `manifest.json`. Records have stable locale-prefixed IDs and a `review_status`.

## Data quality and training gate

The Malaysian Malay and Indonesian batch 001 records are AI-generated starter drafts. They are not complete language references and have not received independent human review. All records are marked `needs_human_review`. Do not treat these seeds as production-ready training data.

Before training:
1. Parse every JSONL line and validate required fields and types.
2. Check unique IDs, duplicates, and manifest counts.
3. Review grammar, naturalness, spelling, regional usage, and register with competent speakers.
4. Add source and licence metadata for externally sourced records.
5. Generate SHA-256 checksums in the GMSE build pipeline.
6. Keep unreviewed drafts out of production training.

Regional equivalents are contextual hints, not guaranteed one-to-one translations.
