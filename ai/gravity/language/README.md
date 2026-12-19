# Gravity Language — English Variety Foundation

This directory contains AI-generated seed datasets for six English varieties.

## Locale coverage

| Project folder | BCP 47 locale | Variety |
|---|---|---|
| `UA-UK/` | `en-GB` | British English |
| `UA-US/` | `en-US` | American English |
| `UA-AU/` | `en-AU` | Australian English |
| `UA-CA/` | `en-CA` | Canadian English |
| `UA-NZ/` | `en-NZ` | New Zealand English |
| `UA-IE/` | `en-IE` | Irish English |

The `UA-*` folder identifiers are project-specific GMSE identifiers, not official language codes.

## Dataset layout

Each locale may contain:
- `lexicon/`: headwords, part of speech, definitions, examples and regional equivalents.
- `grammar/`: usage rules with contextual examples.
- `phrases/`: idioms, conversational expressions and register labels.
- `sentence-patterns/`: reusable sentence forms and communicative functions.
- `dialogues/`: short contextual conversations.
- `manifest.json`: locale metadata and record counts.

## Data status and quality

All records in these seed batches are AI-generated drafts. They are not a licensed dictionary, not a complete language reference, and have not received independent human review. The `review_status` field is `needs_human_review`.

Regional equivalents are approximate, not guaranteed one-to-one substitutions. Register, geography, age and context can affect usage. Māori and Irish-language expressions are identified as such where relevant; preserve diacritics such as the macron in `Māori`.

## Validation before training

1. Parse every JSONL line and validate required fields and types.
2. Check unique IDs, duplicate headwords and manifest counts.
3. Review dialect accuracy, regional equivalence, naturalness and register.
4. Add source and licence metadata before importing externally sourced records.
5. Generate SHA-256 checksums in the GMSE build pipeline.
6. Keep draft records out of production training until review and validation pass.
