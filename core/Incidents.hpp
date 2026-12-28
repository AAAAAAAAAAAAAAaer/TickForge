#pragma once
#include "Tape.hpp"

namespace forge {
// Lifetime-independent diagnostics. No retained game pointers and no editor
// objects have to be deleted to remove a marker.
struct Physics {
    float x=0,y=0,angle=0,speed=0,size=1;
    double vx=0,vy=0,gravity=0;
    const char* mode="Unknown";
    bool flipped=false,grounded=false,dual=false,sideways=false;
};
struct Incident {
    int first,last,player,uid,type;
    Physics state;
    Box obstacle;
    bool generated=false;
};
struct Incidents {
    std::vector<Incident> rows;
    std::unordered_map<uint64_t,size_t> latest;
    static constexpr unsigned limit=100000;
    void clear(){rows.clear();latest.clear();}
    bool add(int at,int player,int uid,int type,Physics state,Box box,bool generated){
        uint64_t key=(uint64_t(uint32_t(uid))<<1)|unsigned(player);
        auto it=latest.find(key);
        if(it!=latest.end()){
            auto& last=rows[it->second];
            if(last.first<=at && at<=last.last+1){
                last.last=std::max(last.last,at);return true;
            }
        }
        if(rows.size()>=limit)return false;
        latest[key]=rows.size();
        rows.push_back({at,at,player,uid,type,state,box,generated});
        return true;
    }
    void remove(size_t i){
        if(i>=rows.size())return;
        rows.erase(rows.begin()+i);latest.clear();
    }
};
}
