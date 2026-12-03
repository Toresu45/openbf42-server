// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "rfa.hpp"
#include <cstring>
#include <cmath>
#include <stdexcept>
#include <limits>
#include <algorithm>
namespace bf {
inline void demand(bool ok,const char* why) { if(!ok) throw std::runtime_error(why); }
struct Reader {
    const Bytes& bytes; size_t p=0,limit=std::numeric_limits<size_t>::max();
    void need(size_t n) const { const size_t end=std::min(bytes.size(),limit);demand(p<=end && n<=end-p,"Truncated binary asset"); }
    void skip(size_t n) {need(n);p+=n;}
    uint8_t u8() {need(1);return bytes[p++];}
    uint16_t u16() {auto a=u8();auto b=u8();return a|uint16_t(b)<<8;}
    uint32_t u32() {uint32_t a=u16(),b=u16();return a|b<<16;}
    float f32() {auto n=u32();float f;std::memcpy(&f,&n,4);demand(std::isfinite(f),"Nonfinite mesh value");return f;}
    std::string string() {auto n=u32();demand(n<=4096,"String too long");need(n);std::string s(bytes.begin()+p,bytes.begin()+p+n);p+=n;return s;}
    uint32_t count(uint32_t maximum) {auto n=u32();demand(n<=maximum,"Invalid binary element count");return n;}
};
}
