// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace bf::net {
// Only numeric protocol metadata may cross threads into the connection log.
struct NetworkReadFault {
    enum class Stage {Packet,Event,GhostStream,ControlHeader,GhostHeader,GhostProperty,ControlProperty};
    size_t bit,limit,requested;
    Stage stage=Stage::Packet;
    int id=-1;
    int property=-1;
    uint32_t templateClass=0;

    const char* stageName()const{
        switch(stage){
        case Stage::Packet:return "packet";
        case Stage::Event:return "event";
        case Stage::GhostStream:return "ghost stream";
        case Stage::ControlHeader:return "control header";
        case Stage::GhostHeader:return "ghost header";
        case Stage::GhostProperty:return "ghost property";
        case Stage::ControlProperty:return "control property";
        }
        return "packet";
    }
    std::string message()const{
        std::string s=std::string("Truncated network bitstream in ")+stageName();
        if(id>=0)s+=" "+std::to_string(id);
        if(property>=0)s+=" group "+std::to_string(property)+", template class "+std::to_string(templateClass);
        return s+" at bit "+std::to_string(bit)+" of "+std::to_string(limit)+" (needed "+std::to_string(requested)+")";
    }
};

class NetworkReadError : public std::out_of_range {
public:
    NetworkReadFault fault;
    explicit NetworkReadError(NetworkReadFault value):std::out_of_range(value.message()),fault(value){}
    NetworkReadError at(NetworkReadFault::Stage stage,int id=-1,int property=-1,uint32_t templateClass=0)const{
        auto copy=fault;
        copy.stage=stage;copy.id=id;copy.property=property;copy.templateClass=templateClass;
        return NetworkReadError(copy);
    }
};
}
