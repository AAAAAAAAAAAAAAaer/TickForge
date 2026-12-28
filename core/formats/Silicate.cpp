#include "Reader.hpp"

namespace forge::formats {
namespace {
// slc v3 stores the number of expanded actions, including non-button
// actions. Charge each action before emitting it, especially inside repeats.
struct Stream {
    Macro& out;
    uint64_t remaining=0;
    int frame=0;
    bool advance(uint64_t delta){
        if(!remaining || delta>uint64_t(INT32_MAX-frame))return false;
        --remaining;
        frame+=int(delta);
        return true;
    }
    void button(unsigned key,bool p2,bool down){
        out.events.push_back({frame,int(key),!p2,down,true});
    }
    bool change(double hz){
        if(!Macro::validRate(hz))return out.fail("Invalid Silicate TPS change. Check the physics settings.");
        out.rates.push_back({frame,hz});
        return true;
    }
    bool inconsistent(){
        return out.fail("Silicate frame overflow or inconsistent action count. Re-export the run.");
    }
    bool v3(Reader data){
        remaining=data.number(8);
        if(!data.ok() || !remaining || remaining>maxInputs)
            return out.fail("Missing or excessive Silicate actions. Use 1 to 400,000.");
        out.events.reserve(size_t(remaining));
        while(remaining){
            unsigned head=unsigned(data.number(2)),kind=head>>14;
            if(!data.ok() || kind==3 || (head&(kind==1?7:255)))
                return out.fail("Invalid Silicate section header. Check the file version.");
            if(kind==2){
                unsigned type=(head>>10)&15;
                uint64_t delta=data.number(1u<<((head>>8)&3));
                if(!advance(delta) || !data.ok())return inconsistent();
                if(type<=2)return out.fail("Silicate replay contains a restart or death. Export a single attempt.");
                if(type==3){
                    if(!change(data.real()))return false;
                }else if(type==4)out.bugpoints.push_back(frame);
                else return out.fail("Unsupported Silicate special action. Export as standard SLC3.");
                continue;
            }
            const unsigned width=1u<<((head>>12)&3), length=1u<<((head>>8)&15);
            const uint64_t repeats=kind==1?uint64_t{1}<<((head>>3)&31):1;
            if(length*repeats>remaining)return inconsistent();
            auto pattern=data.take(width*length);
            if(!data.ok())return out.fail("Truncated Silicate input section. Copy the entire file.");
            for(uint64_t r=0;r<repeats;++r){
                Reader chunk(pattern);
                for(unsigned j=0;j<length;++j){
                    uint64_t state=chunk.number(width);
                    if(!advance(state>>4))return inconsistent();
                    unsigned key=(state>>2)&3;
                    if(key)button(key,state&2,state&1);
                    else{
                        button(1,state&2,true);
                        if(!advance(0))return inconsistent();
                        button(1,state&2,false);
                    }
                }
            }
        }
        return data.done() || out.fail("Unexpected bytes in Silicate actions. Check the file version.");
    }
    bool container(Reader data){
        if(data.number(2)!=64)return out.fail("Unsupported SLC3 metadata size. Export a current replay.");
        out.rate=data.real();out.seed=data.number(8);
        out.version=uint32_t(data.number(4));out.build=uint32_t(data.number(4));
        out.algorithm=uint32_t(data.number(4));
        out.extra=data.take(36);
        if(!data.ok() || out.version<1 || out.version>2 || out.algorithm)
            return out.fail("Unsupported SLC3 metadata version or randomness mode.");
        bool found=false;
        while(data.left()>1){
            auto id=data.number(4), size=data.number(8);
            unsigned flags=unsigned(size>>56);
            auto payload=data.take(size&0x00ffffffffffffffULL);
            if(!data.ok() || !data.left())return out.fail("Truncated Silicate atom or missing footer.");
            if(id==1){
                if(found || flags)return out.fail("Use one uncompressed SLC3 action stream.");
                if(!v3(Reader(payload)))return false;
                found=true;
            }else{
                // Unknown metadata atoms can be retained without interpreting them.
                if(out.extra.size()+payload.size()+12>Macro::maxBytes)return inconsistent();
                for(auto [v,n]:{std::pair{id,4},std::pair{size,8}})
                    for(int i=0;i<n;++i)out.extra.push_back(char(v>>(8*i)));
                out.extra.append(payload);
            }
        }
        if(!found)return out.fail("No action stream in this Silicate replay.");
        return (data.number(1)==0xcc && data.done()) || out.fail("Missing SLC3 footer. Copy the full replay.");
    }
    bool v2(Reader data){
        out.rate=data.real();
        auto meta=data.number(8);
        if(meta>65536)return out.fail("Invalid SILL metadata size.");
        out.extra=data.take(meta);
        remaining=data.number(8);
        const auto count=data.number(8);
        if(!data.ok() || !remaining || remaining>maxInputs || count>remaining || !count)return inconsistent();
        Reader headers(data.take(24*count));
        if(!data.ok())return out.fail("Missing Silicate block directory.");
        uint64_t start=0;
        out.events.reserve(size_t(remaining));
        for(uint64_t i=0;i<count;++i){
            const auto width=headers.number(8),at=headers.number(8),n=headers.number(8);
            if(!std::has_single_bit(width) || width>8 || at!=start || !n || n>remaining || width*n>data.left())
                return out.fail("Invalid Silicate block width, length or start.");
            start+=n;
            for(uint64_t j=0;j<n;++j){
                auto state=data.number(unsigned(width));
                if(!data.ok() || !advance(state>>5))return inconsistent();
                unsigned key=(state>>2)&7;
                if(key==7){
                    if(!change(data.real()))return false;
                }else if(key>3)return out.fail("Silicate replay contains a restart or death. Use one attempt.");
                else if(key)button(key,state&2,state&1); // zero is a time skip
            }
        }
        return (!remaining && data.take(3)=="EOM" && data.done()) ||
               out.fail("Missing SILL footer or incorrect input count.");
    }
    bool v1(Reader data){
        // Only selected by extension. This old layout has no magic.
        out.rate=data.real();
        remaining=data.number(4);
        if(!data.ok() || !Macro::validRate(out.rate) || !remaining || remaining>maxInputs ||
           remaining*4!=data.left())return out.fail("Unknown .slc layout. Export an SLC3 replay.");
        out.events.reserve(size_t(remaining));
        while(remaining){
            --remaining;
            auto state=data.number(4);
            frame=int(state>>4);
            unsigned key=(state>>1)&3;
            if(!key)return out.fail("Invalid legacy Silicate button. Use SLC3.");
            button(key,state&8,state&1);
        }
        return true;
    }
};
}
bool silicate(Macro& out,std::string_view bytes,int version){
    out.format=Format::silicate;
    out.containerVersion=out.version=uint32_t(version);
    Stream stream{out};
    if(version==3)return stream.container(Reader(bytes.substr(8)));
    if(version==2)return stream.v2(Reader(bytes.substr(4)));
    return stream.v1(Reader(bytes));
}
} // namespace forge::formats
