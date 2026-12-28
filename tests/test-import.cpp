#include <fstream>
#include "Macro.hpp"
#include "Library.hpp"
#include "Timing.hpp"
#include "Forge.hpp"
#include <cassert>
#include <iostream>
using namespace forge;
#include <random>
static std::string var(uint64_t value){
    std::string out;
    while(value>127){out.push_back(char((value&127)|128));value>>=7;}
    out.push_back(char(value));
    return out;
}
static std::string field(std::string const& s){return var(s.size())+s;}
static std::string header(double rate=240,int platform=0){
    std::string data="GDR"+var(2)+field("")+field("test")+field("description")+std::string(4,0)+var(0);
    uint64_t bits=std::bit_cast<uint64_t>(rate);
    for(int i=7;i>=0;--i)data.push_back(char((bits>>(8*i))&255));
    return data+var(0)+var(2)+char(0)+char(platform)+field("EclipseBot")+var(1)+var(10)+field("level")+field("")+var(0);
}
static void verify(Macro const& m){
    if(!m.error.empty()){
        assert(m.events.empty() && m.rate==0 && m.presses==0);
        return;
    }
    assert(!m.events.empty() && m.events.size()<=maxInputs && m.rate>=1 && m.rate<=1000000);
    int tick=-1,n=0;
    for(auto e:m.events){
        assert(e.direct && e.tick>=tick && e.key>=1 && e.key<=3);
        n+=e.down;tick=e.tick;
    }
    assert(n>0 && n==m.presses);
}
static void parseTests(){
    auto dual=header()+var(5)+var(3)+var(201)+var(0)+var(201)+var(121)+var(80);
    Macro m;
    assert(m.parse(dual));verify(m);
    std::vector<Event> want{{60,1,false,true,true},{100,1,true,true,true},{100,1,true,false,true},
                            {100,1,false,false,true},{200,1,true,true,true}};
    assert(m.events==want);

    // Keep filesystem access native even when a Windows username or replay
    // name cannot be represented in the active ANSI code page.
    namespace fs=std::filesystem;
    auto folder=fs::temp_directory_path()/fs::path(u8"TickForge 測試-");
    folder+=std::to_string(std::random_device{}());
    assert(fs::create_directory(folder));
    auto replay=folder/u8"Δ 波.GDR2";
    {
        std::ofstream out(replay,std::ios::binary);
        assert(out.write(dual.data(),dual.size()));
    }
    Library library;
    library.scan(folder);
    library.filter("波.gdr2");
    assert(library.error.empty() && library.matches.size()==1);
    auto const& entry=library.files[library.matches.front()];
    assert(entry.name=="Δ 波.GDR2" && entry.path==replay);
    assert(m.read(entry.path) && m.events==want);
    assert(fs::remove(replay));
    assert(fs::remove(folder));
    auto platform=header(6000,1)+var(3)+var(3)+var(5)+var(12)+var(15);
    assert(m.parse(platform) && m.rate==6000 && m.presses==2);
    assert(m.events[0].key==2 && !m.events[1].down && m.events[2].key==3);
    auto reject=[&](std::string_view data){
        assert(!m.parse(data));assert(!m.error.empty());verify(m);
    };
    for(size_t i=0;i<dual.size();++i)reject(std::string_view(dual).substr(0,i));
    reject(dual+"extra");
    reject("GDR"+var(2)+field("ext"));
    reject("GDR"+std::string(10,char(0xff)));
    reject(header()+var(2)+var(3)+var(1)+var(0));
    reject(header()+var(0)+var(0));
    reject(header()+var(1)+var(1)+var(2));
    reject(header()+var(2)+var(2)+var(4294967295ULL)+var(2));
    reject(header()+var(1)+var(1)+std::string(9,char(0x80))+char(2));
    reject(header(240,1)+var(1)+var(1)+var(1));
    for(double hz:{0.,-1.,1000001.,double(NAN),double(INFINITY)})reject(header(hz)+var(1)+var(1)+var(1));
    std::string maximum(maxInputs,char(1));
    assert(m.parse(header()+var(maxInputs)+var(0)+maximum));
    assert(m.presses==int(maxInputs) && !m.events.front().p1);verify(m);
    reject(header()+var(maxInputs+1)+var(0)+maximum+char(1));
    reject(std::string(Macro::maxBytes+1,'0'));
    assert(!m.read(std::filesystem::current_path()));verify(m);
    std::mt19937 g(309);
    for(int i=0;i<15000;++i){
        auto data=i%2?dual:platform;
        for(unsigned n=1+g()%6;n;--n){
            auto index=g()%data.size();
            if(g()%2)data[index]^=char(1u<<(g()%8));
            else data[index]=char(g()%256);
        }
        bool result=m.parse(data);
        assert(result==m.error.empty());verify(m);
    }
    std::cout<<"GDR2 truncations, dual ties, platform keys, size limits and 15000 mutations passed.\n";
}

int main(int argc,char** argv){
    parseTests();
    int ok=0;
    for(int i=1;i<argc;++i){
        Macro m;
        if(!m.read(argv[i])){std::cout<<std::filesystem::path(argv[i]).filename()<<" "<<m.error<<"\n";continue;}
        if(!ok)std::cout<<m.rate<<" TPS "<<m.events.size()<<" inputs "<<m.presses<<" presses, last frame "<<m.events.back().tick<<"\n";
        for(unsigned j=1;j<m.events.size();++j)assert(m.events[j-1].tick<=m.events[j].tick);
        ++ok;
    }
    std::cout<<"Read "<<ok<<" files of "<<argc-1<<"\n";
    std::vector<Event> in={{3,1,true,true},{4,1,false,true},{5,1,true,false},{7,1,true,true}};
    auto skip=shifted(in,{0,3,0});
    assert(skip.size()==2 && !skip[0].p1 && skip[1].tick==7);
    Tape t;
    for(int i=0;i<49000;++i){
        t.tick(1.f/6000);
        float x=40+i*.052f,y=120+.052f*std::abs(i%1900-950);
        t.sample(0,{x-5,y-5,x+5,y+5});
    }
    Shape spike{.75f,1.5f,0,0};
    Guard g;assert(g.protect(t));Plan plan(spike,6000,.013f);plan.corridor(g,t);
    for(auto p:plan.points)assert(g.safe(spike.at(p),.004f));
    std::cout<<"Wave corridor "<<plan.points.size()<<" spikes\n";
    assert(plan.points.size()>350 && plan.points.size()<1200 && !plan.overflow);
}
