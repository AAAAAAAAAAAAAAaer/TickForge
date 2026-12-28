#include "Reader.hpp"
#include <memory>

namespace forge::formats {
namespace {
// ECH2 uses a byte-normalized range coder. The encoder trims trailing
// zeroes, so a small amount of virtual padding is part of the format.
struct Range {
    std::string_view bytes;
    size_t pos=0;
    uint32_t span=UINT32_MAX,code=0;
    bool ok=true;
    explicit Range(std::string_view data):bytes(data){
        for(int i=0;i<4;++i)next();
    }
    void next(){
        code<<=8;
        if(pos<bytes.size())code|=uint8_t(bytes[pos]);
        else if(pos>=bytes.size()+64)ok=false;
        ++pos;
    }
    bool terminated()const{
        // Echo selects the coarsest binary fraction inside the final
        // interval. Rebuild that choice to catch a truncated last word.
        if(!ok || pos<4)return false;
        uint32_t last=0;
        for(size_t i=pos-4;i<pos;++i)
            last=(last<<8)|(i<bytes.size()?uint8_t(bytes[i]):0u);
        const uint32_t low=last-code;
        for(uint32_t mask=UINT32_MAX;;mask>>=1){
            const uint32_t padding=(0u-low)&mask;
            if(padding<span)return code==padding;
            if(!mask)return false;
        }
    }
    unsigned bit(uint32_t ones=32768){
        uint32_t cut=(span>>16)*(65536-ones);
        unsigned one=code>=cut;
        if(one){code-=cut;span-=cut;}
        else span=cut;
        if(code>=span){ok=false;return 0;}
        while(span<(1u<<24)){span<<=8;next();}
        return one;
    }
    uint64_t bits(unsigned n){
        uint64_t result=0;
        for(unsigned i=0;i<n;++i)result=(result<<1)|bit();
        return result;
    }
    uint64_t natural(){
        unsigned length=unsigned(bits(7));
        if(length>64){ok=false;return 0;}
        if(!length)return 0;
        return (uint64_t(1)<<(length-1))|bits(length-1);
    }
    uint64_t word(unsigned width){
        unsigned shift=unsigned(bits(width==64?7:6));
        if(shift>=width){
            if(shift>width)ok=false;
            return 0;
        }
        return ((bits(width-shift-1)<<1)|1)<<shift;
    }
};

// The integer transfer curve and its lower inverse are wire data. Floating
// point sigmoid/log approximations lose synchronization after a few symbols.
constexpr int squash(int64_t z){
    constexpr int knots[]={1,2,3,6,10,16,27,45,73,120,194,310,488,747,1101,1546,
                           2047,2549,2994,3348,3607,3785,3901,3975,4022,4050,4068,
                           4079,4085,4089,4092,4093,4094};
    if(z<-2047)return 1;
    if(z>2047)return 4095;
    int k=int(z+2048)/128,f=int(z+2048)%128;
    return ((128-f)*knots[k]+f*knots[k+1]+64)/128;
}
static constexpr auto stretch=[]{
    std::array<int16_t,4096> table{};
    int x=-2047;
    for(int i=0;i<4096;++i){
        while(x<2047 && squash(x)<i)++x;
        table[i]=int16_t(x);
    }
    return table;
}();

struct Counter {
    uint32_t mean=1u<<31;
    uint16_t age=0;
    void observe(unsigned one,int limit){
        int64_t difference=int64_t(one?UINT32_MAX:0)-mean;
        mean+=uint32_t(difference/(2+age));
        if(age<limit)++age;
    }
};
struct Mixer {
    // Wire arithmetic wraps modulo 2^32. Do not rely on signed overflow.
    std::array<uint32_t,4> weights{21845,21845,21845,0};
    unsigned decode(Range& in,Counter& a,Counter& b,Counter& c,int speed=2){
        int x[]={stretch[a.mean>>20],stretch[b.mean>>20],stretch[c.mean>>20],256};
        int64_t prediction=0;
        for(int i=0;i<4;++i)prediction+=int64_t(x[i])*int32_t(weights[i]);
        int probability=squash(prediction>>16);
        unsigned value=in.bit(unsigned(probability)*16);
        int error=speed*(int(value)*4096-probability);
        for(int i=0;i<4;++i)weights[i]+=uint32_t((error*x[i])>>10);
        for(auto ptr:{&a,&b,&c})ptr->observe(value,30);
        return value;
    }
};
unsigned bucket(uint32_t n){
    if(n<4)return n;
    auto shift=std::bit_width(n)-1;
    return std::min(39u,2*shift+((n>>(shift-1))&1));
}

// Each delta model has 64 code-length nodes followed by per-width
// contexts for the first four bits and each subsequent bit position.
// Lazy allocation avoids initializing over half a million counters per file.
struct Delta {
    using Bank=std::array<Counter,1648>;
    Bank global;
    std::array<std::unique_ptr<Bank>,40> byKey,byTime;
    Mixer length,prefix,suffix;

