#pragma once
#include "Tape.hpp"
#include <bit>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace forge {
namespace gdr {
class Reader {
    std::string_view rest;
    bool valid=true;
public:
    explicit Reader(std::string_view input):rest(input){}
    bool ok()const{return valid;}
    size_t pending()const{return rest.size();}
    uint64_t byte(){
        if(rest.empty()){valid=false;return 0;}
        auto value=static_cast<unsigned char>(rest.front());
        rest.remove_prefix(1);
        return value;
    }
    // At most one payload bit may occupy the tenth byte of a uint64_t.
    uint64_t number(){
        uint64_t n=0;
        for(int shift=0;shift<=63;shift+=7){
            auto b=byte();
            if(shift==63 && b>1){valid=false;return 0;}
            n|=(b&127)<<shift;
            if(!(b&128))return n;
        }
        valid=false;
        return 0;
    }
    std::string_view field(){
        auto n=number();
        if(n>pending()){valid=false;return {};}
        auto value=rest.substr(0,size_t(n));
        rest.remove_prefix(size_t(n));
        return value;
    }
    double frequency(){
        uint64_t bits=0;
        for(int i=0;i<8;++i)bits=(bits<<8)|byte();
        return std::bit_cast<double>(bits);
    }
};
}
struct Macro {
    static constexpr size_t maxBytes=16*1024*1024;
    std::vector<Event> events;
    double rate=0;
    int presses=0;
    std::string error;

    bool read(std::filesystem::path const& file){
        std::error_code ec;
        if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(file,ec)) || ec)
            return fail("Replay unavailable. Reopen the list and try again.");
        std::ifstream in(file,std::ios::binary|std::ios::ate);
        auto end=in.tellg();
        if(!in || end<0)return fail("Cannot read this replay.");
        if(end>std::streamoff(maxBytes))return fail("Replay exceeds the 16 MiB limit.");
        std::string bytes(size_t(end),0);
        in.seekg(0);
        if(!in.read(bytes.data(),std::streamsize(bytes.size())) || in.peek()!=std::char_traits<char>::eof() || in.bad())
            return fail("Replay changed while reading. Try again.");
        return parse(bytes);
    }

    bool parse(std::string_view bytes){
        if(bytes.size()>maxBytes)return fail("Replay exceeds the 16 MiB limit.");
        if(!bytes.starts_with("GDR"))return fail("Save this replay as GDR2 in Eclipse first.");
        gdr::Reader in(bytes.substr(3));
        if(in.number()!=2 || !in.field().empty())return fail("Use a standard Eclipse GDR2 without extensions.");
        in.field();in.field(); // Author and description
        for(int i=0;i<4;++i)in.byte(); // Duration
        in.number(); // Seed
        double hz=in.frequency();
        in.number();in.number();in.byte();
        auto platform=in.byte();
        if(in.field()!="EclipseBot" || !in.ok() || platform>1 || !std::isfinite(hz) || hz<1 || hz>1000000)
            return fail("Invalid Eclipse GDR2 header or physics rate.");
        in.number();in.number();in.field(); // Bot version and level
        if(!in.field().empty() || in.number()!=0)return fail("Use a single run without corrections or deaths.");
        auto n=in.number(),p1=in.number();
        if(!in.ok() || p1>n || n>in.pending())return fail("Truncated or invalid input list.");
        if(!n)return fail("This replay has no inputs.");
        if(n>maxInputs)return fail("Replay exceeds 400,000 inputs.");
        std::vector<Event> result;
        result.reserve(size_t(n));
        uint64_t frame=0;
        int count=0;
        for(uint64_t i=0;i<n;++i){
            if(i==p1)frame=0;
            auto v=in.number();
            auto delta=v>>(platform?3:1);
            int key=platform?int((v>>1)&3):1;
            if(!in.ok() || !key)return fail("Invalid button or truncated frame data.");
            if(delta>uint64_t(INT32_MAX)-frame)return fail("Frame delta exceeds the replay limit.");
            frame+=delta;
            result.push_back({int(frame),key,i<p1,bool(v&1),true});
            count+=int(v&1);
        }
        if(in.pending())return fail("Unexpected data after the input list.");
        if(!count)return fail("This replay has no button presses.");
        // Both streams are already ordered. Preserve P1 then P2 on ties.
        if(p1 && p1<n)std::inplace_merge(result.begin(),result.begin()+p1,result.end(),
            [](auto const& a,auto const& b){return a.tick<b.tick;});
        events=std::move(result);rate=hz;presses=count;error.clear();
        return true;
    }
private:
    bool fail(char const* why){
        *this={};error=why;return false;
    }
};
} // namespace forge
