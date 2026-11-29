# Gravity Multilingual Language Pattern System (GLPS)

GLPS is the first C++20 language-pattern foundation for Gravity Neural Chat.

## Included in this milestone

- UTF-8 decoding for script-range detection.
- Script-based detection for Thai, Chinese, Japanese, Korean, Arabic, Devanagari/Hindi and Cyrillic/Russian.
- Small lexical-signal detection for Malay, Indonesian, English, Spanish, French, German, Portuguese and Vietnamese.
- Basic sentence-pattern observations: greeting, question, statement and exclamation.
- In-memory counters by detected language and sentence pattern.
- CMake/CTest coverage.

## Important limitations

This is a deterministic baseline, not a neural multilingual model, translator, grammar checker or production-grade language identifier. Lexical detection is intentionally conservative and can return Unknown or confuse related languages. Chinese/Japanese share Han characters; Japanese kana takes priority when present. Hindi detection currently recognizes Devanagari script, not every language written in Devanagari. Sentence classification is heuristic and does not parse full grammar.

GLPS observations are not automatically treated as trusted training data. A future Teaching Chat and dataset-review pipeline must validate examples before they enter neural training.

## Next integration stages

1. Expand Unicode normalization and robust language identification.
2. Add per-language tokenizer and sentence segmentation.
3. Add curated grammar and dialogue corpora.
4. Connect validated patterns to the multilingual tokenizer and neural trainer.
5. Integrate GLPS with Gravity Sentence Engine and the Neural Chat context manager.
