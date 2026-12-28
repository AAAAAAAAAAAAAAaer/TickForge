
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
struct Point {float x{},y{};};
struct GameObject{
    int m_uniqueID=1,m_groupCount=0;
    std::array<short,10>* m_groups=nullptr;
    bool m_isActivated{},m_isDisabled{},m_isDisabled2{},m_isGroupDisabled{},m_isGroupDisabledTemp{},m_hasGroupParent{},m_hasAreaParent{};
    double m_positionX{},m_positionY{};
    float m_positionXOffset{},m_positionYOffset{},m_rotationXOffset{},m_rotationYOffset{},m_scaleXOffset{},m_scaleYOffset{},m_scaleX{},m_scaleY{};
    float getRotationX(){return 0;}float getRotationY(){return 0;}
    Point m_lastPosition{};

    virtual ~GameObject()=default;
    bool m_isTrigger=false,m_isColorTrigger=false; int m_objectID=0;
    GameObjectType m_objectType=GameObjectType::Portal;
};
struct EnhancedGameObject:GameObject{bool m_hasCustomAnimation{},m_hasCustomRotation{};bool m_activated{},m_activatedByPlayer1{},m_activatedByPlayer2{};};
struct EffectGameObject:EnhancedGameObject{int m_targetGroupID=1;};
struct EffectManagerState{int trigger{};};
struct Manager{
    int trigger=0;
    void saveToState(EffectManagerState& state){state.trigger=trigger;}
    void loadFromState(EffectManagerState& state){trigger=state.trigger;state.trigger=-1;}
};
struct Array{
    std::vector<GameObject*> v;
    unsigned count(){return v.size();}
    GameObject* objectAtIndex(int i){return v.at(i);}
};
struct PlayerCheckpoint{
    Point pos;
    static PlayerCheckpoint* create(){
        static std::vector<std::unique_ptr<PlayerCheckpoint>> v;
        return v.emplace_back(std::make_unique<PlayerCheckpoint>()).get();
    }
};
struct PlayerObject{
    Point m_lastPlayerPos{},m_lastPortalPos{};
    GameObject* m_lastActivatedPortal=nullptr;
    double m_platformerXVelocity{},m_lastLandTime{},m_lastFlipTime{};
    bool m_isDead{},m_statePreJump{},m_stateJumpBuffered{},m_holdingLeft{},m_holdingRight{},m_leftPressedFirst{},m_inputsLocked{},m_isRising{};
    float m_lastRotation{},rotation{};
    float getRotation(){return rotation;}void setRotation(float r){rotation=r;}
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
    std::map<int,std::vector<int>> m_gameEventTriggers;
    unsigned m_commandIndex{};float m_timeWarp=1;std::vector<float> m_positionHistory;
    double m_levelTime{};unsigned m_currentProgress{};bool m_isDualMode{};
    std::vector<int> m_dynamicMoveActions,m_dynamicRotateActions,
       m_stateObjects,m_activatedObjectIDs,m_gameObjectPhysics;
};
struct LevelEditorLayer{
    uint64_t m_recordSeed=0;
    bool m_isBetweenSteps{},m_clickOnSteps{},m_clickBetweenSteps{};
    PlayerObject* m_player2=nullptr;Manager* m_effectManager=nullptr;
    GJGameState m_gameState; PlayerObject* m_player1;Array* m_objects;
    struct Settings{bool m_twoPlayerMode=false;} *m_levelSettings=nullptr;
    double m_extraDelta{},m_timestamp{},m_timePlayed{};uint64_t m_randomSeed{},m_replayRandSeed{};
    int m_resumeTimer{};bool m_started{};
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
        if(i==10){p.m_holdingButtons[1]=true;l.m_gameState.m_gameEventTriggers[4]={};}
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
    portal.m_isTrigger=true;cache.prepare(&l,tape,240,true,jobs);
    assert(!cache.enabled && cache.saved.empty());
    portal.m_isTrigger=false;cache.prepare(&l,tape,240,false,jobs);assert(!cache.enabled);
    // 4 substeps per update, two players, a move trigger, portal and RNG.
    PlayerObject q;l.m_player2=&q;l.m_gameState.m_isDualMode=true;
    Manager effects;l.m_effectManager=&effects;
    EffectGameObject trigger;trigger.m_objectID=901;trigger.m_isTrigger=true;
    GameObject block;std::array<short,10> groups{1};block.m_groupCount=1;block.m_groups=&groups;
    a.v.push_back(&trigger);a.v.push_back(&block);
    for(int i=3;i<500;i+=4){tape.frames.push_back(1.f/60);tape.frameEnds.push_back(i);}
    cache.prepare(&l,tape,240,true,jobs);assert(cache.enabled);
    q.m_holdingButtons[2]=true;q.m_isUpsideDown=true;
    for(int i=0;i<500;i++){
        assert(cache.check(&l,i));
        q.m_position.y=float(i);q.rotation=float(i)*2;
        l.m_randomSeed=i;l.m_gameState.m_commandIndex=i;
        effects.trigger=i;
        int cursor=(i>=10)+(i>=415);
        assert(cache.measured(&l,i,cursor));
        if(i%4==3)cache.capture(&l,{i,(i+1)/4,cursor});
    }
    assert(cache.commands.size()==2 && cache.commands[0].tick==10);
    assert(cache.saved.size()<=4 && cache.saved.size()>=2);
    for(int pass=0;pass<3;++pass){
        q.m_holdingButtons.clear();effects.trigger=-15;
        assert(cache.restore(&l,tape,jobs[1],shifted(tape.inputs,jobs[1]),b));
        assert(b.tick==411 && b.cursor==1 && b.frame==103);
        assert(q.m_position.y==411 && q.rotation==822 && q.m_holdingButtons[2]);
        assert(effects.trigger==411 && l.m_randomSeed==411 && l.m_gameState.m_commandIndex==411);
        q.m_position.y=413;q.rotation=826;l.m_randomSeed=413;l.m_gameState.m_commandIndex=413;
        if(pass==1)q.m_holdingButtons[2]=false;
        if(pass==2)l.m_randomSeed=0;
        assert(cache.check(&l,414)==(pass==0));
    }
    block.m_positionX=1;
    assert(!cache.restore(&l,tape,jobs[1],shifted(tape.inputs,jobs[1]),b));
    block.m_positionX=0;block.m_uniqueID++;
    assert(!cache.restore(&l,tape,jobs[1],shifted(tape.inputs,jobs[1]),b));
    cache.clear();assert(!cache.enabled && cache.saved.empty());
    // Bounded storage for a dense 60k-command tape.
    Tape many;std::vector<int> targets;
    for(int i=0;i<60000;i++){
        many.tick(1.f/240);many.frames.push_back(1.f/240);many.frameEnds.push_back(i);
        targets.push_back(i);
    }
    ResumePlan plan;plan.reset(many,240);plan.schedule(many,targets,768);
    assert(plan.wanted.size()==768 && plan.wanted.back()>59000);
    std::cout<<"Dual restores, click frames, RNG, world changes, trigger state and memory cap passed.\n";
}