    uint32_t decode(Range& in,unsigned priorKey,unsigned priorTime){
        auto& a=byKey[bucket(priorKey)];
        auto& b=byTime[bucket(priorTime)];
        if(!a)a=std::make_unique<Bank>();
        if(!b)b=std::make_unique<Bank>();
        auto read=[&](Mixer& mixer,unsigned i){
            return mixer.decode(in,global[i],(*a)[i],(*b)[i],1);
        };
        unsigned node=1;
        while(node<64)node=node*2+read(length,node);
        const unsigned n=node-64;
        if(n>32){in.ok=false;return 0;}
        if(n<2)return n;
        uint32_t delta=1;
        for(unsigned i=0;i<n-1;++i){
            unsigned v=i<4?read(prefix,64+16*n+delta):read(suffix,592+32*n+(n-2-i));
            delta=delta*2+v;
        }
        return delta;
    }
};

struct Clicks {
    using Branch=std::array<Counter,5>;
    Branch pairs[12][12],previous[12],holds[81][12];
    Mixer routing[5],press[2];
    Counter close[12][6],edge[12],interval[2][40],copies[40][3][2];
    Delta gaps[4];
    unsigned held[6]{},lastGap[12]{};
    std::vector<uint64_t> history;
    std::vector<unsigned> dictionary;
    unsigned run=0,cursor=0;
    bool missed=false;

