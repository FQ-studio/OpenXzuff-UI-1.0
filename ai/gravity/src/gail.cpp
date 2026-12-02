#include "gravity/ai/gail.hpp"
#include <cctype>
#include <limits>
#include <string>

namespace gravity::ai {
namespace {
class Parser {
public:
 explicit Parser(std::string_view s):s_(s){}
 ArithmeticResult run(){
  try {
   skip();
   auto v=expression();
   skip();
   if(pos_!=s_.size())return {false,0,"unexpected character"};
   return {true,v,{}};
  } catch(const char* e) { return {false,0,e}; }
 }
private:
 static std::int64_t add(std::int64_t a,std::int64_t b){
  if((b>0&&a>INT64_MAX-b)||(b<0&&a<INT64_MIN-b))throw "integer overflow";
  return a+b;
 }
 static std::int64_t sub(std::int64_t a,std::int64_t b){
  if((b<0&&a>INT64_MAX+b)||(b>0&&a<INT64_MIN+b))throw "integer overflow";
  return a-b;
 }
 static std::int64_t mul(std::int64_t a,std::int64_t b){
  if(a==0||b==0)return 0;
  if((a==-1&&b==INT64_MIN)||(b==-1&&a==INT64_MIN))throw "integer overflow";
  if(a>0?(b>0?a>INT64_MAX/b:b<INT64_MIN/a):(b>0?a<INT64_MIN/b:a<INT64_MAX/b))
   throw "integer overflow";
  return a*b;
 }
 void skip(){while(pos_<s_.size()&&std::isspace(static_cast<unsigned char>(s_[pos_])))++pos_;}
 bool take(char c){skip();if(pos_<s_.size()&&s_[pos_]==c){++pos_;return true;}return false;}
 bool takeDivide(){
  skip();
  if(pos_<s_.size()&&s_[pos_]=='/'){++pos_;return true;}
  if(s_.substr(pos_,2)=="\xC3\xB7"){pos_+=2;return true;}
  return false;
 }
 std::int64_t expression(){
  auto v=term();
  for(;;){if(take('+'))v=add(v,term());else if(take('-'))v=sub(v,term());else return v;}
 }
 std::int64_t term(){
  auto v=factor();
  for(;;){
   if(take('*'))v=mul(v,factor());
   else if(takeDivide()){
    auto d=factor();
    if(d==0)throw "division by zero";
    if(v==INT64_MIN&&d==-1)throw "integer overflow";
    v/=d;
   } else return v;
  }
 }
 std::int64_t factor(){
  // Parse unary signs before the primary so the full signed 64-bit domain,
  // including INT64_MIN, is representable without overflowing a positive
  // intermediate magnitude.
  bool negative=false;
  for(;;){
   skip();
   if(pos_<s_.size()&&s_[pos_]=='+'){++pos_;continue;}
   if(pos_<s_.size()&&s_[pos_]=='-'){negative=!negative;++pos_;continue;}
   break;
  }
  if(take('(')){
   auto v=expression();
   if(!take(')'))throw "missing closing parenthesis";
   if(negative){
    if(v==INT64_MIN)throw "integer overflow";
    return -v;
   }
   return v;
  }
  skip();
  if(pos_>=s_.size()||!std::isdigit(static_cast<unsigned char>(s_[pos_])))throw "expected number";
  const std::uint64_t limit=negative
      ? (static_cast<std::uint64_t>(INT64_MAX)+1U)
      : static_cast<std::uint64_t>(INT64_MAX);
  std::uint64_t magnitude=0;
  while(pos_<s_.size()&&std::isdigit(static_cast<unsigned char>(s_[pos_]))){
   const auto digit=static_cast<std::uint64_t>(s_[pos_++]-'0');
   if(magnitude>(limit-digit)/10U)throw "integer overflow";
   magnitude=magnitude*10U+digit;
  }
  if(negative&&magnitude==static_cast<std::uint64_t>(INT64_MAX)+1U)return INT64_MIN;
  const auto value=static_cast<std::int64_t>(magnitude);
  return negative?-value:value;
 }
 std::string_view s_;
 std::size_t pos_{};
};

std::string trim(std::string_view s){
 std::size_t a=0,b=s.size();
 while(a<b&&std::isspace(static_cast<unsigned char>(s[a])))++a;
 while(b>a&&std::isspace(static_cast<unsigned char>(s[b-1])))--b;
 return std::string(s.substr(a,b-a));
}
bool has(std::string_view source,std::string_view token){return source.find(token)!=std::string_view::npos;}

// Distinguish binary operators from unary signs so a declared addition
// mechanism can still accept negative operands such as "2 + -3".
bool has_binary_operator(std::string_view expression,char wanted){
 bool expects_operand=true;
 for(std::size_t i=0;i<expression.size();){
  const unsigned char c=static_cast<unsigned char>(expression[i]);
  if(std::isspace(c)){++i;continue;}
  if(std::isdigit(c)){
   while(i<expression.size()&&std::isdigit(static_cast<unsigned char>(expression[i])))++i;
   expects_operand=false;
   continue;
  }
  if(c=='('){++i;expects_operand=true;continue;}
  if(c==')'){++i;expects_operand=false;continue;}
  if(c=='+'||c=='-'){
   if(!expects_operand&&static_cast<char>(c)==wanted)return true;
   ++i;
   expects_operand=true;
   continue;
  }
  if(c=='*'||c=='/'){
   if(!expects_operand&&static_cast<char>(c)==wanted)return true;
   ++i;
   expects_operand=true;
   continue;
  }
  if(i+1<expression.size()&&expression.substr(i,2)=="\xC3\xB7"){
   if(!expects_operand&&wanted=='/')return true;
   i+=2;
   expects_operand=true;
   continue;
  }
  ++i;
  expects_operand=true;
 }
 return false;
}
}

ArithmeticResult ArithmeticEngine::evaluate(std::string_view e)const{return Parser(e).run();}

std::string SentenceEngine::compose(std::string_view question,std::int64_t answer,Language language)const{
 const auto expression=trim(question);
 const auto value=std::to_string(answer);
 if(language==Language::Unknown){
  LanguagePatternSystem detector;
  language=detector.detect(question).language;
 }
 switch(language){
  case Language::Indonesian:return "Hasil perhitungan "+expression+" adalah "+value+".";
  case Language::English:return "The result of "+expression+" is "+value+".";
  case Language::Spanish:return "El resultado de "+expression+" es "+value+".";
  case Language::French:return "Le résultat de "+expression+" est "+value+".";
  case Language::German:return "Das Ergebnis von "+expression+" ist "+value+".";
  case Language::Portuguese:return "O resultado de "+expression+" é "+value+".";
  case Language::Vietnamese:return "Kết quả của "+expression+" là "+value+".";
  case Language::Thai:return "ผลลัพธ์ของ "+expression+" คือ "+value+"。";
  case Language::Chinese:return "计算结果 "+expression+" = "+value+"。";
  case Language::Japanese:return expression+" の計算結果は "+value+" です。";
  case Language::Korean:return expression+"의 계산 결과는 "+value+"입니다.";
  case Language::Arabic:return "نتيجة حساب "+expression+" هي "+value+".";
  case Language::Hindi:return expression+" का परिणाम "+value+" है।";
  case Language::Russian:return "Результат вычисления "+expression+" равен "+value+".";
  case Language::Unknown:
  case Language::Malay:
  default:return "Hasil pengiraan bagi "+expression+" ialah "+value+".";
 }
}

bool GailRuntime::load(std::string_view source,std::string* error){
 loaded_=false;
 add_=subtract_=multiply_=divide_=false;

 // Strip line comments before parsing so declarations hidden in comments
 // cannot accidentally enable an operation.
 std::string clean;
 clean.reserve(source.size());
 for(std::size_t i=0;i<source.size();){
  if(i+1<source.size()&&source[i]=='/'&&source[i+1]=='/'){
   while(i<source.size()&&source[i]!='\n')++i;
   continue;
  }
  clean.push_back(source[i++]);
 }
 const auto section=[&](std::string_view name)->std::string{
  const auto marker=clean.find(name);
  if(marker==std::string::npos)return {};
  const auto open=clean.find('{',marker+name.size());
  if(open==std::string::npos)return {};
  std::size_t depth=1;
  for(std::size_t i=open+1;i<clean.size();++i){
   if(clean[i]=='{')++depth;
   else if(clean[i]=='}'&&--depth==0)return clean.substr(open+1,i-open-1);
  }
  return {};
 };
 const auto start=section("@start");
 const auto ai=section("@ai");
 if(start.empty()||ai.empty()){
  if(error)*error="GAIL requires balanced @start { ... } and @ai { ... } blocks";
  return false;
 }
 if(!has(start,"mode native;")||!has(start,"precision int8;")){
  if(error)*error="@start must declare mode native; and precision int8;";
  return false;
 }
 if(!has(clean,"code_end;")&&!has(clean,"end_code();")){
  if(error)*error="GAIL program requires code_end; or end_code();";
  return false;
 }

 // A mechanism is enabled only by a quest declaration followed by its
 // matching mechanism declaration inside the same @ai block.
 const auto declared=[&](std::string_view quest,std::string_view mechanism){
  const auto q=ai.find(quest);
  if(q==std::string::npos)return false;
  const auto m=ai.find("mechanism :",q+quest.size());
  if(m==std::string::npos)return false;
  const auto next=ai.find("quest :",q+quest.size());
  if(next!=std::string::npos&&m>next)return false;
  const auto line_end=ai.find('\n',m);
  const auto declaration=ai.substr(m,line_end==std::string::npos?std::string::npos:line_end-m);
  return declaration.find(mechanism)!=std::string::npos;
 };
 add_=declared("quest : have +","plus number with number");
 subtract_=declared("quest : have -","subtract number from number");
 multiply_=declared("quest : have *","multiply number with number");
 divide_=declared("quest : have ÷","divide number by number");
 if(!(add_||subtract_||multiply_||divide_)){
  if(error)*error="no supported arithmetic quest/mechanism pairs found in @ai";
  return false;
 }
 const auto sentence=ai.find("answer + sentence");
 if(sentence==std::string::npos||
    ai.find("sentence by_ai();",sentence)==std::string::npos){
  if(error)*error="@ai requires answer + sentence { sentence by_ai(); }";
  return false;
 }
 loaded_=true;
 if(error)error->clear();
 return true;
}

GailResult GailRuntime::ask(std::string_view question,Language response_language)const{
 if(!loaded_)return {false,0,{},"GAIL program is not loaded"};
 if((has_binary_operator(question,'+')&&!add_)||
    (has_binary_operator(question,'-')&&!subtract_)||
    (has_binary_operator(question,'*')&&!multiply_)||
    (has_binary_operator(question,'/')&&!divide_))
  return {false,0,{},"the requested operation is not declared in this GAIL program"};
 auto r=arithmetic_.evaluate(question);
 if(!r.ok)return {false,0,{},r.error};
 return {true,r.value,sentence_.compose(question,r.value,response_language),{}};
}
} // namespace gravity::ai
