#include "gravity/ai/gail.hpp"
#include <array>
#include <cassert>
#include <iostream>
#include <limits>
#include <string>

int main(){
 using namespace gravity::ai;
 ArithmeticEngine engine;
 assert(engine.evaluate("1 + 1").ok && engine.evaluate("1 + 1").value==2);
 assert(engine.evaluate("9 - 14").ok && engine.evaluate("9 - 14").value==-5);
 assert(engine.evaluate("6 * 7").ok && engine.evaluate("6 * 7").value==42);
 assert(engine.evaluate("84 / 7").ok && engine.evaluate("84 / 7").value==12);
 assert(engine.evaluate("84 ÷ 7").ok && engine.evaluate("84 ÷ 7").value==12);
 assert(engine.evaluate("(2 + 3) * 4").ok && engine.evaluate("(2 + 3) * 4").value==20);
 assert(!engine.evaluate("1 / 0").ok);
 assert(!engine.evaluate("9223372036854775807 + 1").ok);
 assert(engine.evaluate("-9223372036854775808").ok &&
        engine.evaluate("-9223372036854775808").value==std::numeric_limits<std::int64_t>::min());
 assert(engine.evaluate("(-9223372036854775808)").ok &&
        engine.evaluate("(-9223372036854775808)").value==std::numeric_limits<std::int64_t>::min());
 assert(!engine.evaluate("9223372036854775808").ok);
 assert(!engine.evaluate("-9223372036854775809").ok);
 assert(!engine.evaluate("-9223372036854775808 / -1").ok);
 assert(!engine.evaluate("-9223372036854775808 - 1").ok);

 GailRuntime runtime;
 std::string error;
 const char* program=R"GAIL(@start { mode native; precision int8; }
@ai {
quest : have *
mechanism : multiply number with number
quest : have +
mechanism : plus number with number
quest : have -
mechanism : subtract number from number
quest : have ÷
mechanism : divide number by number
answer + sentence { sentence by_ai(); }
}
code_end;)GAIL";
 assert(runtime.load(program,&error));
 const auto result=runtime.ask("1 + 1");
 assert(result.ok&&result.answer==2);
 assert(result.sentence=="Hasil pengiraan bagi 1 + 1 ialah 2.");
 assert(runtime.ask("6 * 7").answer==42);
 assert(runtime.ask("20 ÷ 5").answer==4);
 assert(!runtime.ask("2 / 0").ok);

 const auto english=runtime.ask("1 + 1",Language::English);
 assert(english.ok&&english.sentence=="The result of 1 + 1 is 2.");
 const auto japanese=runtime.ask("1 + 1",Language::Japanese);
 assert(japanese.ok&&japanese.sentence=="1 + 1 の計算結果は 2 です。");

 const std::array<Language,15> languages{{
  Language::Malay,Language::Indonesian,Language::English,Language::Spanish,
  Language::French,Language::German,Language::Portuguese,Language::Vietnamese,
  Language::Thai,Language::Chinese,Language::Japanese,Language::Korean,
  Language::Arabic,Language::Hindi,Language::Russian
 }};
 SentenceEngine sentences;
 for(const auto language:languages){
  const auto text=sentences.compose("6 * 7",42,language);
  assert(!text.empty());
  assert(text.find("42")!=std::string::npos);
 }

 GailRuntime addOnly;
 assert(addOnly.load("@start { mode native; precision int8; } @ai { quest : have + mechanism : plus number with number answer + sentence { sentence by_ai(); } } code_end;",&error));
 assert(addOnly.ask("2 + -3").ok && addOnly.ask("2 + -3").answer==-1);
 assert(addOnly.ask("-2 + 3").ok && addOnly.ask("-2 + 3").answer==1);
 assert(!addOnly.ask("2 - 3").ok);
 assert(!addOnly.ask("2 * 3").ok);
 assert(!GailRuntime{}.load("@start {}",&error));
 std::cout<<"GAIL arithmetic + multilingual sentence tests passed\n";
}
