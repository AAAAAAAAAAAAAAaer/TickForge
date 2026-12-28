#pragma once
#include "Forge.hpp"
#include <queue>
#include <unordered_set>

namespace forge {
// Each row is one physically replayed variation of one input. A spike can
// cover multiple rows. A variation the level already kills needs no spike.
struct Coverage {
    std::vector<std::vector<unsigned>> hits;
    std::vector<bool> keep;
    void solve(unsigned n){
        keep.assign(n,false);
        std::vector<std::vector<unsigned>> covers(n);
        std::vector<unsigned> degree(n);
        for(unsigned i=0;i<hits.size();++i){
            auto& row=hits[i];
            std::sort(row.begin(),row.end());
            row.erase(std::unique(row.begin(),row.end()),row.end());
            for(unsigned k:row){
                covers.at(k).push_back(i);
                ++degree[k];
            }
        }
        // Prefer broad coverage and break ties by insertion order.
        using Score=std::pair<unsigned,unsigned>;
        std::priority_queue<Score> heap;
        for(unsigned k=0;k<n;++k)if(degree[k])heap.emplace(degree[k],n-k);
        std::vector<unsigned> order,counts(hits.size());
        // A sole candidate must be kept even if another spike has a higher
        // score. Remove all its satisfied rows before breaking any ties.
        for(auto const& row:hits)if(row.size()==1 && !keep[row.front()]){
            auto k=row.front();
            keep[k]=true;order.push_back(k);
            for(auto i:covers[k])if(!counts[i]++)
                for(auto j:hits[i])--degree[j];
        }
        while(!heap.empty()){
            auto [score,rank]=heap.top();heap.pop();
            unsigned k=n-rank;
            if(score!=degree[k]){
                if(degree[k])heap.emplace(degree[k],rank);
                continue;
            }
            keep[k]=true;order.push_back(k);
            for(auto i:covers[k])if(!counts[i]++)
                for(auto j:hits[i])--degree[j];
        }
        // Remove any pick whose last unique row became covered later.
        for(auto it=order.rbegin();it!=order.rend();++it){
            auto k=*it;
            if(std::all_of(covers[k].begin(),covers[k].end(),[&](auto i){return counts[i]>1;})){
                keep[k]=false;
                for(auto i:covers[k])--counts[i];
            }
        }
    }
    int size()const{return int(std::count(keep.begin(),keep.end(),true));}
};

// Spatial index for testing a whole saved group against a shifted route.
// No overlap with an undisturbed player can be a useful contact.
struct Contacts {
    std::vector<Box> boxes;
    std::unordered_map<uint64_t,std::vector<unsigned>> bins;
    std::vector<int> last;
    void add(Box r){
        unsigned n=unsigned(boxes.size());
        boxes.push_back(r);last.push_back(-1);
        for(int x=cell(r.l);x<=cell(r.r);++x)for(int y=cell(r.b);y<=cell(r.t);++y)
            bins[id(x,y)].push_back(n);
    }
    void sample(Box a,int trial,std::vector<unsigned>& row){
        if(!a.valid() || row.size()>=256)return;
        for(int x=cell(a.l);x<=cell(a.r);++x)for(int y=cell(a.b);y<=cell(a.t);++y){
            auto at=bins.find(id(x,y));if(at==bins.end())continue;
            for(unsigned k:at->second)if(last[k]!=trial && boxes[k].touches(a)){
                last[k]=trial;row.push_back(k);
                if(row.size()>=256)return;
            }
        }
    }
};

enum class Pass {normal,reference,scan,verify};
struct Reduction {
    Pass pass=Pass::normal;
    bool existing=false;
    bool masked=false;
    Coverage cover;
    Contacts index;
    std::vector<bool> required,natural;
    std::vector<std::vector<Box>> samples;
    std::vector<Spot> options;
    std::vector<int> lastSample;
    void start(int n,bool old){
        existing=old;pass=old?Pass::reference:Pass::scan;
        required.assign(n,false);natural.assign(n,false);
        cover.hits.resize(n);samples.resize(n);lastSample.assign(n,-1000000);
    }
    bool suppress(unsigned k)const{
        return pass==Pass::scan || (pass==Pass::verify && !cover.keep.at(k));
    }
    void observe(int i,int tick,int tps,Box player,Shape shape,Guard const* route,float minimum=.012f){
        if(pass!=Pass::scan || !player.valid())return;
        if(existing){
            if(required[i])index.sample(player,i,cover.hits[i]);
            return;
        }
        // Keep representative post-collision samples. These are candidate
        // locations only. The verify pass runs the actual editor with spikes.
        if(!route || samples[i].size()>=40 || tick-lastSample[i]<std::max(1,tps/400))return;
        lastSample[i]=tick;
        if(auto p=separatingGate(*route,shape,player,minimum)){
            samples[i].push_back(player);
            if(samples[i].size()<=12){
                options.push_back(*p);
                index.add(shape.at(*p));
            }
        }
    }
    bool plan(){
        for(int i=0;i<int(cover.hits.size());++i){
            auto& row=cover.hits[i];
            if(natural[i] || (existing && !required[i])){row.clear();continue;}
            for(auto const& a:samples[i])index.sample(a,i,row);
            if(existing && row.empty())return false;
        }
        cover.solve(unsigned(index.boxes.size()));
        return true;
    }
};
}
