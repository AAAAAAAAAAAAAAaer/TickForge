#include "Timing.hpp"
#include <cassert>
#include <iostream>
#include <random>
using namespace forge;

// Intentionally simple reference: modify the entire list and stable-sort it.
static std::vector<Event> reference(std::vector<Event> in, Trial job){
    if(job.which<0)return in;
    auto a=in.at(job.which);
    if(job.side){
        for(auto& e:in)if(sameSlot(a,e))e.tick=job.at;
        std::stable_sort(in.begin(),in.end(),[](Event a,Event b){return a.tick<b.tick;});
        return in;
    }
    std::vector<Event> out;
    bool held=false;
    for(size_t j=0;j<in.size();++j){
        auto e=in[j];
        if(j>=size_t(job.which) && e.key==a.key && e.p1==a.p1){
            if(e.tick==a.tick){held=e.down;continue;}
            if(held){held=false;if(!e.down)continue;}
        }
        out.push_back(e);
    }
    return out;
}
int main(){
    std::mt19937 gen(1254);
    size_t cases=0;
    EventSequence view;
    for(int example=0;example<500;++example){
        std::vector<Event> in;
        int tick=10;
        int n=1+gen()%120;
        for(int i=0;i<n;++i){
            tick+=gen()%3;
            in.push_back({tick,1+int(gen()%3),bool(gen()%2),bool(gen()%2),bool(gen()%2)});
        }
        auto unchanged=in;
        for(int i=0;i<n;++i)for(int side : {-1,0,1}){
            Trial job{i,in[i].tick+side*int(1+gen()%9),side};
            view.reset(in,job);
            auto expected=reference(in,job);
            assert(expected.size()==view.size());
            for(size_t j=0;j<view.size();++j)assert(expected[j]==view[j]);
            ++cases;
        }
        view.reset(in);
        assert(view.size()==in.size());
        for(int j=0;j<n;++j)assert(view[j]==unchanged[j]);
        assert(in==unchanged);
    }
    std::cout<<cases<<" shifted and omitted input sequences match the reference.\n";

    Tape t;
    struct Row {Box pre[2],post[2];};
    std::vector<Row> ref;
    auto randomBox=[&](){
        float x=gen()%100000+1;
        return Box{x,50,x+20,70};
    };
    for(int i=0;i<30000;++i){
        if(i && gen()%5==0){
            int n=std::max(0,int(ref.size())-int(gen()%4));
            t.trim(n);ref.resize(n);
        }
        t.tick(1.f/240);
        Row r{};
        int first=gen()%2;
        for(int p:{first,1-first}){
            if(p && gen()%2)continue;
            if(gen()%3==0)t.sample(p,randomBox(),randomBox());
            r.post[p]=randomBox();r.pre[p]=gen()%3?r.post[p]:randomBox();
            t.sample(p,r.pre[p],r.post[p]);
        }
        ref.push_back(r);
    }
    assert(t.steps.size()==ref.size() && t.hasSecond());
    for(size_t i=0;i<ref.size();++i)for(int p:{0,1}){
        auto const& s=t.steps[i];
        assert(bool(s.mask&(1<<p))==ref[i].pre[p].valid());
        assert(t.before(s,p)==ref[i].pre[p]);
        assert(t.after(s,p)==ref[i].post[p]);
    }
    t.trim(-3);assert(t.steps.empty() && t.clock==0 && !t.hasSecond());
    Tape dual;
    dual.tick(1.f/240);dual.sample(0,{0,0,1,1});
    dual.tick(1.f/240);dual.sample(0,{0,0,1,1});dual.sample(1,{1,1,2,2});
    dual.sample(1,{2,2,3,3}); // Repeated sample of one step must not increment twice.
    assert(dual.hasSecond());
    dual.trim(1);assert(!dual.hasSecond() && dual.steps.size()==1);

    for(int i=0;i<50;++i)t.tick(1.f/60);
    for(int i=0;i<50;++i)t.tick(1.f/240);
    assert(t.rate()==60);
    t.tick(1.f/240);assert(t.rate()==240);
    assert(neighbor(t,-1,-1,240)==-1);
    std::cout<<"Compact tape matches full rectangles through capture, overwrite and trim.\n";
}