    uint64_t literal(Range& in){
        const size_t n=history.size();
        const unsigned last=n?history.back()&15:0;
        const unsigned before=n>1?history[n-2]&15:0;
        const unsigned distance=n?unsigned(history.back()>>4):0;
        const unsigned state=held[0]+3*(held[1]+3*(held[3]+3*held[4]));
        auto select=[&](unsigned node){
            return routing[node].decode(in,pairs[last][before][node],previous[last][node],holds[state][last][node]);
        };
        const unsigned player=select(0);
        const unsigned key=3*player+(select(1+player)?2:select(3+player));
        const unsigned same=key==(last>>1);
        const unsigned ctx=4*held[key]+2*(last&1)+same;
        const unsigned down=press[same].decode(in,close[ctx][std::min(5u,distance)],
                        edge[ctx],interval[held[key]==1][bucket(distance)]);
        const unsigned symbol=2*key+down;
        const uint64_t gap=gaps[2*down+same].decode(in,lastGap[symbol],distance);
        return (gap<<4)|symbol;
    }
    // A repeated four-symbol context predicts a run from the latest
    // occurrence. The match length is extended only on an exact match.
    void remember(uint64_t value){
        if(run && value==history[cursor]){++cursor;++run;}
        else run=0;
        lastGap[value&15]=unsigned(value>>4);
        held[(value&15)>>1]=2-(value&1);
        history.push_back(value);
        unsigned n=unsigned(history.size());
        if(n<4)return;
        uint64_t index=0x9517d2453db37474ULL;
        for(unsigned j=n-4;j<n;++j)
            index=(index^history[j])*0x9e3779b97f4a7c15ULL+0x632be59bd9b4e019ULL;
        auto& end=dictionary[index>>46];
        if(!run && end){
            unsigned length=0;
            while(length<std::min(64u,end) && history[n-1-length]==history[end-1-length])++length;
            if(length>=4){cursor=end;run=length;}
        }
        end=n;
    }
    bool read(Macro& out,Range& in,size_t count){
        dictionary.resize(1<<18);
        history.reserve(count);out.events.reserve(count);
        int frame=0;
        for(size_t i=0;i<count;++i){
            uint64_t value=0;
            bool copy=false;
            if(run){
                value=history[cursor];
                auto& prediction=copies[bucket(run)][std::min(2u,unsigned(value>>4))][missed];
                copy=in.bit(std::max(1u,prediction.mean>>16));
                prediction.observe(copy,4000);
                missed=!copy;
            }
            if(!copy)value=literal(in);
            if(!in.ok || value>>4>uint64_t(INT32_MAX-frame))return false;
            frame+=int(value>>4);
            int slot=int(value&15)>>1;
            out.events.push_back({frame,1+slot%3,slot<3,bool(value&1),true});
            remember(value);
        }
        return true;
    }
};

bool legacy(Macro& out,std::string_view bytes){
    if(bytes.size()<48)return out.fail("Truncated Echo META header.");
    size_t stride=bytes.substr(4,4)==std::string_view("DBG\0",4)?34:6;
    out.rate=Reader(bytes.substr(24)).single();
    out.extra=bytes.substr(0,48);
    bytes.remove_prefix(48);
    if(bytes.size()%stride || bytes.size()/stride>maxInputs)return out.fail("Invalid Echo META record length.");
    Reader r(bytes);
    while(r.left()){
        auto frame=r.number(4),down=r.number(1),player=r.number(1);
        if(frame>INT32_MAX || down>1 || player>1)return out.fail("Invalid Echo META input.");
        out.events.push_back({int(frame),1,!player,bool(down),true});
        r.take(stride-6);
    }
    return true;
}
} // namespace

bool echo(Macro& out,std::string_view bytes){
    out.format=Format::echo;
    if(bytes.starts_with("META"))return legacy(out,bytes);
    if(bytes.size()<10)return out.fail("Incomplete Echo replay. Copy the whole file.");
    unsigned version=uint8_t(bytes[4]),flags=uint8_t(bytes[5]);
    out.version=out.containerVersion=version;
    out.flags=flags;
    if(version<3 || version>6)return out.fail("Unsupported Echo version. Export ECH2 v3 to v6.");
    if(flags&1)return out.fail("Echo position samples need input-only export. Disable debug data.");
    if(flags&128)return out.fail("Echo 2.1 physics cannot play on a 2.2 route. Record in 2.2 mode.");
    bytes.remove_prefix(6);
    if(!echoStart(out,bytes))return out.fail("Unsupported or damaged Echo attempt start. Export a 2.2 run.");
    Range in(bytes);
    out.rate=std::bit_cast<float>(uint32_t(in.word(32)));
    out.endX=std::bit_cast<float>(uint32_t(in.word(32)));
    out.duration=std::bit_cast<double>(in.word(64));
    out.attempts=in.natural();
    auto count=in.natural();
    if(!in.ok || !Macro::validRate(out.rate) || !std::isfinite(out.endX) ||
       !std::isfinite(out.duration) || out.attempts>INT32_MAX)return out.fail("Invalid Echo header or TPS.");
    if(!count || count>maxInputs)return out.fail("Echo requires 1 to 400,000 input events.");
    if(!std::make_unique<Clicks>()->read(out,in,size_t(count)))
        return out.fail("Invalid Echo input data or frame overflow. Re-export this replay.");
    if(version>=4){
        uint64_t changes=in.natural();
        if(changes>65536)return out.fail("Excessive Echo TPS changes. Re-export this replay.");
        int frame=0;
        uint32_t previous=0;
        for(size_t i=0;i<changes;++i){
            auto gap=in.natural();
            previous^=uint32_t(in.word(32));
            auto hz=std::bit_cast<float>(previous);
            if(!in.ok || gap>uint64_t(INT32_MAX-frame) || !Macro::validRate(hz))
                return out.fail("Invalid Echo TPS change. Re-export this replay.");
            frame+=int(gap);
            out.rates.push_back({frame,hz});
        }
    }
    if(flags&4)out.seed=in.word(64);
    if(flags&2){
        auto steps=in.natural();
        if(steps<4 || steps>1000000)return out.fail("Invalid Echo physics steps.");
        out.legacySteps=unsigned(steps);
    }
    if(version>=5){
        auto options=in.natural();
        if(options>3)return out.fail("Invalid Echo physics options.");
        out.physicsOptions=unsigned(options);
    }
    if(version>=6){
        auto id=in.natural();
        if(id>INT32_MAX)return out.fail("Invalid Echo level ID.");
        out.levelId=int(id);
        for(auto& group:out.startGroups){
            auto value=in.natural();
            if(value>9999)return out.fail("Invalid Echo start group.");
            group=int(value);
        }
    }
    if(!in.terminated())return out.fail("Truncated Echo data. Copy the complete file.");
    if(in.pos<bytes.size()){
        auto tail=bytes.substr(in.pos);
        if(tail.size()>64 || tail.find_first_not_of(char(0))!=std::string_view::npos)
            return out.fail("Unexpected trailing Echo data. Check the file version.");
    }
    return true;
}
} // namespace forge::formats
