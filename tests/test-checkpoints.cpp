
#include "Resume.hpp"
#include <map>
#include <cassert>
#include <memory>
#include <iostream>
namespace geode {
template<class T> using Ref=T*;
namespace cast {template<class T,class U>T typeinfo_cast(U* u){return dynamic_cast<T>(u);}}
}
enum class GameObjectType{Solid,Hazard,Slope,Decoration,DualPortal,SoloPortal,Breakable,CollisionObject,
CustomRing,AnimatedHazard,Collectible,UserCoin,SecretCoin,TeleportOrb,TeleportPortal,Modifier,Portal};
struct GameObject{
    virtual ~GameObject()=default;
    bool m_isTrigger=false,m_isColorTrigger=false; int m_objectID=0;
    GameObjectType m_objectType=GameObjectType::Portal;
};
struct EnhancedGameObject:GameObject{bool m_activated{},m_activatedByPlayer1{},m_activatedByPlayer2{};};
struct Array{
    std::vector<GameObject*> v;
    unsigned count(){return v.size();}
    GameObject* objectAtIndex(int i){return v.at(i);}
};
struct Point {float x{},y{};};
struct PlayerCheckpoint{
    Point pos;
    static PlayerCheckpoint* create(){
        static std::vector<std::unique_ptr<PlayerCheckpoint>> v;
        return v.emplace_back(std::make_unique<PlayerCheckpoint>()).get();
    }
};
struct PlayerObject{
    Point m_position,render;std::map<int,bool> m_holdingButtons;
    double m_yVelocity{},m_lastJumpTime{},m_gravity{};
    float m_playerSpeedAC{},m_vehicleSize{},m_playerSpeed{},m_gravityMod{};
    bool m_stateRingJump{},m_isShip{},m_isBall{},m_isDart{},m_isRobot{},m_isSpider{},
         m_isSwing{},m_isBird{},m_isUpsideDown{},m_isSideways{},m_isOnGround{},m_isGoingLeft{},
         m_jumpBuffered{},m_wasJumpBuffered{},m_isDashing{},m_isPlatformer{},m_isOnSlope{},m_wasOnSlope{};
    Array* m_touchingRings=nullptr;
    void saveToCheckpoint(PlayerCheckpoint* c){c->pos=m_position;}
    void loadFromCheckpoint(PlayerCheckpoint* c){render=c->pos;}  // GD leaves physics at spawn
};
struct GJGameState{
    double m_levelTime{};unsigned m_currentProgress{};bool m_isDualMode{};
    std::vector<int> m_dynamicMoveActions,m_dynamicRotateActions,m_gameEventTriggers,
       m_stateObjects,m_activatedObjectIDs,m_gameObjectPhysics;
};
struct LevelEditorLayer{
    GJGameState m_gameState; PlayerObject* m_player1;Array* m_objects;
    struct Settings{bool m_twoPlayerMode=false;} *m_levelSettings=nullptr;
    double m_extraDelta{},m_timestamp{},m_timePlayed{};uint64_t m_randomSeed{},m_replayRandSeed{};
    int m_currentStep{},m_tickIndex{},m_clickIndex{},m_clicks{};bool m_jumping{};
    std::vector<int> m_queuedButtons;
};
#include "NativeResume.hpp"
using namespace tf;
int main(){
    LevelEditorLayer l;PlayerObject p;EnhancedGameObject portal;Array a{{&portal}};
    l.m_player1=&p;l.m_objects=&a;
    Tape tape;for(int i=0;i<500;++i)tape.tick(1.f/240);
    tape.inputs={{10},{415,1,true,false}};
    std::vector<Trial> jobs={{},{1,414,-1},{1,416,1},{}};
    NativeResume cache;
    cache.prepare(&l,tape,240,true,jobs);
    assert(cache.enabled);
    auto step=[&](int i){
        assert(cache.check(&l,i));
        l.m_gameState.m_currentProgress=i;l.m_gameState.m_levelTime+=1./240;
        if(i==10)p.m_holdingButtons[1]=true;
        if(i==415)p.m_holdingButtons[1]=false;
        p.m_position.x+=1;p.m_yVelocity+=.001;
        if(i==300)portal.m_activatedByPlayer1=true;
    };
    for(int i=0;i<500;++i){
        step(i);if(i%4==3)cache.capture(&l,{i,(i+1)/4, int(i>=10)+int(i>=415)});
    }
    Boundary b;
    assert(!cache.restore(&l,tape,{},tape.inputs,b));
    for(int k:{1,2,1}){
        portal.m_activatedByPlayer1=false;p.m_position={0,0};
        auto t=jobs[k];auto changed=shifted(tape.inputs,t);
        assert(cache.restore(&l,tape,t,changed,b));
        assert(p.m_position.x==b.tick+1 && p.m_position.x==p.render.x);
        assert(portal.m_activatedByPlayer1 && b.cursor==1 && p.m_holdingButtons[1]);
        for(int i=b.tick+1;i<=ResumePlan::branch(tape,t);++i)step(i);
        assert(cache.checkAt==-1);
    }
    assert(cache.restore(&l,tape,jobs[1],shifted(tape.inputs,jobs[1]),b));
    for(int i=b.tick+1;i<414;++i)step(i);
    p.m_holdingButtons[1]=false;assert(!cache.check(&l,414));
    cache.prepareRecording(&l,true);
    for(int i=0;i<410;++i)cache.capture(&l,{i,i+1,i<10?0:1});
    assert(cache.before(&l,tape,380,tape.inputs,b) && b.tick<=377 && b.tick>360);
    cache.prepareRecording(&l,true);
    for(int i=0;i<60000;++i)cache.capture(&l,{i,i+1,0});
    assert(cache.saved.size()<=768 && cache.plan.points.back().tick>59000);
    portal.m_isTrigger=true;cache.prepare(&l,tape,240,true,jobs);
    assert(!cache.enabled && cache.saved.empty());
    portal.m_isTrigger=false;cache.prepare(&l,tape,240,false,jobs);assert(!cache.enabled);
    cache.prepare(&l,tape,240,true,jobs);l.m_gameState.m_isDualMode=true;
    cache.capture(&l,{103,26,1});assert(!cache.enabled);
    std::cout<<"Restores, repeat use, changed hold, unsafe levels and disabled Turbo passed.\n";
}
