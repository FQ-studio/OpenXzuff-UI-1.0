#include "gravity/ai/language_pattern.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>
#include <vector>

namespace gravity::ai {
namespace {
std::vector<std::uint32_t> decode_utf8(std::string_view input) {
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i < input.size();) {
        const auto c = static_cast<unsigned char>(input[i]);
        if (c < 0x80) { out.push_back(c); ++i; continue; }
        std::size_t n = 0;
        std::uint32_t cp = 0;
        if ((c & 0xE0U) == 0xC0U) { n = 2; cp = c & 0x1FU; }
        else if ((c & 0xF0U) == 0xE0U) { n = 3; cp = c & 0x0FU; }
        else if ((c & 0xF8U) == 0xF0U) { n = 4; cp = c & 0x07U; }
        else { out.push_back(0xFFFDU); ++i; continue; }
        if (i + n > input.size()) { out.push_back(0xFFFDU); break; }
        bool valid = true;
        for (std::size_t j = 1; j < n; ++j) {
            const auto d = static_cast<unsigned char>(input[i + j]);
            if ((d & 0xC0U) != 0x80U) { valid = false; break; }
            cp = (cp << 6U) | (d & 0x3FU);
        }
        if (!valid) { out.push_back(0xFFFDU); ++i; continue; }
        const std::uint32_t minimum = n == 2 ? 0x80U : (n == 3 ? 0x800U : 0x10000U);
        const bool surrogate = cp >= 0xD800U && cp <= 0xDFFFU;
        if (cp < minimum || cp > 0x10FFFFU || surrogate) {
            out.push_back(0xFFFDU);
            i += n;
            continue;
        }
        out.push_back(cp);
        i += n;
    }
    return out;
}

std::string ascii_lower(std::string_view input) {
    std::string result(input);
    std::transform(result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}

std::string normalize_words(std::string_view input) {
    auto result = ascii_lower(input);
    for (char& c : result) {
        if (std::ispunct(static_cast<unsigned char>(c))) c = ' ';
    }
    return result;
}

bool contains_any(std::string_view text, std::initializer_list<std::string_view> words) {
    for (const auto word : words) if (text.find(word) != std::string_view::npos) return true;
    return false;
}

std::size_t count_words(std::string_view text) {
    bool inside = false;
    std::size_t count = 0;
    for (const unsigned char c : text) {
        const bool separator = std::isspace(c) != 0 || c == ',' || c == '.' ||
            c == '!' || c == '?' || c == ';' || c == ':' || c == '(' || c == ')';
        if (!separator && !inside) ++count;
        inside = !separator;
    }
    return count;
}

bool has_script(const std::vector<std::uint32_t>& cps, std::uint32_t first, std::uint32_t last) {
    return std::any_of(cps.begin(), cps.end(),
        [=](std::uint32_t cp) { return cp >= first && cp <= last; });
}
} // namespace

LanguageDetection LanguagePatternSystem::detect(std::string_view text) const {
    if (text.empty()) return {};
    const auto cps = decode_utf8(text);
    if (has_script(cps, 0x0E00U, 0x0E7FU)) return {Language::Thai, 0.99F, true};
    // Japanese often mixes Han ideographs with Hiragana/Katakana. Check kana
    // before the shared Han block or ordinary Japanese sentences look Chinese.
    if (has_script(cps, 0x3040U, 0x30FFU)) return {Language::Japanese, 0.99F, true};
    if (has_script(cps, 0x4E00U, 0x9FFFU)) return {Language::Chinese, 0.95F, true};
    if (has_script(cps, 0xAC00U, 0xD7AFU)) return {Language::Korean, 0.99F, true};
    if (has_script(cps, 0x0600U, 0x06FFU)) return {Language::Arabic, 0.99F, true};
    if (has_script(cps, 0x0900U, 0x097FU)) return {Language::Hindi, 0.99F, true};
    if (has_script(cps, 0x0400U, 0x04FFU)) return {Language::Russian, 0.99F, true};

    const auto lower = normalize_words(text);
    struct Lexicon { Language language; std::array<std::string_view, 7> words; };
    static constexpr std::array<Lexicon, 8> lexicons{{
        {Language::Malay, {" saya ", " tidak ", " yang ", " untuk ", " dengan ", " apa ", " hai "}},
        {Language::Indonesian, {" aku ", " nggak ", " banget ", " karena ", " kamu ", " bagaimana ", " halo "}},
        {Language::English, {" the ", " and ", " is ", " are ", " what ", " please "}},
        {Language::Spanish, {" que ", " hola ", " gracias ", " como ", " para ", " estoy "}},
        {Language::French, {" bonjour ", " merci ", " avec ", " suis ", " vous ", " pourquoi "}},
        {Language::German, {" und ", " ich ", " nicht ", " bitte ", " danke ", " ist "}},
        {Language::Portuguese, {" olá ", " obrigado ", " você ", " não ", " para ", " estou "}},
        {Language::Vietnamese, {" xin ", " chào ", " không ", " cảm ", " ơn ", " tôi "}}
    }};
    std::string padded = " " + lower + " ";
    Language best = Language::Unknown;
    std::size_t best_score = 0;
    std::size_t second_score = 0;
    for (const auto& entry : lexicons) {
        std::size_t score = 0;
        for (const auto word : entry.words) if (!word.empty() && padded.find(word) != std::string::npos) ++score;
        if (score > best_score) { second_score = best_score; best_score = score; best = entry.language; }
        else if (score > second_score) second_score = score;
    }
    if (best_score == 0) return {};
    const float confidence = static_cast<float>(best_score) /
        static_cast<float>(best_score + second_score + 1U);
    return {best, confidence, false};
}

PatternObservation LanguagePatternSystem::observe(std::string_view text) const {
    const auto detection = detect(text);
    const auto lower = normalize_words(text);
    SentencePattern pattern = SentencePattern::Statement;
    if (contains_any(" " + lower + " ", {" hello ", " hi ", " hai ", " halo ",
        " bonjour ", " hola ", " xin chào "})) {
        pattern = SentencePattern::Greeting;
    } else if (text.find('?') != std::string_view::npos ||
        contains_any(" " + lower + " ", {" what ", " how ", " why ", " when ", " where ",
            " siapa ", " apa ", " bila ", " kenapa ", " bagaimana ", " pourquoi "})) {
        pattern = SentencePattern::Question;
    } else if (text.find('!') != std::string_view::npos) {
        pattern = SentencePattern::Exclamation;
    }
    const PatternObservation result{detection.language, pattern, count_words(text)};
    auto it = std::find_if(counters_.begin(), counters_.end(), [&](const Counter& item) {
        return item.language == result.language && item.pattern == result.pattern;
    });
    if (it == counters_.end()) counters_.push_back({result.language, result.pattern, 1U});
    else ++it->observations;
    return result;
}

std::size_t LanguagePatternSystem::count(Language language, SentencePattern pattern) const noexcept {
    const auto it = std::find_if(counters_.begin(), counters_.end(), [&](const Counter& item) {
        return item.language == language && item.pattern == pattern;
    });
    return it == counters_.end() ? 0U : it->observations;
}

std::string_view LanguagePatternSystem::language_name(Language language) noexcept {
    switch (language) {
        case Language::Malay: return "Malay";
        case Language::Indonesian: return "Indonesian";
        case Language::English: return "English";
        case Language::Spanish: return "Spanish";
        case Language::French: return "French";
        case Language::German: return "German";
        case Language::Portuguese: return "Portuguese";
        case Language::Vietnamese: return "Vietnamese";
        case Language::Thai: return "Thai";
        case Language::Chinese: return "Chinese";
        case Language::Japanese: return "Japanese";
        case Language::Korean: return "Korean";
        case Language::Arabic: return "Arabic";
        case Language::Hindi: return "Hindi";
        case Language::Russian: return "Russian";
        default: return "Unknown";
    }
}
std::string_view LanguagePatternSystem::language_code(Language language) noexcept {
    switch (language) {
        case Language::Malay: return "ms";
        case Language::Indonesian: return "id";
        case Language::English: return "en";
        case Language::Spanish: return "es";
        case Language::French: return "fr";
        case Language::German: return "de";
        case Language::Portuguese: return "pt";
        case Language::Vietnamese: return "vi";
        case Language::Thai: return "th";
        case Language::Chinese: return "zh";
        case Language::Japanese: return "ja";
        case Language::Korean: return "ko";
        case Language::Arabic: return "ar";
        case Language::Hindi: return "hi";
        case Language::Russian: return "ru";
        default: return "und";
    }
}
LanguageProfile LanguagePatternSystem::profile(Language language) const noexcept {
    return {language, language_code(language), language_name(language), language == Language::Arabic};
}

std::string_view LanguagePatternSystem::pattern_name(SentencePattern pattern) noexcept {
    switch (pattern) {
        case SentencePattern::Greeting: return "greeting";
        case SentencePattern::Question: return "question";
        case SentencePattern::Statement: return "statement";
        case SentencePattern::Exclamation: return "exclamation";
        default: return "unknown";
    }
}
} // namespace gravity::ai
