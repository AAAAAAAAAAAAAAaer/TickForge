#include "Macro.hpp"
#include "Library.hpp"
#include "Incidents.hpp"
#include <bit>
#include <cassert>
#include <iostream>
using namespace forge;
namespace {
std::string le(uint64_t value,int n){
    std::string s;
    for(int i=0;i<n;++i)s+=char(value>>(8*i));
    return s;
}
std::string hex(std::string_view bytes){
    auto digit=[](char c){return c>='a'?c-'a'+10:c-'0';};
    std::string s;
    for(size_t i=0;i<bytes.size();i+=2)s+=char(16*digit(bytes[i])+digit(bytes[i+1]));
    return s;
}
std::string slc3(std::string data,int n){
    auto body=le(n,8)+data;
    return "SLC3RPLY"+le(64,2)+le(std::bit_cast<uint64_t>(240.),8)+le(12345,8)+le(2,4)+
        std::string(44,0)+le(1,4)+le(body.size(),8)+body+char(0xcc);
}
}
int main(){
    Macro m;
    std::vector<Event> keys={{27,1,true,true,true},{31,1,true,false,true},{31,3,false,true,true}};
    int v=3;
    // Independent ECH2 encoder fixtures with a 64-bit seed, simultaneous
    // release / P2 direction, fractional TPS change and v6 start metadata.
    for(auto data:{"454348320304510d1e8944ccff408288bcdfa7fdc860000001f258a040",
        "454348320404510d1e8944ccff408288bcdfa7fdd74eff3eafc6d8000000f92c5020",
        "454348320504510d1e8944ccff408288bcdfa7fdbacb60000003e4b14025",
        "454348320604510d1e8944ccff408288bcdfa7fdbacb60000003e4b140248d8dc8"}){
        auto raw=hex(data);
        assert(m.parse(raw,"renamed.slc") && m.format==Format::echo && m.version==unsigned(v));
        assert(m.events==keys && m.seed==0x8000000012345557ULL && m.rate==240 && m.duration==.375);
        if(v==4)assert((m.rates==std::vector<RateChange>{{29,360.5}}));
        if(v==6)assert(m.levelId==123);
        assert(!m.parse(raw.substr(0,12)) && m.events.empty() && !m.error.empty());
        raw[4]=9;assert(!m.parse(raw));++v;
    }
    auto rate=le(std::bit_cast<uint64_t>(240.),8);
    auto one=rate+le(3,4)+le(27*16+3,4)+le(31*16+2,4)+le(31*16+15,4);
    assert(m.parse(one,"UPPER.SLC") && m.events==keys);
    auto two="SILL"+rate+le(0,8)+le(3,8)+le(1,8)+le(2,8)+le(0,8)+le(3,8)+
        le(27*32+5,2)+le(4*32+4,2)+le(15,2)+"EOM";
    assert(m.parse(two) && m.events==keys);
    auto three=slc3(le(0x1100,2)+le(27*16+5,2)+le(4*16+4,2)+le(0,2)+le(15,1),3);
    assert(m.parse(three,"test.echo") && m.events==keys && m.seed==12345);
    for(size_t n=0;n<three.size();++n)assert(!m.parse(three.substr(0,n)));
    assert(m.parse(slc3(le(0x4008,2)+le(16,1),4)));
    assert((m.events==std::vector<Event>{{1,1,true,true,true},{1,1,true,false,true},
        {2,1,true,true,true},{2,1,true,false,true}}));
    assert(!m.parse(slc3(le(0x8000,2)+le(1,1),1)));
    assert(m.parse(R"({"FPS":240,"Starting Frame":15,"Echo Replay":[{"Player 2":false,"Hold":true,"Frame":12}]})"));
    assert(m.offset==15 && m.events.front()==keys[0]);
    assert(m.parse(R"({"fps":240.5,"inputs":[{"frame":31,"button":3,"holding":true,"player_2":true}]})"));
    assert(m.events.front()==keys[2] && m.rate==240.5);
    assert(!m.parse(R"({"inputs":[{"frame":0,"holding":true}]})"));
    auto meta="META"+std::string(20,0)+le(std::bit_cast<uint32_t>(240.f),4)+std::string(20,0)+le(27,4)+le(1,2);
    assert(m.parse(meta) && m.events.front()==keys[0]);
    Incidents hits;
    for(int t:{1,2,2,4})for(int player:{0,1})
        assert(hits.add(t,player,5,8,{},{},true));
    assert(hits.rows.size()==4 && hits.rows[0].last==2);
    hits.remove(1);assert(hits.rows.size()==3);hits.clear();assert(hits.rows.empty());
    std::cout<<"Macro, metadata, truncation and diagnostic regressions passed.\n";
}
