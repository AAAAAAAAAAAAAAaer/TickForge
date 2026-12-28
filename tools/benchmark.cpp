// Build once per version against the same compiler and flags. One run per process.
#include "Forge.hpp"
#include "Correction.hpp"
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/resource.h>
using namespace forge;
using Clock = std::chrono::steady_clock;
static auto lastTime = Clock::now();
static double elapsed() {
    auto next = Clock::now();
    double ms = std::chrono::duration<double,std::milli>(next - lastTime).count();
    lastTime = next;
    return ms;
}
static long peak() {
    struct rusage u{};
    getrusage(RUSAGE_SELF, &u);
#ifdef __APPLE__
    return u.ru_maxrss;
#else
    return u.ru_maxrss * 1024L;
#endif
}
static Box player(float x, float y) {return {x-5, y-5, x+5, y+5};}
static uint64_t mix(uint64_t hash, uint32_t value){return (hash ^ value) * 1099511628211ULL;}
static int route(int n, int tps, bool dual) {
    Tape tape;
    elapsed();
    for (int i=0; i<n; ++i) {
        float x=60+float(312.*i/tps), y=120+float(312.*std::abs(i%(tps/2)-tps/4)/tps);
        tape.tick(1.f/tps);
#ifdef TF_COMPACT
        tape.sample(0,player(x,y));
        if(dual)tape.sample(1,player(x,600-y));
#else
        auto& s=tape.steps.back();
        s.mask=dual?3:1;
        s.pre[0]=s.post[0]=player(x,y);
        if(dual) s.pre[1]=s.post[1]=player(x,600-y);
#endif
        if(i>0 && i%(tps/10)==0) tape.inputs.push_back({i,1,true,bool((i/(tps/10))%2),true});
    }
    double capture=elapsed();
    int hz=tape.rate();
    double rate=elapsed();
    Guard guard;
    if (hz!=tps || !guard.protect(tape))return 2;
    double index=elapsed();
    Shape spike{.75f,1.5f,0,-.375f};
    Plan plan(spike,tps,.013f);
    plan.corridor(guard,tape);
    double planTime=elapsed();
    if (plan.overflow || plan.points.empty())return 3;
    uint64_t sig=14695981039346656037ULL;
    for (auto pt:plan.points) {
        sig=mix(mix(sig,std::bit_cast<uint32_t>(pt.x)),std::bit_cast<uint32_t>(pt.y));
        if(!guard.safe(spike.at(pt),.004f))return 4;
    }
    double validate=elapsed();
    int clear=0;
    for(int j=0;j<20000;++j) {
#ifdef TF_COMPACT
        auto box=tape.steps[(uint64_t(j)*178819)%n].primary;
#else
        auto box=tape.steps[(uint64_t(j)*178819)%n].post[0];
#endif
        clear+=guard.safe(spike.at({box.x(),box.y()+float((j*7)%31-15)}),fineGap);
    }
    double queries=elapsed();
    std::printf("{\"steps\":%d,\"rate\":%d,\"dual\":%d,\"spikes\":%lu,\"signature\":\"%016llx\",\"clear\":%d,"
      "\"capture_ms\":%.4f,\"rate_ms\":%.4f,\"index_ms\":%.4f,\"plan_ms\":%.4f,\"validate_ms\":%.4f,\"queries_ms\":%.4f,\"total_ms\":%.4f,\"rss_bytes\":%ld}\n",
      n,hz,int(dual),(unsigned long)plan.points.size(),(unsigned long long)sig,clear,capture,rate,index,planTime,validate,queries,
      capture+rate+index+planTime+validate,peak());
    return 0;
}
static int timingsCase() {
    std::vector<Event> raw;
    for(int i=0;i<50000;++i)raw.push_back({i*2+1,1,true,!(i%2),true});
    uint64_t sig=0;
    elapsed();
    for(int j=0;j<2500;++j) {
        int i=2*((j*733)%25000);
        int side=j%3-1;
        Trial job{i,raw[i].tick+side,side,1};
#ifdef TF_EVENT_VIEW
        EventSequence a(raw,job);
#else
        auto a=shifted(raw,job);
#endif
        sig=mix(sig,a.size());
        for(int k=std::max(0,i-2);k<std::min(i+8,int(a.size()));++k)
            sig=mix(sig,a[k].tick*2+a[k].down);
    }
    double prep=elapsed();
    std::printf("{\"signature\":\"%016llx\",\"prepare_ms\":%.4f,\"rss_bytes\":%ld}\n",(unsigned long long)sig,prep,peak());
    return 0;
}
static int corrections() {
    Guard g;
    for(int i=0;i<120000;++i){
        float x=1000+i*.00624f;
        g.add({x-5,x-5,x+5,x+5},true);
    }
    g.sealDense();
    Shape spike{.75f,1.5f,0,0};
    double distance=0;
    unsigned probes=0;
    elapsed();
    for(int i=0;i<128;++i) {
        float x=1050+i*4.5f;
        Spot p{x,x};
        auto a=closestClear(p,spike.at(p),g);
        if(a.result!=Correction::found || !g.safe(spike.at(a.position),fineGap))return 5;
        distance+=std::hypot(a.position.x-p.x,a.position.y-p.y);
        probes+=a.probes;
    }
    double repair=elapsed();
    std::printf("{\"distance\":%.6f,\"probes\":%u,\"repair_ms\":%.4f,\"rss_bytes\":%ld}\n",distance,probes,repair,peak());
    return 0;
}
int main(int argc,char** argv) {
    if(argc!=2)return 1;
    std::string kind=argv[1];
    if(kind=="short")return route(59100,6000,false);
    if(kind=="dense")return route(1000000,100000,false);
    if(kind=="dual")return route(120000,6000,true);
    if(kind=="long")return route(4800000,50000,false);
    if(kind=="events")return timingsCase();
    if(kind=="repair")return corrections();
    return 1;
}
