#include "Fixture.hpp"
using namespace forge;

int main(){
    assert(parseMargin("0")==0 && parseMargin(".001")==1 && parseMargin("0.013")==13);
    assert(parseMargin("1.2")==1200 && parseMargin("30.000")==30000);
    for(auto s:{"", ".", "-1", "1.2.3", "NaN", "1e0", "1,01", "30.001","1234567890",".0001"})
        assert(!parseMargin(s));
    for(int i=0;i<=maxMargin;++i)assert(marginFromSetting(i/1000.)==i);
    assert(marginFromSetting(NAN)==defaultMargin);
    assert(marginDistance(0)>0);
    for(int margin:{0,1,13,50,1000,5000,30000}){
        sim::Session s;
        s.spikeMargin=margin;s.tps=240;
        for(int i=0;i<1200;++i){
            s.tape.tick(1.f/240.f);
            float x=200+i*.75f;
            s.tape.sample(0,{x-5,195,x+5,205});
            s.tape.sample(1,{x-9,391,x+9,409});
        }
        Guard guard;assert(guard.protect(s.tape));
        assert(s.build() && s.placed>150);
        float nearest=1000.f;
        for(auto node:s.batch->m_objects->items){
            auto object=static_cast<tf::GameObject*>(node);
            if(object->m_objectID!=8)continue;
            auto b=tf::rect(object);
            assert(guard.safe(b,s.clearance()));
            if(b.x()>240 && b.x()<1050 && b.b>205 && b.b<250)
                nearest=std::min(nearest,b.b-205);
        }
        assert(nearest>=margin/1000.f && nearest<margin/1000.f+.003f);
        s.suggestion=Spot{350,205};assert(!s.tighten());
        Plan narrow(s.shape,240,s.clearance(),35);
        narrow.corridor(guard,s.tape);
        assert(narrow.points.size()>1.5f*s.placed);
        for(auto q:narrow.points)assert(guard.safe(s.shape.at(q),s.clearance()));
        std::cout<<margin<<" / 1000: "<<s.placed<<" spike readbacks, nearest "<<nearest<<"\n";
    }
    // No timing gate may violate the user clearance.
    Shape shape{1,1,0,0};Guard g;g.add({0,0,10,10});
    Box alt{0,0,10,10.01f};
    assert(fineGate(g,shape,alt));
    assert(!fineGate(g,shape,alt,marginDistance(13)));
    // Near the level limit, a milligrid step can round away entirely.
    Tape t;for(int i=0;i<700;++i){
        t.tick(1.f/240);t.sample(0,{1000000,200.f+i,1000020,210.f+i});
    }
    Guard far;assert(far.protect(t));
    Plan p(shape,240,.013f);p.corridor(far,t);assert(p.points.size()>70);
    for(auto q:p.points)assert(far.safe(shape.at(q),.013f));
}
