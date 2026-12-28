#pragma once
#include "Forge.hpp"

namespace forge {
// A checkpoint is the end of a complete editor update. Its next step
// must precede the earliest difference, including the missing original press.
struct Boundary {int tick,frame,cursor;};
struct ResumePlan {
    static constexpr int limit=768;
    std::vector<Boundary> points;
    int stride=1,next=1;
    void reset(Tape const& tape,int rate){
        points.clear();
        stride=std::max({1,rate/25,int((tape.steps.size()+limit-1)/limit)});
        next=stride;
    }
    bool due(int tick)const{return tick>=next && points.size()<limit;}
    void add(Boundary b){
        points.push_back(b);next=b.tick+stride;
    }
    static int branch(Tape const& tape,Trial t){
        return t.which<0?-1:std::min(tape.inputs[t.which].tick,t.at);
    }
    int pick(Tape const& tape,Trial t,auto const& actions)const{
        return before(tape,branch(tape,t),actions);
    }
    int before(Tape const& tape,int first,auto const& actions)const{
        if(first<3 || points.empty())return -1;
        // Re-simulate at least two ticks to validate the restored route.
        auto it=std::upper_bound(points.begin(),points.end(),first-3,
            [](int end,Boundary b){return end<b.tick;});
        if(it==points.begin())return -1;
        --it;
        int i=it->cursor;
        if(i<0 || i>int(actions.size()) || i>int(tape.inputs.size()) ||
           (i<int(actions.size()) && actions[i].tick<=it->tick) ||
           (i && actions[i-1].tick>it->tick))return -1;
        // shifted() only modifies one slot, and that slot starts later.
        return int(it-points.begin());
    }
};
}
