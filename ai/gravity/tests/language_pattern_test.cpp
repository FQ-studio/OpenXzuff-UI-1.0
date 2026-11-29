#include "gravity/ai/language_pattern.hpp"
#include <cassert>
#include <iostream>

int main() {
    using namespace gravity::ai;
    LanguagePatternSystem patterns;

    const auto malay = patterns.detect("Saya sedang membina sistem operasi.");
    assert(malay.language == Language::Malay);
    assert(!malay.script_detected);

    const auto indonesian = patterns.detect("Aku nggak tahu bagaimana caranya.");
    assert(indonesian.language == Language::Indonesian);

    const auto english = patterns.detect("What is the purpose of this system?");
    assert(english.language == Language::English);

    assert(patterns.detect("สวัสดี").language == Language::Thai);
    assert(patterns.detect("こんにちは").language == Language::Japanese);
    assert(patterns.detect("今日は元気です").language == Language::Japanese);
    assert(patterns.detect("안녕하세요").language == Language::Korean);
    assert(patterns.detect("你好").language == Language::Chinese);
    assert(patterns.detect("مرحبا").language == Language::Arabic);
    assert(patterns.detect("नमस्ते").language == Language::Hindi);
    assert(patterns.detect("Привет").language == Language::Russian);
    assert(patterns.detect("xyz qwerty").language == Language::Unknown);

    // Invalid UTF-8 scalar encodings must not be accepted as script evidence.
    assert(patterns.detect("\xE0\x98\x80").language == Language::Unknown); // overlong U+0600
    assert(patterns.detect("\xED\xA0\x80").language == Language::Unknown); // UTF-16 surrogate
    assert(patterns.detect("\xF4\x90\x80\x80").language == Language::Unknown); // > U+10FFFF

    const auto question = patterns.observe("Apa fungsi kernel?");
    assert(question.pattern == SentencePattern::Question);
    assert(question.language == Language::Malay);
    assert(question.token_count == 3U);
    const auto greeting = patterns.observe("Hai, apa khabar?");
    assert(greeting.pattern == SentencePattern::Greeting);
    assert(greeting.language == Language::Malay);
    assert(patterns.count(Language::Malay, SentencePattern::Question) == 1U);
    assert(patterns.count(Language::Malay, SentencePattern::Greeting) == 1U);

    const auto malay_profile = patterns.profile(Language::Malay);
    assert(malay_profile.code == "ms");
    assert(malay_profile.name == "Malay");
    assert(!malay_profile.right_to_left);
    const auto arabic_profile = patterns.profile(Language::Arabic);
    assert(arabic_profile.right_to_left);

    std::cout << "Gravity multilingual language-pattern tests passed\n";
}
