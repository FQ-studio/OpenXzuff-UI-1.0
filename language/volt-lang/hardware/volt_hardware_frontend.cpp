#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace {
struct Token { std::string text; std::size_t line; };
struct Component { std::string name; std::string type; };
struct Chip { std::string name; std::vector<std::string> uses; };
struct Design { std::vector<Component> components; std::vector<Chip> chips; };

bool lex(const std::string& src, std::vector<Token>& out, std::string& error) {
    std::size_t i=0, line=1;
    while(i<src.size()) {
        const char c=src[i];
        if(c=='\n') { ++line; ++i; continue; }
        if(std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }
        if(c=='/' && i+1<src.size() && src[i+1]=='/') {
            while(i<src.size() && src[i]!='\n') ++i;
            continue;
        }
        if(std::isalpha(static_cast<unsigned char>(c)) || c=='_') {
            const auto start=i++;
            while(i<src.size() && (std::isalnum(static_cast<unsigned char>(src[i])) || src[i]=='_' || src[i]=='.')) ++i;
            out.push_back({src.substr(start,i-start),line});
            continue;
        }
        if(std::isdigit(static_cast<unsigned char>(c))) {
            const auto start=i++;
            while(i<src.size() && (std::isalnum(static_cast<unsigned char>(src[i])) || src[i]=='_')) ++i;
            out.push_back({src.substr(start,i-start),line});
            continue;
        }
        if(c=='{' || c=='}' || c==':' || c==';' || c==',' || c=='=' || c=='-') {
            out.push_back({std::string(1,c),line}); ++i; continue;
        }
        error="VHW101: unexpected character at line "+std::to_string(line);
        return false;
    }
    return true;
}

bool parse(const std::vector<Token>& t, Design& d, std::string& error) {
    std::size_t i=0;
    while(i<t.size()) {
        if(t[i].text=="import") {
            if(i+1>=t.size() || t[i+1].text!="volt_hardware") {
                error="VHW102: expected import volt_hardware"; return false;
            }
            i+=2; if(i<t.size() && t[i].text==";") ++i; continue;
        }
        if(t[i].text=="include") {
            if(i+1>=t.size() || t[i+1].text!="{") {
                error="VHW103: expected include { file.vl ... }"; return false;
            }
            i+=2;
            while(i<t.size() && t[i].text!="}") ++i;
            if(i==t.size()) { error="VHW104: unterminated include block"; return false; }
            ++i; continue;
        }
        const bool component=t[i].text=="make";
        const bool chip=t[i].text=="chip";
        if(!component && !chip) {
            error="VHW105: expected make or chip at line "+std::to_string(t[i].line); return false;
        }
        if(i+2>=t.size() || t[i+2].text!="{") {
            error="VHW106: expected declaration name and body"; return false;
        }
        const std::string name=t[i+1].text;
        if(name.empty() || !(std::isalpha(static_cast<unsigned char>(name[0])) || name[0]=='_')) {
            error="VHW107: invalid declaration identifier"; return false;
        }
        i+=3;
        int depth=1;
        std::vector<Token> body;
        for(;i<t.size() && depth>0;++i) {
            if(t[i].text=="{") ++depth;
            else if(t[i].text=="}") --depth;
            if(depth>0) body.push_back(t[i]);
        }
        if(depth!=0) { error="VHW108: unterminated declaration "+name; return false; }
        if(component) {
            Component c{name,{}};
            std::size_t type_count=0;
            for(std::size_t p=0;p<body.size();++p) {
                if(body[p].text=="type") {
                    if(p+2>=body.size() || body[p+1].text!=":") {
                        error="VHW116: malformed type field in component "+name; return false;
                    }
                    if(++type_count>1) {
                        error="VHW117: duplicate type field in component "+name; return false;
                    }
                    c.type=body[p+2].text;
                    p+=2;
                }
            }
            if(c.type.empty()) { error="VHW109: component "+name+" is missing type"; return false; }
            d.components.push_back(c);
        } else {
            Chip ch{name,{}};
            for(std::size_t p=0;p<body.size();++p) {
                if(body[p].text=="use") {
                    if(p+1>=body.size() || body[p+1].text=="}" ||
                       body[p+1].text==";" || body[p+1].text==",") {
                        error="VHW118: use requires a component name in chip "+name; return false;
                    }
                    ch.uses.push_back(body[p+1].text);
                    ++p;
                }
            }
            d.chips.push_back(ch);
        }
    }
    return true;
}

bool validate(const Design& d, std::string& error) {
    std::unordered_set<std::string> names;
    for(const auto& c:d.components)
        if(!names.insert(c.name).second) { error="VHW110: duplicate declaration "+c.name; return false; }
    for(const auto& ch:d.chips)
        if(!names.insert(ch.name).second) { error="VHW110: duplicate declaration "+ch.name; return false; }
    for(const auto& ch:d.chips) {
        std::unordered_set<std::string> used;
        for(const auto& name:ch.uses) {
            if(!used.insert(name).second) { error="VHW111: duplicate use "+name+" in chip "+ch.name; return false; }
            bool found=false;
            for(const auto& c:d.components) if(c.name==name) found=true;
            if(!found) { error="VHW112: unresolved use "+name+" in chip "+ch.name; return false; }
        }
    }
    return true;
}

std::string sv_identifier(const std::string& name) {
    for(char c:name) if(!(std::isalnum(static_cast<unsigned char>(c)) || c=='_')) return {};
    return name;
}
bool emit_sv(const Design& d, std::ostream& out, std::string& error) {
    out << "// Generated by volt.hardware. Component behavior is intentionally black-box.\n";
    out << "`default_nettype none\n";
    for(const auto& c:d.components) {
        const auto id=sv_identifier(c.name);
        if(id.empty()) { error="VHW113: declaration cannot be represented as a SystemVerilog identifier"; return false; }
        out << "(* blackbox *) module " << id << "(); endmodule\n";
    }
    for(const auto& ch:d.chips) {
        const auto id=sv_identifier(ch.name);
        if(id.empty()) { error="VHW113: chip cannot be represented as a SystemVerilog identifier"; return false; }
        out << "module " << id << "();\n";
        for(const auto& name:ch.uses)
            out << "  " << sv_identifier(name) << " u_" << sv_identifier(name) << "();\n";
        out << "endmodule\n";
    }
    out << "`default_nettype wire\n";
    return true;
}
}

int main(int argc, char** argv) {
    if(argc<2 || argc>4) {
        std::cerr << "usage: volt-hardware-check source.vl [--emit-sv output.sv]\n";
        return 2;
    }
    std::ifstream in(argv[1]);
    if(!in) { std::cerr << "VHW100: cannot open input file\n"; return 2; }
    std::ostringstream buffer; buffer << in.rdbuf();
    std::vector<Token> tokens; Design design; std::string error;
    if(!lex(buffer.str(),tokens,error) || !parse(tokens,design,error) || !validate(design,error)) {
        std::cerr << error << '\n'; return 1;
    }
    if(argc==4) {
        if(std::string(argv[2])!="--emit-sv") {
            std::cerr << "VHW114: expected --emit-sv\n"; return 2;
        }
        std::ofstream out(argv[3]);
        if(!out) { std::cerr << "VHW115: cannot open output file\n"; return 2; }
        if(!emit_sv(design,out,error)) { std::cerr << error << '\n'; return 1; }
    }
    std::cout << "VHW000: hardware source parsed and validated\n";
    return 0;
}
