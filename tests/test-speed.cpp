#include "Forge.hpp"
#include "Replay.hpp"
#include <cassert>
#include <iostream>
#include <random>

using namespace forge;
struct Clock {
    inline static std::chrono::microseconds t{};
    static auto now(){return t;}
};
enum class Pace {off,oldTurbo,adaptive};
struct Trace {
    std::vector<float> frames;
    std::vector<int> inputs;
    bool operator==(Trace const&)const=default;
};
static int run(Pace pace,Tape const& tape,Trial job,Trace& seen,int stop){
    int slices=0,cursor=0,tick=-1;
    auto actions=shifted(tape.inputs,job);
    while(tick+1<stop){
        int n=replaySlice<Clock>([&](ReplayBudget& budget){
            if(tick+1==stop)return false;
            budget=pace==Pace::oldTurbo?focused:
                replayBudget(pace==Pace::adaptive,tape,job,actions,cursor,tick);
            seen.frames.push_back(tape.frames[++tick]);
            while(cursor<int(actions.size()) && actions[cursor].tick==tick){
                seen.inputs.push_back(actions[cursor].down?tick:-tick);
                ++cursor;
            }
            Clock::t+=std::chrono::microseconds(80);
            return true;
        });
        assert(n>0 && n<=(pace==Pace::off?24:pace==Pace::oldTurbo?450:1000));
        ++slices;
    }
    return slices;
}
int main(){
    Tape t;
    for(int i=0;i<52800;++i){
        float dt=i%2?1.f/4000:1.f/6000;
        t.tick(dt);
        t.frames.push_back(dt);
    }
    t.inputs={{120},{250,1,true,false},{44000},{44200,1,true,false},{51500}};
    Trial late{2,44001,1},early{2,43999,-1},skip{2,44000,0};
    auto a=shifted(t.inputs,late);
    assert(replayBudget(false,t,late,a,0,-1).ms==6);
    assert(replayBudget(true,t,late,a,0,-1).ms==80);
    assert(replayBudget(true,t,late,a,2,43935).ms==36);
    assert(replayBudget(true,t,skip,shifted(t.inputs,skip),2,44020).ms==36);
    assert(replayBudget(true,t,late,a,4,47000).ms==60);
    assert(replayBudget(true,t,{},t.inputs,4,51499).ms==36);
    for(auto budget:{standard,focused,quiet,repeated}){
        int n=replaySlice<Clock>([&](ReplayBudget& out){out=budget;return true;});
        assert(n==budget.frames);
    }
    for(auto job:{Trial{},late,early,skip}){
        for(int stop:{1,23,24,25,451,44001,52800}){
            Trace normal,oldTurbo,adaptive;
            int n=run(Pace::off,t,job,normal,stop);
            int old=run(Pace::oldTurbo,t,job,oldTurbo,stop);
            int fast=run(Pace::adaptive,t,job,adaptive,stop);
            assert(normal==oldTurbo && oldTurbo==adaptive && fast<=old && old<=n);
            if(stop==52800){
                assert(fast<old && adaptive.frames==t.frames);
                std::cout<<"Synthetic replay batches "<<old<<" -> "<<fast
                         <<" with identical frame durations and input ticks.\n";
            }
        }
    }
    // Shifting across another player's input must preserve all ties.
    std::vector<Event> events={{1,1,true},{2,1,false},{3,2,false},{4,1,true,false}};
    auto changed=shifted(events,{0,3,1});
    assert(!changed[0].p1 && changed[1].p1 && changed[1].tick==3 && changed[2].key==2);
    Guard g;
    std::mt19937 gen(83);
    std::uniform_real_distribution<float> pos(-350,350);
    for(int i=0;i<7000;++i){
        float x=pos(gen),y=pos(gen);
        g.add({x,y,x+9,y+13});
    }
    for(int i=0;i<15000;++i){
        float x=pos(gen),y=pos(gen),gap=(i%3==0?.012f:i%3==1?.035f:0.f);
        Box query{x,y,x+1.5f,y+3};
        bool safe=true;
        for(auto const& b:g.boxes)if(b.touches(query,gap)){safe=false;break;}
        assert(g.safe(query,gap)==safe);
    }
    std::cout<<"15000 clearance decisions match exhaustive checks.\n";
}
