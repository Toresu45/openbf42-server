// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <vector>
#include <stdexcept>
#include <sstream>
#include <locale>
#include <map>
namespace bf {
// Original bool extractor0x802b50 writes its destination only for numeric
// 0/1. Console wrappers retain one static argument per registered command,
// ignore stream failbit, and still invoke the setter with that retained byte.
class OriginalConsoleBoolArgument {
    bool value_=false;
public:
    bool extract(const std::string& text){
        std::istringstream input(text);input.imbue(std::locale::classic());
        int value=2;
        if(!(input>>value))throw std::runtime_error("Unestablished original bool numeric extraction: "+text);
        if(value==0||value==1)value_=value!=0;
        return value_;
    }
};
// The Metrowerks extractor 8012ac replaces its static string only after
// extracting a token. A quoted empty argument reuses this command's own word.
inline const std::string& originalRetainedConsoleWord(std::map<std::string,std::string>& retained,
                                          const std::string& name,const std::string& argument){
    auto& slot=retained[name];
    std::istringstream input(argument);std::string word;
    if(input>>word)slot=std::move(word);
    return slot;
}
std::vector<std::string> originalConsoleArguments(const std::string& text);
// Verified original error-result 2: callers report the statement and continue
// without mutating its target. This is distinct from unimplemented behavior.
struct OriginalConsoleRejectedCommand:std::runtime_error{using std::runtime_error::runtime_error;};
inline void originalConsoleArgumentCount(size_t actual,size_t minimum,size_t maximum){
    if(actual<minimum)throw OriginalConsoleRejectedCommand("Too few arguments, the min no of arguments is "+std::to_string(minimum)+"!");
    if(actual>maximum)throw OriginalConsoleRejectedCommand("Too many arguments, the max no of arguments is "+std::to_string(maximum)+"!");
}
}
