// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "original_console_float.hpp"
#include <cmath>
#include <locale>
#include "position.hpp"
#include <sstream>
#include <stdexcept>
#include <string>

namespace bf {
// Object converters 0x1ae9f4/0x1af1c4 and water.lightDirection at 0x2dba4c
// extract float/char/float/char/float and leave the rest of the argument unread.
inline Position originalConsoleVector3(const std::string& argument) {
    std::istringstream in(argument);
    in.imbue(std::locale::classic());
    char separator;
    float x,y,z;
    if(!readOriginalConsoleFloat(in,x)||!(in>>separator)||!readOriginalConsoleFloat(in,y)||
       !(in>>separator)||!readOriginalConsoleFloat(in,z)||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))
        throw std::runtime_error("Console vector requires three finite components: "+argument);
    return {x,y,z};
}
}
