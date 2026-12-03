#pragma once
#include "gravity/ai/language_pattern.hpp"
#include <cstdint>
#include <string>
#include <string_view>
namespace gravity::ai {
enum class ArithmeticOperation { Add, Subtract, Multiply, Divide };
struct ArithmeticResult { bool ok{}; std::int64_t value{}; std::string error; };
class ArithmeticEngine {
public:
 ArithmeticResult evaluate(std::string_view expression) const;
};
class SentenceEngine {
public:
 std::string compose(std::string_view question, std::int64_t answer,
                     Language language = Language::Unknown) const;
};
struct GailResult { bool ok{}; std::int64_t answer{}; std::string sentence; std::string error; };
class GailRuntime {
public:
 // Loads the currently supported GAIL arithmetic declaration subset.
 bool load(std::string_view source, std::string* error = nullptr);
 // The chat/language layer may pass its detected response language. Unknown
 // falls back to GLPS detection and then Malay for arithmetic-only expressions.
 GailResult ask(std::string_view question, Language response_language = Language::Unknown) const;
 bool ready() const noexcept { return loaded_; }
private:
 bool loaded_{false};
 bool add_{false}, subtract_{false}, multiply_{false}, divide_{false};
 ArithmeticEngine arithmetic_;
 SentenceEngine sentence_;
};
} // namespace gravity::ai
