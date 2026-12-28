#pragma once
#include "Forge.hpp"
#include <chrono>

namespace forge {
struct ReplayBudget {
    int ms,frames;
};
constexpr ReplayBudget standard{6,24}, focused{36,1024}, quiet{60,2048}, repeated{80,4096};

// Pacing uses recorded simulation time, including variable-length steps.
// Repeated lead-ins still verify both hitboxes and the player mask every tick.
inline ReplayBudget replayBudget(bool turbo,Tape const& tape,Trial job,
                                 auto const& actions,int cursor,int tick){
    if(!turbo)return standard;
    if(tick+1>=int(tape.steps.size()))return focused;
    auto time=[&](int i){return tape.steps[i].time;};
    double now=time(tick+1);
    if(job.which>=0){
        int original=tape.inputs[job.which].tick;
        if(now+0.040<time(std::min(original,job.at)))return repeated;
        // A skipped press is absent from actions. Cover its original tick too.
        if(now<=time(std::max(original,job.at))+0.080)return focused;
    }
    if(cursor<int(actions.size()) && time(actions[cursor].tick)<=now+0.040)return focused;
    if(cursor>0 && now<=time(actions[cursor-1].tick)+0.040)return focused;
    return quiet;
}

// Only the time between redraws changes. Re-evaluate after each complete
// native frame so a long batch can end as soon as it reaches a tighter budget.
template<class Clock=std::chrono::steady_clock,class Next>
int replaySlice(Next&& next){
    const auto start=Clock::now();
    int count=0;
    ReplayBudget budget=standard;
    while(next(budget)){
        ++count;
        if(count>=budget.frames || Clock::now()-start>=std::chrono::milliseconds(budget.ms))break;
    }
    return count;
}
}
