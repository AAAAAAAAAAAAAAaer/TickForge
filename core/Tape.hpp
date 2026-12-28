#pragma once
// Exact native physics data. Independent of the editor and the renderer.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <deque>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace forge {
inline constexpr int maxTPS=999999;
inline constexpr size_t maxSteps=16000000;
inline constexpr size_t maxFrames=16000000;
inline constexpr size_t maxInputs=400000;
inline constexpr size_t maxQueuedButtons=2000000;
inline bool fineTiming(int tps){return tps>=100000;}

struct Box {
    float l=0,b=0,r=0,t=0;
    bool operator==(Box const&) const = default;
    float x() const {return l+(r-l)*.5f;}
    float y() const {return b+(t-b)*.5f;}
    bool valid() const {
        return l>=-10000000.f && b>=-10000000.f && r<=10000000.f && t<=10000000.f
            && r>l && t>b && r-l<128 && t-b<128;
    }
    bool touches(Box const& q,float gap=0)const{
        return l<=q.r+gap && b<=q.t+gap && r>=q.l-gap && t>=q.b-gap;
    }
    bool same(Box const& q,float eps=.001f) const {
        return std::abs(l-q.l)<=eps && std::abs(r-q.r)<=eps &&
               std::abs(b-q.b)<=eps && std::abs(t-q.t)<=eps;
    }
};

// Most ticks have one player whose hitbox did not change during collision
// resolution. Store this case inline. A one-based index refers to additional
// rectangles only when a second player or a different pre-hitbox exists.
struct Step {
    double time=0;
    float dt=0;
    uint32_t mask:2=0;
    uint32_t extra:30=0;
    Box primary{};
};
static_assert(sizeof(Step)==32);
struct Event {
    int tick=0,key=1;
    bool p1=true,down=true,direct=false;
    bool operator==(Event const&) const = default;
};
// A layer input can call both player methods, and a single Eclipse input
// can call both players in mirrored dual. Never filter by tick alone, since
// a legitimate release followed by a press can occur on the same step.
struct InputScope {
    int layerDepth=0,playerDepth=0,queueDepth=0;
    struct Call {
        int& depth;
        explicit Call(int& depth):depth(depth){++depth;}
        ~Call(){--depth;}
        Call(Call const&)=delete;
        Call& operator=(Call const&)=delete;
    };
    bool capturePlayer(bool commands,bool first,bool twoPlayer)const{
        return (commands || queueDepth>0) && !layerDepth && !playerDepth && (first || twoPlayer);
    }
};

struct Tape {
    std::deque<Step> steps;
    std::vector<Event> inputs;
    std::vector<float> frames;
    // Last complete physics tick in each native editor update, including
    // repeated entries on display frames with no physics tick.
    std::vector<int> frameEnds;
    double clock=0;

private:
    // For mask 1 an extra stores P1 before collision. For a dual step the
    // contiguous triple is P1 before, P2 before, P2 after. Only the current
    // step can receive new samples, so upgrading a step never moves its data.
    std::deque<Box> details;
    size_t dualSteps=0;

public:
    bool hasSecond() const {return dualSteps!=0;}
    Box const& before(Step const& s,int player)const{
        if(!player)return s.extra?details[s.extra-1]:s.primary;
        return s.mask&2 ? details[s.extra] : emptyBox;
    }
    Box const& after(Step const& s,int player)const{
        if(!player)return s.primary;
        return s.mask&2 ? details[s.extra+1] : emptyBox;
    }
    void sample(int player,Box pre,Box post){
        auto& s=steps.back();
        if(!player){
            s.primary=post;
            s.mask|=1;
            if(s.extra)details[s.extra-1]=pre;
            else if(pre!=post){
                details.push_back(pre);
                s.extra=uint32_t(details.size());
            }
            return;
        }
        if(!(s.mask&2)){
            ++dualSteps;
            if(!s.extra){
                details.push_back(s.primary);
                s.extra=uint32_t(details.size());
            }
            details.push_back(pre);
            details.push_back(post);
            s.mask|=2;
        }else{
            details[s.extra]=pre;
            details[s.extra+1]=post;
        }
    }
    void sample(int p,Box both){sample(p,both,both);}
    int presses()const{
        return int(std::count_if(inputs.begin(),inputs.end(),[](auto a){return a.down;}));
    }
    void tick(float dt) {
        steps.push_back({clock,dt});
        clock+=dt;
    }
    void trim(int count){
        count=std::clamp(count,0,int(steps.size()));
        while(steps.size()>size_t(count)){
            auto& s=steps.back();
            if(s.mask&2)--dualSteps;
            if(s.extra)details.resize(s.extra-1);
            steps.pop_back();
        }
        for(auto it=frameEnds.rbegin();it!=frameEnds.rend() && *it>=count;++it)*it=count-1;
        std::erase_if(inputs,[&](auto e){return e.tick>=count;});
        clock=count ? steps.back().time+steps.back().dt : 0;
    }
    int rate()const{
        if(steps.empty())return 0;
        auto hz=[](float dt){
            return std::isfinite(dt) && dt>0 ? int(std::round(1./std::max(.0000001,double(dt)))):0;
        };
        // A strict majority is the exact median even with variable substeps.
        const auto first=steps.front().dt;
        size_t same=0;
        for(auto const& s:steps)if(s.dt==first && ++same>steps.size()/2)return hz(first);
        std::vector<float> lengths;
        lengths.reserve(steps.size());
        for(auto const& s:steps)lengths.push_back(s.dt);
        auto m=lengths.begin()+lengths.size()/2;
        std::nth_element(lengths.begin(),m,lengths.end());
        return hz(*m);
    }
private:
    static constexpr Box emptyBox{};
};
}
