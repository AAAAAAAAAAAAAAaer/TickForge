#include "Resume.hpp"
#include <cassert>
#include <iostream>
#include <random>
using namespace forge;
struct State {
    int tick=-1,frame=0,cursor=0,height=0,presses=0;
    bool held=false;
    void advance(int end,std::vector<Event> const& inputs) {
        ++frame;
        while(tick<end){
            ++tick;
            while(cursor<int(inputs.size()) && inputs[cursor].tick==tick){
                held=inputs[cursor++].down;presses+=held;
            }
            height+=held?1:-1;
        }
    }
    bool operator==(State const&)const=default;
};
void test(int rate,int n,int inputs){
    Tape t;
    for(int i=0;i<n;++i)t.tick(1.f/rate);
    std::mt19937 rng(497);
    for(int i=0;i<inputs;++i){
        int k=(i+1)*int64_t(n)/(inputs+1);
        t.inputs.push_back({k,1,true,true,true});
        if(i%3==0){
            t.inputs.push_back({k,1,true,false,true});
            t.inputs.push_back({k,1,true,true,true});
        }
        t.inputs.push_back({k+3,1,true,false,true});
    }
    std::vector<int> ends;
    for(int i=0;i<n;){
        i+=1+rng()%std::max(1,rate/50);
        ends.push_back(std::min(i,n)-1);
    }
    State ref;
    std::vector<State> saved;
    std::vector<State> original;
    ResumePlan plan;plan.reset(t,rate);
    for(int end:ends){
        ref.advance(end,t.inputs);
        original.push_back(ref);
        if(plan.due(end)){
            plan.add({end,ref.frame,ref.cursor});
            saved.push_back(ref);
        }
    }
    assert(plan.points.size()<=ResumePlan::limit);
    assert(plan.pick(t,{},t.inputs)<0);
    uint64_t total=0,reused=0;
    for(auto [i,clicks]:timings(t.inputs)){
        for(int side:{-1,0,1}){
            if(!side && !clicks)continue;
            Trial job{i,t.inputs[i].tick+side,side,clicks};
            auto a=shifted(t.inputs,job);
            int first=ResumePlan::branch(t,job);
            total+=first;
            int j=plan.pick(t,job,a);
            if(j<0)continue;
            State s=saved[j];auto b=plan.points[j];
            assert(s.tick<=first-3 && b.frame==s.frame && b.cursor==s.cursor);
            assert(size_t(j+1)==saved.size() || saved[j+1].tick>first-3);
            reused+=s.tick+1;
            while(s.frame<int(ends.size()) && ends[s.frame]<first){
                s.advance(ends[s.frame],a);
                assert(s==original[s.frame-1]);
            }
            State expected=s.frame?original[s.frame-1]:State{};
            expected.advance(ends[s.frame],a);
            s.advance(ends[s.frame],a);
            assert(s==expected);
            if(rate==240){
                State cold;
                for(int k:ends)cold.advance(k,a);
                while(s.frame<int(ends.size()))s.advance(ends[s.frame],a);
                assert(s==cold);
            }
        }
    }
    assert(reused>total*0.95);
    plan.reset(t,rate);assert(plan.points.empty());
    std::cout<<rate<<" TPS / "<<inputs<<" windows / "<<saved.size()<<" checkpoints / "
             <<reused<<" of "<<total<<" lead-in steps reused"<<std::endl;
}
int main(){test(240,2400,100);test(50000,4741500,807);}
