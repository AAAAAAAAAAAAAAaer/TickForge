#pragma once
#include "Tape.hpp"

namespace forge {
// Preserve the raw stream. Only timing trials combine actions on the same
// physical button at one physics boundary. A release never adds a click.
inline bool sameSlot(Event a,Event b){
    return a.tick==b.tick && a.key==b.key && a.p1==b.p1;
}
struct Timing {int event,clicks;};
inline std::vector<Timing> timings(std::vector<Event> const& inputs){
    std::vector<Timing> result;
    result.reserve(inputs.size());
    for(int i=0;i<int(inputs.size());++i){
        auto e=inputs[i];
        auto it=result.rbegin();
        while(it!=result.rend() && inputs[it->event].tick==e.tick && !sameSlot(inputs[it->event],e))++it;
        if(it==result.rend() || inputs[it->event].tick!=e.tick)result.push_back({i,int(e.down)});
        else if(e.down){
            if(!it->clicks)it->event=i;
            ++it->clicks;
        }
    }
    return result;
}
// A move has to land on an actual physics boundary. Never round a move up past
// the target frame, or down by more than one step in 20, and count it as verified.
inline int neighbor(Tape const& t,int i,int direction,int tps,bool together=false){
    if(i<0 || i>=int(t.inputs.size()) || (direction!=-1 && direction!=1))return -1;
    auto a=t.inputs[i];
    if(a.tick<0 || a.tick>=int(t.steps.size()) || tps<1 || tps>maxTPS) return -1;
    double goal=t.steps[a.tick].time+double(direction)/tps;
    auto it=std::lower_bound(t.steps.begin(),t.steps.end(),goal,
        [](Step const& s,double x){return s.time<x;});
    if(it!=t.steps.begin() && (it==t.steps.end() || std::abs((it-1)->time-goal)<std::abs(it->time-goal))) --it;
    // At six digits even adjacent integer rates can be less than
    // 0.01% apart. Allow float dt representation error, not another rate.
    double tolerance=2.e-7/tps;
    if(it==t.steps.end() || std::abs(it->time-goal)>tolerance){
        // One 240 TPS frame is 83.33 steps at 20000 TPS. Use the last step inside
        // the frame, a slightly stricter test. Reject a coarse grid of under 20
        // steps, where rounding would hide a mismatched rate.
        if(direction>0){
            if(goal>t.steps.back().time+t.steps.back().dt)return -1;
            while(it!=t.steps.begin() && (it==t.steps.end() || it->time>goal))--it;
        }else{
            if(goal<t.steps.front().time)return -1;
            while(it!=t.steps.end() && it->time<goal)++it;
        }
        if(it==t.steps.end() || std::abs(int(it-t.steps.begin())-a.tick)<20)return -1;
    }
    int j=int(it-t.steps.begin());
    if((j-a.tick)*direction<=0) return -1;
    for(int k=i+direction;k>=0 && k<int(t.inputs.size());k+=direction) {
        auto e=t.inputs[k];
        if(e.p1==a.p1 && e.key==a.key) {
            if(together && e.tick==a.tick)continue;
            if((j-e.tick)*direction>=0) return -1;
            break;
        }
    }
    return j;
}
struct Trial {
    int which=-1,at=-1,side=0,clicks=0;
    int row=-1; // Stable index of the owning check, independent of skipped slots.
};

// A trial changes only one button at a single boundary. Borrow the immutable
// tape and materialize just the changed interval. In particular, a retry near
// the end of a large macro no longer copies and sorts the entire recording.
class EventSequence {
    std::vector<Event> const* source=nullptr;
    std::vector<Event> patch;
    size_t first=0,removed=0,release=0,length=0;
public:
    EventSequence()=default;
    EventSequence(std::vector<Event> const& inputs, Trial job={}){reset(inputs,job);}
    EventSequence(std::vector<Event>&&,Trial={})=delete;
    void reset(std::vector<Event>&&,Trial={})=delete;
    void reset(std::vector<Event> const& inputs,Trial job={}){
        source=&inputs;
        patch.clear();
        removed=0;
        first=release=length=inputs.size();
        if(job.which<0)return;
        auto a=inputs.at(job.which);
        first=size_t(job.which);
        size_t end=first+1;
        while(end<length && inputs[end].tick==a.tick)++end;
        if(!job.side){
            // Keep a leading release from a preceding hold. Suppress this
            // burst and only its own following release if it ended held.
            bool held=false;
            for(size_t j=first;j<end;++j){
                auto e=inputs[j];
                if(sameSlot(a,e))held=e.down;
                else patch.push_back(e);
            }
            if(held)for(size_t j=end;j<length;++j){
                auto e=inputs[j];
                if(e.key!=a.key || e.p1!=a.p1)continue;
                if(!e.down)release=j;
                break;
            }
            removed=end-first-patch.size();
            length-=removed+size_t(release<inputs.size());
            return;
        }
        // Leave destination ties outside this interval. Stable order places
        // earlier source events before them, and later events after them.
        while(first && inputs[first-1].tick==a.tick)--first;
        if(job.at<a.tick){
            while(first && inputs[first-1].tick>job.at)--first;
        }else{
            while(end<length && inputs[end].tick<job.at)++end;
        }
        patch.reserve(end-first);
        auto emit=[&](bool moving){
            for(size_t j=first;j<end;++j){
                auto e=inputs[j];
                if(sameSlot(a,e)!=moving)continue;
                if(moving)e.tick=job.at;
                patch.push_back(e);
            }
        };
        if(job.at==a.tick){first=length;return;}
        emit(job.at<a.tick);
        emit(job.at>a.tick);
    }
    size_t size()const{return length;}
    Event const& operator[](size_t i)const{
        if(i<first)return (*source)[i];
        if(i-first<patch.size())return patch[i-first];
        i+=removed;
        return (*source)[i+(i>=release)];
    }
};

// A materialized copy is handy for offline checks. Native playback uses the
// view directly, including when resuming at a non-zero cursor.
inline std::vector<Event> shifted(std::vector<Event> const& inputs,Trial trial){
    EventSequence sequence(inputs,trial);
    std::vector<Event> out;
    out.reserve(sequence.size());
    for(size_t i=0;i<sequence.size();++i)out.push_back(sequence[i]);
    return out;
}
}
