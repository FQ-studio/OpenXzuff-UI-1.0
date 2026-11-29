# Gravity Multilingual Language Pattern System (GLPS)

GLPS is the deterministic C++20 language-identification and sentence-pattern foundation for Gravity Neural Chat.

## Included in this milestone
- Strict UTF-8 scalar validation for script-range detection (rejects overlong sequences, surrogates and code points above U+10FFFF).
- Script-based detection for Thai, Chinese, Japanese, Korean, Arabic, Devanagari/Hindi and Cyrillic/Russian.
- Japanese kana is checked before the shared Han ideograph range so mixed Kanji/Kana sentences are not misclassified as Chinese.
- Lexical-signal detection for Malay, Indonesian, English, Spanish, French, German, Portuguese and Vietnamese.
- ASCII punctuation is normalized to token boundaries before lexical matching; empty lexicon slots are ignored.
- Basic sentence-pattern observations: greeting, question, statement and exclamation. Greeting phrases are checked before question cues so "Hai, apa khabar?" is observed as a greeting.
- In-memory counters by detected language and sentence pattern.
- `LanguageProfile` exposes the language enum, short language code, display name and right-to-left metadata (currently Arabic is marked RTL).
- GAIL SentenceEngine accepts an explicit response-language value from the upstream chat/language layer and provides deterministic arithmetic-result templates for all 15 current language identifiers.
- CMake/CTest regression coverage includes mixed Japanese text, malformed UTF-8, punctuation, Malay/Indonesian lexical cues, sentence profiles and multilingual response templates.

## Important limitations
This is a deterministic baseline, not a neural multilingual model, translator, grammar checker or production-grade language identifier. Lexical detection is intentionally conservative and can return Unknown or confuse related languages. Hindi detection currently recognizes Devanagari script, not every language written in Devanagari. Sentence classification is heuristic; token counts are not full per-language tokenization. The fixed sentence templates only format arithmetic results; they do not translate arbitrary questions or provide open-ended multilingual conversation.

GLPS observations are not automatically treated as trusted training data. A future Teaching Chat and dataset-review pipeline must validate examples before they enter neural training.

## Next integration stages
1. Add Unicode normalization beyond the current UTF-8 scalar validation and punctuation normalization.
2. Add per-language tokenizers, sentence segmentation and stronger language confidence calibration.
3. Add curated grammar and dialogue corpora.
4. Connect validated patterns to the multilingual tokenizer and neural trainer.
5. Integrate GLPS language profiles with the Neural Chat context manager and pass the selected response language to GAIL SentenceEngine.
