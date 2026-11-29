#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gravity::ai {

enum class Language : std::uint8_t {
    Unknown, Malay, Indonesian, English, Spanish, French, German,
    Portuguese, Vietnamese, Thai, Chinese, Japanese, Korean, Arabic,
    Hindi, Russian
};

enum class SentencePattern : std::uint8_t {
    Unknown, Greeting, Question, Statement, Exclamation
};

struct LanguageDetection {
    Language language{Language::Unknown};
    float confidence{};
    bool script_detected{};
};

struct PatternObservation {
    Language language{Language::Unknown};
    SentencePattern pattern{SentencePattern::Unknown};
    std::size_t token_count{};
};

class LanguagePatternSystem {
public:
    LanguageDetection detect(std::string_view text) const;
    PatternObservation observe(std::string_view text) const;
    std::size_t count(Language language, SentencePattern pattern) const noexcept;
    static std::string_view language_name(Language language) noexcept;
    static std::string_view language_code(Language language) noexcept;
    static std::string_view pattern_name(SentencePattern pattern) noexcept;

private:
    struct Counter {
        Language language;
        SentencePattern pattern;
        std::size_t observations;
    };
    mutable std::vector<Counter> counters_;
};

} // namespace gravity::ai
