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
  skip();
  if(take('+'))return factor();
  if(take('-')){auto v=factor();if(v==INT64_MIN)throw "integer overflow";return -v;}
  if(take('(')){auto v=expression();if(!take(')'))throw "missing closing parenthesis";return v;}
  skip();
  if(pos_>=s_.size()||!std::isdigit(static_cast<unsigned char>(s_[pos_])))throw "expected number";
  std::int64_t v=0;
  while(pos_<s_.size()&&std::isdigit(static_cast<unsigned char>(s_[pos_]))){
   int digit=s_[pos_++]-'0';
   if(v>(INT64_MAX-digit)/10)throw "integer overflow";
   v=v*10+digit;
  }
  return v;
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
 const bool envelope=has(source,"@start")&&has(source,"@ai")&&has(source,"mode native;")&&
  has(source,"precision int8;")&&has(source,"code_end;");
 const bool sentence=has(source,"answer + sentence")&&has(source,"sentence by_ai();");
 if(!envelope){if(error)*error="GAIL requires @start, @ai, native mode, int8 precision and code_end;";return false;}
 if(!sentence){if(error)*error="GAIL requires answer + sentence { sentence by_ai(); }";return false;}
 add_=has(source,"quest : have +")&&has(source,"mechanism : plus number with number");
 subtract_=has(source,"quest : have -")&&has(source,"mechanism : subtract number from number");
 multiply_=has(source,"quest : have *")&&has(source,"mechanism : multiply number with number");
 divide_=has(source,"quest : have ÷")&&has(source,"mechanism : divide number by number");
 if(!(add_||subtract_||multiply_||divide_)){if(error)*error="GAIL declares no supported arithmetic mechanisms";return false;}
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
