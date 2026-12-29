#pragma once
#include "Forge.hpp"
#include <span>

namespace forge {
// A stored frame has consumed [0,cursor) events and [0,frame) editor updates.
// A click in the middle of an update also needs its original native substeps.
// Never invent a fractional render dt or re-enter GD halfway through its loop.
struct Boundary {
    int tick=-1,frame=0,cursor=0;
    bool operator==(Boundary const&)const=default;
};

struct ResumePlan {
    static constexpr unsigned limit=768, maxAnchors=4096;
    std::vector<Boundary> points;
    std::vector<int> wanted;
    int stride=1,next=1;
    size_t nextWanted=0;
    unsigned capacity=limit;
    void reset(Tape const& tape,int rate){
        points.clear();wanted.clear();nextWanted=0;capacity=limit;
        stride=std::max({1,rate/25,int((tape.steps.size()+limit-1)/limit)});
        next=stride;
    }

    // Resolve each changed command and each real input onto the recording's
    // frame index. Several adjacent presses can share one immutable base and
    // differ only by their deterministic tape/queue slice.
    void schedule(Tape const& tape,std::span<const int> commands,unsigned maxPoints,bool loose=false){
        // loose: a TPS bypass picks the batch sizes, so there is no frame index.
        // Any batch end up to the step before a command is a usable base.
        if(!loose && (tape.frameEnds.empty() || tape.frameEnds.size()!=tape.frames.size() ||
           !std::is_sorted(tape.frameEnds.begin(),tape.frameEnds.end())))return;
        capacity=std::clamp(maxPoints,1u,maxAnchors);
        auto const& ends=tape.frameEnds;
        auto anchor=[&](int i){
            if(i>=0 && i<int(tape.steps.size())-1 && (wanted.empty() || wanted.back()!=i))
                wanted.push_back(i);
        };
        auto pos=ends.begin();
        for(int tick:commands){
            if(loose){anchor(tick-1);continue;}
            pos=std::lower_bound(pos,ends.end(),tick);
            if(pos!=ends.begin())anchor(pos[-1]);
            if(pos!=ends.end())anchor(*pos);
        }
        if(wanted.size()>capacity){
            // Keep independent base frames distributed across the full run.
            // Unstored deltas are reconstructed by replay from the last base.
            for(unsigned i=0;i<capacity;++i)
                wanted[i]=wanted[uint64_t(i)*wanted.size()/capacity];
            wanted.resize(capacity);
        }
        points.reserve(wanted.size());
    }
    // lead is how far the next boundary may lie ahead. Take this one if a later
    // boundary could overshoot the command.
    bool due(int tick,int lead=0)const{
        if(points.size()>=capacity || (!points.empty() && tick<=points.back().tick))return false;
        return wanted.empty()?tick>=next:nextWanted<wanted.size() && tick+lead>=wanted[nextWanted];
    }
    void add(Boundary b,int lead=0){
        points.push_back(b);next=b.tick+stride;
        while(nextWanted<wanted.size() && wanted[nextWanted]<=b.tick+lead)++nextWanted;
    }
    static int branch(Tape const& tape,Trial t){
        return t.which<0 || t.which>=int(tape.inputs.size()) || t.at<0 ||
               t.at>=int(tape.steps.size()) ? -1 : std::min(tape.inputs[t.which].tick,t.at);
    }
    int pick(Tape const& tape,Trial t,auto const& actions)const{
        return before(tape,branch(tape,t),actions,!wanted.empty());
    }
    int before(Tape const& tape,int first,auto const& actions,bool checkBranch=false)const{
        // Legacy recordings without a frame index need two extra guard ticks.
        int through=first-(checkBranch?1:3);
        if(through<0 || first>=int(tape.steps.size()) || points.empty())return -1;
        auto it=std::upper_bound(points.begin(),points.end(),through,
            [](int end,Boundary b){return end<b.tick;});
        if(it==points.begin())return -1;
        --it;
        int i=it->cursor;
        if(it->tick<0 || it->frame<=0 || (!tape.frameEnds.empty() &&
           (size_t(it->frame)>tape.frameEnds.size() || tape.frameEnds[it->frame-1]!=it->tick)) ||
           i<0 || i>int(actions.size()) || i>int(tape.inputs.size()) ||
           (i<int(actions.size()) && actions[i].tick<=it->tick) ||
           (i<int(tape.inputs.size()) && tape.inputs[i].tick<=it->tick) ||
           (i && (actions[i-1].tick>it->tick || tape.inputs[i-1].tick>it->tick)))return -1;
        return int(it-points.begin());
    }
};
}
