#include "Forge.hpp"
#include <cassert>
using namespace forge;
int main(){
    Tape t;for(int i=0;i<30;i++)t.tick(1.f/50000);
    t.inputs={{1,1,true,false},{8},{8,1,true,false},{8,1,false,true},{8},
        {8,1,true,false},{8,2,true,true},{8},{11,1,true,false},{14}};
    auto g=timings(t.inputs);
    assert(g.size()==6 && g[1].event==1 && g[1].clicks==3 && g[2].clicks==1 && g[3].clicks==1);
    for(int d:{-1,1}){
        assert(neighbor(t,1,d,50000,true)==8+d);
        assert(neighbor(t,1,d,49999,true)==-1);
        // 83.33 steps round down to 83. 13.89 steps are too coarse to round.
        Tape fine;for(int i=0;i<400;++i)fine.tick(1.f/20000);
        fine.inputs={{200}};
        assert(neighbor(fine,0,d,240)==200+83*d && neighbor(fine,0,d,1440)==-1);
        fine.inputs={{d<0?60:350}};assert(neighbor(fine,0,d,240)==-1);
        auto v=shifted(t.inputs,{1,8+d,d});
        std::vector<int> seq;
        for(auto e:v){
            if(e.tick==8+d)seq.push_back(e.down?1:-1);
            if(e.tick==8)assert(!e.p1 || e.key==2);
        }
        assert(seq==std::vector<int>({1,-1,1,-1,1}));
    }
    auto omit=shifted(t.inputs,{1,8,0});
    assert(omit.size()==4 && omit[0].tick==1 && !omit[1].p1 && omit[2].key==2 && omit[3].tick==14);
    t.inputs={{4},{8,1,true,false},{8},{8,1,true,false},{9}};
    assert(timings(t.inputs)[1].event==2 && timings(t.inputs)[1].clicks==1);
    assert(neighbor(t,2,1,50000,true)==-1);
    auto skip=shifted(t.inputs,{2,8,0});
    assert(skip.size()==3 && !skip[1].down && skip[2].tick==9);
}
