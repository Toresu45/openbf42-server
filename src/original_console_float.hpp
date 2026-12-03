// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <istream>
#include <string>
#include <locale.h>
#include <stdexcept>
#ifdef __APPLE__
#include <xlocale.h>
#endif
namespace bf {
// Mac num_get<float>8026d0 calls the wider getter802950, then lfd/frsp/stfs.
// Direct libc++ float extraction instead rejects valid subnormals on ERANGE.
// Callers still validate finite/range requirements; failed original extraction
// could leave an unwritten temporary and is not assigned a made-up default.
inline bool readOriginalConsoleFloat(std::istream& input,float& value){
    std::istream::sentry sentry(input);
    if(!sentry)return false;
    auto* buffer=input.rdbuf();
    int ch=buffer->sgetc();
    const bool negative=ch=='-';
    if(negative||ch=='+')ch=buffer->snextc();
    double wide{};
    if(ch!='.'&&(ch<'0'||ch>'9')){
        // The retail getter has a separate special-value path before the first digit.
        if(ch!='i'&&ch!='I'&&ch!='n'&&ch!='N'){input.setstate(std::ios::failbit);return false;}
        if(!(input>>wide))return false;
    }else{
        // PPC 0x806344 and 0x803378 accept decimal digits. Anything else
        // stays available to the vector's separator read. libc++ num_get can
        // instead consume a following 'a'..'f' as part of a hexadecimal field.
        std::string field;
        auto take=[&]{field.push_back(char(ch));ch=buffer->snextc();};
        auto digits=[&]{while(ch>='0'&&ch<='9')take();};
        digits();
        if(ch=='.'){take();digits();}
        if(ch=='e'||ch=='E'){
            take();if(ch=='+'||ch=='-')take();
            digits();
        }
        // The grammar above is decimal with a dot regardless of the user's locale.
        // strtod_l accepts a representable double subnormal even when it sets ERANGE.
        const int savedErrno=errno;
        errno=0;
        char* end=nullptr;
        static const locale_t numericLocale = newlocale(LC_NUMERIC_MASK,"C",nullptr);
        if(!numericLocale)throw std::runtime_error("Cannot create C numeric locale");
        wide=strtod_l(field.c_str(),&end,numericLocale);
        const bool outOfRange=errno==ERANGE&&(wide==0||std::isinf(wide));
        errno=savedErrno;
        if(ch==std::char_traits<char>::eof())input.setstate(std::ios::eofbit);
        if(outOfRange||end!=field.data()+field.size()){input.setstate(std::ios::failbit);return false;}
    }
    value=float(negative?-wide:wide);
    return true;
}
}
