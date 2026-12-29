#pragma once
#include "Timing.hpp"
#include "SpikeSettings.hpp"

namespace forge {
struct Spot {float x,y;};
struct Shape {
    float halfW,halfH,ox,oy;
    Box at(Spot p) const{
        return {p.x+ox-halfW,p.y+oy-halfH,p.x+ox+halfW,p.y+oy+halfH};
    }
};
inline int cell(float x){return int(std::floor(x/24.f));}
inline uint64_t id(int x,int y){return uint64_t(uint32_t(x))<<32 | uint32_t(y);}
struct Guard {
    std::deque<Box> boxes;
    std::vector<Box> large;
    // The same clearance query is used by the corridor, timing gates,
    // correction search and readback of the actual spawned object.
    Guard const* solids=nullptr;
    // Dense routes can put tens of thousands of rectangles in one cell.
    // Bound contiguous runs hierarchically, then test every rectangle in
    // an overlapping leaf. Only identical consecutive boxes are collapsed.
    std::vector<Box> bounds;
    unsigned indexed=0;
    static Box merge(Box a,Box b){
        return {std::min(a.l,b.l),std::min(a.b,b.b),std::max(a.r,b.r),std::max(a.t,b.t)};
    }
    Box indexRange(unsigned node,unsigned lo,unsigned hi){
        if(hi-lo<=32){
            Box b=boxes[lo];
            for(unsigned i=lo+1;i<hi;++i)b=merge(b,boxes[i]);
            return bounds[node]=b;
        }
        unsigned mid=lo+(hi-lo)/2;
        return bounds[node]=merge(indexRange(node*2,lo,mid),indexRange(node*2+1,mid,hi));
    }
    bool clearRange(Box a,float gap,unsigned node,unsigned lo,unsigned hi)const{
        if(!bounds[node].touches(a,gap))return true;
        if(hi-lo<=32){
            for(unsigned i=lo;i<hi;++i)if(boxes[i].touches(a,gap))return false;
            return true;
        }
        unsigned mid=lo+(hi-lo)/2;
        return clearRange(a,gap,node*2,lo,mid) && clearRange(a,gap,node*2+1,mid,hi);
    }
    // A high-TPS route puts hundreds of neighboring samples in each cell.
    // A chunk can only be skipped when its entire union bounds miss.
    struct Chunk {
        Box bounds;
        unsigned used=0;
        std::array<unsigned,32> indices;
        void push(unsigned i,Box b){
            if(!used)bounds=b;
            else bounds={std::min(bounds.l,b.l),std::min(bounds.b,b.b),
                         std::max(bounds.r,b.r),std::max(bounds.t,b.t)};
            indices[used++]=i;
        }
    };
    std::unordered_map<uint64_t,std::vector<Chunk>> cells;
    void add(Box a,bool dense=false){
        if(!a.valid())return;
        if(!boxes.empty() && boxes.back().same(a,0))return;
        unsigned n=unsigned(boxes.size());
        boxes.push_back(a);
        if(dense)return;
        for(int x=cell(a.l);x<=cell(a.r);++x)
          for(int y=cell(a.b);y<=cell(a.t);++y){
              auto& chunks=cells[id(x,y)];
              if(chunks.empty() || chunks.back().used==32)chunks.emplace_back();
              chunks.back().push(n,a);
          }
    }
    void addSolid(Box b){
        if(b.valid())add(b);
        else if(b.r>b.l && b.t>b.b)large.push_back(b);
    }
    bool safe(Box a,float gap=0)const{
        if(!a.valid() || !(gap>=0 && gap<=10000000.f) || (solids && !solids->safe(a,gap)))return false;
        for(auto& b:large)if(b.touches(a,gap))return false;
        if(indexed && !clearRange(a,gap,1,0,indexed))return false;
        if(cells.empty())return true;
        for(int x=cell(a.l-gap);x<=cell(a.r+gap);++x){
          for(int y=cell(a.b-gap);y<=cell(a.t+gap);++y){
            auto it=cells.find(id(x,y));
            if(it==cells.end())continue;
            for(auto const& chunk:it->second){
                if(!chunk.bounds.touches(a,gap))continue;
                for(unsigned i=0;i<chunk.used;++i)
                    if(boxes[chunk.indices[i]].touches(a,gap))return false;
            }
          }
        }
        return true;
    }
    // Return a witness, not merely a yes/no. The solver can then exclude
    // every translation that intersects this same rectangle in one split.
    Box const* findRange(Box a,float gap,unsigned node,unsigned lo,unsigned hi)const{
        if(!bounds[node].touches(a,gap))return nullptr;
        if(hi-lo<=32){
            for(unsigned i=lo;i<hi;i++)if(boxes[i].touches(a,gap))return &boxes[i];
            return nullptr;
        }
        unsigned mid=lo+(hi-lo)/2;
        auto depth=[&](Box b){return std::min({a.r-b.l,b.r-a.l,a.t-b.b,b.t-a.b});};
        bool right=depth(bounds[node*2+1])>depth(bounds[node*2]);
        auto l=[&](){return findRange(a,gap,node*2,lo,mid);};
        auto r=[&](){return findRange(a,gap,node*2+1,mid,hi);};
        if(auto w=right?r():l())return w;
        return right?l():r();
    }
    Box const* witness(Box a,float gap)const{
        if(solids)if(auto w=solids->witness(a,gap))return w;
        for(auto& q:large)if(q.touches(a,gap))return &q;
        if(indexed)if(auto w=findRange(a,gap,1,0,indexed))return w;
        if(!cells.empty())for(int x=cell(a.l-gap);x<=cell(a.r+gap);++x)
          for(int y=cell(a.b-gap);y<=cell(a.t+gap);++y){
            auto it=cells.find(id(x,y));if(it==cells.end())continue;
            for(auto& chunk:it->second)if(chunk.bounds.touches(a,gap))
                for(unsigned i=0;i<chunk.used;++i){
                    auto& q=boxes[chunk.indices[i]];if(q.touches(a,gap))return &q;
                }
          }
        return nullptr;
    }
    void sealDense(){
        if(boxes.empty())return;
        indexed=unsigned(boxes.size());
        bounds.resize(4*((indexed+31)/32));
        indexRange(1,0,indexed);
    }
    // Leave an entrance and exit, even if recording only a section.
    void extend(Box a,Box neighbor,bool tail) {
        float dx=a.x()-neighbor.x(),dy=a.y()-neighbor.y();
        if(std::abs(dx)+std::abs(dy)<.0001f) {dx=tail?1.f:-1.f;dy=0;}
        float s=1.f/std::max(std::abs(dx),std::abs(dy));
        for(int n=1;n<=42;n++)add({a.l+dx*s*n,a.b+dy*s*n,a.r+dx*s*n,a.t+dy*s*n});
    }
    // Faster than any normal fall, wave or dash. Only a teleport moves this far.
    static bool teleported(Box a,Box b,float dt){
        return std::max(std::abs(a.x()-b.x()),std::abs(a.y()-b.y()))>std::max(4.f,1500.f*dt);
    }
    // A spider click casts a beam, 8 units wide at full size, from the player to
    // the far surface. GD snaps the player onto the first hazard inside it, so a
    // spike there kills the original route without touching a recorded hitbox.
    static std::optional<Box> beam(Box a,Box b,float pad=0){
        float w=std::max(a.r-a.l,b.r-b.l),h=std::max(a.t-a.b,b.t-b.b);
        bool across=std::abs(a.x()-b.x())>std::abs(a.y()-b.y());
        // A teleport portal can move both axes. It casts no beam.
        if(across?std::abs(a.y()-b.y())>h:std::abs(a.x()-b.x())>w)return {};
        auto all=merge(a,b);
        float half=(across?h:w)*(4.f/30)+pad;
        // The click fires from the position before this step's movement.
        if(across){all.b=a.y()-half;all.t=a.y()+half;}
        else{all.l=a.x()-half;all.r=a.x()+half;}
        return all;
    }
    void addBeam(Box a,Box b){
        auto all=beam(a,b,.25f);
        if(!all)return;
        for(float x=all->l;x<all->r;x+=100)for(float y=all->b;y<all->t;y+=100)
            add({x,y,std::min(x+100,all->r),std::min(y+100,all->t)});
    }
    bool protect(Tape const& t,bool extendEnds=true){
        boxes.clear();cells.clear();bounds.clear();large.clear();indexed=0;
        const bool dense=t.steps.size()>=2048;
        if(t.steps.empty())return false;
        // Keep player tracks contiguous so a BVH leaf never spans the
        // gap between two distant players for every tick of a dual route.
        for(int p=0;p<1+int(t.hasSecond());++p)for(auto const& s:t.steps){
            if(!(s.mask&(1u<<p))){if(!p)return false;continue;}
            const auto& post=t.after(s,p);
            if(!post.valid())return false;
            if(s.extra){
                const auto& pre=t.before(s,p);
                if(!pre.valid())return false;
                if(pre!=post)add(pre,dense);
            }
            add(post,dense);
        }
        if(dense)sealDense();
        for(int p=0;p<1+int(t.hasSecond());++p){
            Box last{};
            for(auto const& s:t.steps){
                if(!(s.mask&(1u<<p))){last={};continue;}
                auto const& pre=t.before(s,p);auto const& post=t.after(s,p);
                // Clicks teleport before collision. Pads and orbs teleport during it.
                if(last.valid() && teleported(last,pre,s.dt))addBeam(last,pre);
                if(teleported(pre,post,s.dt))addBeam(pre,post);
                last=post;
            }
        }
        if(extendEnds && t.steps.size()>1) for(int p=0;p<2;p++){
            auto& first=t.steps.front();
            auto& last=t.steps.back();
            if(first.mask&(1<<p)) {
                auto q=t.before(first,p);
                if(t.steps[1].mask&(1<<p))q=t.before(t.steps[1],p);
                extend(t.before(first,p),q,false);
            }
            if(last.mask&(1<<p)){
                auto q=t.after(last,p);
                auto& prev=t.steps[t.steps.size()-2];
                if(prev.mask&(1<<p))q=t.after(prev,p);
                extend(t.after(last,p),q,true);
            }
        }
        return true;
    }
};
// Work in collision-center space. A player rectangle inflated by the
// measured half-size of the spike is forbidden to its center. The inner
// corners of the union matter most on diagonal and curved paths.
struct Plan {
    Shape shape;
    int tps;
    float gap,ratio;
    std::vector<Spot> points;
    std::unordered_map<uint64_t,std::vector<unsigned>> bins;
    bool overflow=false;
    static constexpr unsigned maxPoints=75000;
    Plan(Shape s,int rate,float clearance,int spacing=defaultSpacing):
        shape(s),tps(rate),gap(std::max(fineGap,clearance)),ratio(std::clamp(spacing,minSpacing,maxSpacing)/100.f){}
    // Bias the proposed face outwards by half a milligrid step. At large
    // world coordinates the next representable float can be much farther.
    // The complete route and the actual native hitbox are checked separately.
    float offset(float edge,float half,bool positive)const{
        float slack=std::max(.00051f,std::abs(edge)*std::numeric_limits<float>::epsilon());
        return positive ? edge+half+(gap+slack) : edge-half-(gap+slack);
    }
    static float rounded(float x){return float(std::round(double(x)*1000.)*.001);}
    bool add(Guard const& guard,float x,float y,float separation){
        Spot pos{rounded(x-shape.ox),rounded(y-shape.oy)};
        if(!(pos.x>=0 && pos.y>=0 && pos.y<=9999999.f && pos.x<=9999999.f))return false;
        int ix=cell(pos.x),iy=cell(pos.y);
        for(int u=ix-1;u<=ix+1;u++)for(int v=iy-1;v<=iy+1;v++){
            auto f=bins.find(id(u,v));
            if(f!=bins.end())for(auto k:f->second){
                auto old=points[k];
                float dx=pos.x-old.x,dy=pos.y-old.y;
                if(dx*dx+dy*dy<separation*separation)return false;
            }
        }
        if(!guard.safe(shape.at(pos),gap))return false;
        if(points.size()>=maxPoints){overflow=true;return false;}
        bins[id(ix,iy)].push_back(unsigned(points.size()));
        points.push_back(pos);
        return true;
    }
    void outline(Guard const& g,Box a,Box prev,Box next,float spacing){
        const float l=offset(a.l,shape.halfW,false),r=offset(a.r,shape.halfW,true);
        const float b=offset(a.b,shape.halfH,false),t=offset(a.t,shape.halfH,true);
        float dx=next.x()-prev.x(),dy=next.y()-prev.y();
        bool flat=std::abs(dy)<.0005f && std::abs(a.y()-prev.y())<.0005f;
        bool vert=std::abs(dx)<.0005f && std::abs(a.x()-prev.x())<.0005f;
        if(!vert || flat){
            // Favor the leading/trailing edge where a one-tick shift first protrudes.
            if(!flat){
                bool rising=dx*dy>0;
                // Keep a small overlap on the travel axis. A point outside
                // both faces misses a one-tick shift to the same X.
                float inset=gap+std::min(.18f,std::abs(dx)*.12f);
                add(g,rising?l+inset:r-inset,t,spacing);
                add(g,rising?r-inset:l+inset,b,spacing);
            }
            add(g,a.x(),t,spacing);
            add(g,a.x(),b,spacing);
        }
        if(!flat || vert){
            if(!vert && std::abs(dy)>std::abs(dx)){
                float inset=gap+std::min(.18f,std::abs(dy)*.12f);
                add(g,l,dx*dy>0?t-inset:b+inset,spacing);
                add(g,r,dx*dy>0?b+inset:t-inset,spacing);
            }
            add(g,l,a.y(),spacing);
            add(g,r,a.y(),spacing);
        }
        if(!flat && !vert){
            // Direction changes can expose the other pair of corners.
            if((a.y()-prev.y())*(next.y()-a.y())<=0 ||
              (a.x()-prev.x())*(next.x()-a.x())<=0){
                add(g,l,t,spacing);add(g,r,t,spacing);
                add(g,l,b,spacing);add(g,r,b,spacing);
            }
        }
    }
    // Distance between the edges of two actual spike boxes in units of
    // this player's width and height. A diagonal gap must satisfy both axes.
    void corridor(Guard const& guard,Tape const& tape){
        // Successive proposals on one side of a high-rate route usually
        // overlap the last accepted anchor. Cache only a rejection witness.
        // Acceptance still requires the complete grid and route checks.
        const float sx=2*shape.halfW,sy=2*shape.halfH;
        Spot recent[2]={{-1000,-1000},{-1000,-1000}};
        auto offer=[&](float x,float y,float width,float height,int track=-1){
            Spot pos{rounded(x-shape.ox),rounded(y-shape.oy)};
            if(!(pos.x>=0 && pos.y>=0 && pos.x<=9999999 && pos.y<=9999999) || overflow)return;
            auto blocked=[&](Spot q){
                float dx=std::max(0.f,std::abs(q.x-pos.x)-sx)/width;
                float dy=std::max(0.f,std::abs(q.y-pos.y)-sy)/height;
                return dx*dx+dy*dy<ratio*ratio;
            };
            if(track>=0 && blocked(recent[track]))return;
            int x1=cell(pos.x+width*ratio+sx),y1=cell(pos.y+height*ratio+sy);
            for(int u=cell(pos.x-width*ratio-sx);u<=x1;++u)
             for(int v=cell(pos.y-height*ratio-sy);v<=y1;++v){
                auto f=bins.find(id(u,v));if(f==bins.end())continue;
                for(auto k:f->second){
                    if(!blocked(points[k]))continue;
                    if(track>=0)recent[track]=points[k];
                    return;
                }
             }
            if(!guard.safe(shape.at(pos),gap))return;
            if(points.size()>=maxPoints){overflow=true;return;}
            bins[id(cell(pos.x),cell(pos.y))].push_back(unsigned(points.size()));
            points.push_back(pos);
            if(track>=0)recent[track]=pos;
        };
        // Exposed edges at a turn, teleport or size portal can bridge the two
        // corner tracks. Reject anything inside the route.
        auto ring=[&](Box v){
            float w=v.r-v.l,h=v.t-v.b;
            float l=offset(v.l,shape.halfW,false),r=offset(v.r,shape.halfW,true);
            float b=offset(v.b,shape.halfH,false),top=offset(v.t,shape.halfH,true);
            for(int j=0;j<=32;j++){
                float f=j/32.f,x=std::lerp(l,r,f),y=std::lerp(b,top,f);
                offer(x,b,w,h);offer(x,top,w,h);
                offer(l,y,w,h);offer(r,y,w,h);
            }
        };
        for(int p=0;p<1+int(tape.hasSecond());++p){
            Box last{};
            int previousX=0,previousY=0;
            for(size_t i=0;i<tape.steps.size() && !overflow;++i){
                auto const& step=tape.steps[i];
                if(!(step.mask&(1<<p))){last={};previousX=previousY=0;continue;}
                Box a=tape.after(step,p);
                float w=a.r-a.l,h=a.t-a.b;
                float dx=a.x()-last.x(),dy=a.y()-last.y();
                if(a==last)continue;
                float stride=std::max(.02f,.04f*std::min(w,h));
                // A conservative fast path for the usual single proposal.
                float distance=std::abs(dx)+std::abs(dy)<stride*.99f?
                    std::max(std::abs(dx),std::abs(dy)):std::hypot(dx,dy);
                bool reset=!last.valid() || distance>std::max(16.f,2*std::max(w,h)) ||
                    std::abs(w-(last.r-last.l))>.05f || std::abs(h-(last.t-last.b))>.05f;
                bool jump=last.valid() && Guard::teleported(last,a,step.dt);
                if(jump)ring(last);
                reset=reset || jump;
                if(reset){
                    last=a;distance=0;dx=dy=0;
                    if(i+1<tape.steps.size() && (tape.steps[i+1].mask&(1<<p))){
                        auto b=tape.after(tape.steps[i+1],p);dx=b.x()-a.x();dy=b.y()-a.y();
                    }
                }else if(distance==0)continue;
                auto direction=[](float d){return int(d>.0001f)-int(d<-.0001f);};
                int vx=direction(dx),vy=direction(dy);
                bool turn=reset || vx!=previousX || vy!=previousY;
                previousX=vx;previousY=vy;
                // Fine sampling limits spacing error even on low-TPS recordings.
                int count=distance<=stride?1:int(std::ceil(distance/stride));
                for(int k=1;k<=count;++k){
                    Box v=a;
                    if(k<count){
                        float t=float(k)/count;
                        v={std::lerp(last.l,a.l,t),std::lerp(last.b,a.b,t),
                           std::lerp(last.r,a.r,t),std::lerp(last.t,a.t,t)};
                    }
                    float l=offset(v.l,shape.halfW,false),r=offset(v.r,shape.halfW,true);
                    float b=offset(v.b,shape.halfH,false),top=offset(v.t,shape.halfH,true);
                    if(!vy){
                        offer((l+r)*.5f,top,w,h,0);offer((l+r)*.5f,b,w,h,1);
                    }else if(!vx){
                        offer(l,(top+b)*.5f,w,h,0);offer(r,(top+b)*.5f,w,h,1);
                    }else{
                        offer(vx==vy?l:r,top,w,h,0);offer(vx==vy?r:l,b,w,h,1);
                    }
                    if(turn && k==1)ring(v);
                }
                last=a;
            }
        }
    }
    void build(Guard const& g,Tape const& tape){
        const auto& v=tape.steps;
        auto n=int(v.size());
        std::vector<bool> critical(n);
        for(auto e:tape.inputs){
            if(e.tick<0 || e.tick>=n)continue;
            auto radius=std::max(.048,1.5/tps);
            for(int i=e.tick;i<n && v[i].time-v[e.tick].time<=radius;++i)critical[i]=true;
            for(int i=e.tick-1;i>=0 && v[e.tick].time-v[i].time<=radius;--i)critical[i]=true;
        }
        for(int p=0;p<2;p++){
            double due=-1;
            for(int i=0;i<n && !overflow;++i){
                if(!(v[i].mask&(1<<p))) {due=-1;continue;}
                auto a=tape.after(v[i],p);
                bool start=i==0 || !(v[i-1].mask&(1<<p));
                bool end=i+1==n || !(v[i+1].mask&(1<<p));
                Box prev=start?a:tape.after(v[i-1],p),next=end?a:tape.after(v[i+1],p);
                float dx=a.x()-prev.x(),dy=a.y()-prev.y();
                float ax=next.x()-a.x(),ay=next.y()-a.y();
                bool turn=dx*ax<0 || dy*ay<0 || (dy==0)!=(ay==0) || (dx==0)!=(ax==0);
                bool dense=critical[i] || turn || start || end;
                if(!dense && v[i].time+1e-7<due && std::abs(dx)+std::abs(dy)<4)continue;
                if(due<0) due=v[i].time;
                if(v[i].time+1e-7>=due)due+=std::max(1.,std::floor((v[i].time-due)*tps+1.00001))/tps;
                bool slope=std::abs(dy)+std::abs(ay)>.0005f && std::abs(dx)+std::abs(ax)>.0005f;
                float spacing=dense?.16f:(slope?std::clamp(175.f/tps,.22f,3.5f):3.2f);
                outline(g,a,prev,next,spacing);
                if(!tape.before(v[i],p).same(a,.005f))outline(g,tape.before(v[i],p),prev,next,spacing);
            }
        }
    }
};

// A shift can expose a sliver of space that the main outline missed.
// Only real post-collision positions suggest gates. A position before
// floor resolution alone doesn't mean a hazard could hit the player.
inline std::optional<Spot> separatingGate(Guard const& g,Shape shape,Box alt,float clearance){
    if(!alt.valid())return {};
    for(float penetration:{.22f,.07f,.018f}){
        float l=alt.l-shape.halfW+penetration, r=alt.r+shape.halfW-penetration;
        float b=alt.b-shape.halfH+penetration, t=alt.t+shape.halfH-penetration;
        for(float x:{l,r,alt.x(),(l+alt.x())*.5f,(r+alt.x())*.5f}){
            for(float y:{b,t,alt.y(),(b+alt.y())*.5f,(t+alt.y())*.5f}){
                Spot p{Plan::rounded(x-shape.ox),Plan::rounded(y-shape.oy)};
                if(p.x<0 || p.y<0 || p.x>9999999 || p.y>9999999)continue;
                Box object=shape.at(p);
                if(object.touches(alt,-.006f) && g.safe(object,clearance))return p;
            }
        }
    }
    return {};
}

// Catch a mistimed spider click in mid-air, on the strip its beam covers and
// the recorded beam does not. Works even where the path overlaps itself.
inline std::optional<Spot> beamGate(Guard const& g,Shape shape,Box beam,float clearance){
    bool across=beam.r-beam.l>beam.t-beam.b;
    for(float at:{.5f,.35f,.65f,.2f,.8f})for(float depth:{.8f,.4f,.15f,.04f})for(int side:{-1,1}){
        float x=across?std::lerp(beam.l,beam.r,at):side<0?beam.l-shape.halfW+depth:beam.r+shape.halfW-depth;
        float y=!across?std::lerp(beam.b,beam.t,at):side<0?beam.b-shape.halfH+depth:beam.t+shape.halfH-depth;
        Spot p{Plan::rounded(x-shape.ox),Plan::rounded(y-shape.oy)};
        if(p.x<0 || p.y<0 || p.x>9999999 || p.y>9999999)continue;
        auto object=shape.at(p);
        if(object.touches(beam,-.006f) && g.safe(object,clearance))return p;
    }
    return {};
}

// Keep early divergences and a bounded, progressively thinned sample of
// later ones. At 999999 TPS the first 160 ticks cover only 0.16 ms.
struct GatePool {
    std::array<Box,416> boxes;
    unsigned count=0, stride=1, later=0;
    Box peak{};
    float distance=0;
    std::vector<Box> beams;
    void reset(){count=later=0;stride=1;distance=0;beams.clear();}
    void observe(Box actual,Box ref,bool fine){
        if(!fine && count>=160)return;
        if(fine){
            float change=std::max({std::abs(actual.l-ref.l),std::abs(actual.r-ref.r),
                                   std::abs(actual.b-ref.b),std::abs(actual.t-ref.t)});
            if(change>distance){distance=change;peak=actual;}
            if(count>=160){
                auto index=later++;
                if(index%stride)return;
                if(count==boxes.size()){
                    for(unsigned i=0;i<128;++i)boxes[160+i]=boxes[160+i*2];
                    count=288;stride*=2;
                    if(index%stride)return;
                }
            }
        }
        boxes[count++]=actual;
    }
};
// Use editor-grid positions. Try both faces and all corners of the shifted
// hitbox. A candidate must penetrate the shifted route AND clear the whole
// unmodified route. The actual spawned object gets checked again in GD.
inline std::optional<Spot> fineGate(Guard const& g,Shape shape,Box alt,float minimum=fineGap){
    if(!alt.valid())return {};
    for(float depth:{.008f,.003f,.001f,.0004f,.0001f,.00004f}){
        float l=alt.l-shape.halfW+depth,r=alt.r+shape.halfW-depth;
        float b=alt.b-shape.halfH+depth,t=alt.t+shape.halfH-depth;
        for(float x:{l,r,alt.x()})for(float y:{b,t,alt.y()}){
            Spot p{Plan::rounded(x-shape.ox),Plan::rounded(y-shape.oy)};
            if(p.x<0 || p.y<0 || p.x>9999999 || p.y>9999999)continue;
            Box object=shape.at(p);
            if(object.touches(alt,-fineGap) && g.safe(object,minimum))return p;
        }
    }
    return {};
}

}
