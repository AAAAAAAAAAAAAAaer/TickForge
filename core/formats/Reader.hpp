#pragma once
#include "Macro.hpp"
#include <bit>

namespace forge::formats {
// Bounded little-endian reader. Never cast a file offset to a pointer to
// a native struct. All size checks precede narrowing on 32-bit targets.
class Reader {
    std::string_view rest;
    bool good=true;
public:
    explicit Reader(std::string_view bytes):rest(bytes){}
    size_t left()const{return rest.size();}
    bool ok()const{return good;}
    bool done()const{return good && rest.empty();}
    std::string_view take(uint64_t count){
        if(count>left()){good=false;return {};}
        auto out=rest.substr(0,size_t(count));
        rest.remove_prefix(size_t(count));
        return out;
    }
    uint64_t number(unsigned bytes){
        uint64_t v=0;
        if(bytes>8 || bytes>left()){good=false;return 0;}
        for(unsigned j=0;j<bytes;++j)v|=uint64_t(uint8_t(rest[j]))<<(8*j);
        rest.remove_prefix(bytes);
        return v;
    }
    double real(){return std::bit_cast<double>(number(8));}
    float single(){return std::bit_cast<float>(uint32_t(number(4)));}
};
bool eclipse(Macro&,std::string_view);
bool silicate(Macro&,std::string_view,int);
bool echo(Macro&,std::string_view);
bool echoStart(Macro&,std::string_view&);
bool echoJSON(Macro&,std::string_view);
} // namespace forge::formats
