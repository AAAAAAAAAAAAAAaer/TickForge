
#include "Resume.hpp"
#include <map>
#include <optional>
#include <cassert>
#include <memory>
#include <iostream>
#include <format>
namespace fmt=std;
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
struct EffectGameObject:EnhancedGameObject{int m_targetGroupID=1;bool m_isTouchTriggered{},m_isSpawnTriggered{};};
enum class GameOptionsSetting{Off=-1,Disabled=0,On=1};
struct GameOptionsTrigger:EffectGameObject{
    GameOptionsSetting m_unlinkDualGravity{},m_disableP1Controls{},m_disableP2Controls{},m_boostSlide{};
};
struct EffectManagerState{int trigger{};};
struct GJEffectManager{
    std::unordered_map<int,float> m_opacityEffectMap;
    int trigger=0;
    void saveToState(EffectManagerState& state){state.trigger=trigger;}
    void loadFromState(EffectManagerState& state){trigger=state.trigger;state.trigger=-1;}
};
using Manager=GJEffectManager;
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
#include <random>
#include <string>
#include <cmath>
using namespace tf;
int main(){
    LevelEditorLayer l;PlayerObject p;EnhancedGameObject portal;Array a{{&portal}};
    l.m_player1=&p;l.m_objects=&a;
    {
        EffectGameObject alpha;
        alpha.m_objectID=1007;alpha.m_isTrigger=true;
        GameObject spike;
        spike.m_objectType=GameObjectType::Hazard;
        std::array<short,10> groups{1};spike.m_groups=&groups;spike.m_groupCount=1;
        Array objects{{&alpha,&spike}};
        Manager manager;
        l.m_objects=&objects;l.m_effectManager=&manager;
        NativeLayout layout;
        assert(layout.scan(&l) && layout.opacity && !layout.effects && layout.moving.empty());
        manager.m_opacityEffectMap.emplace(1,0.f);
        manager.trigger=42;
        WorldFrame snapshot;
        assert(snapshot.take(&l,layout,nullptr));
        manager.m_opacityEffectMap.clear();manager.trigger=99;
        snapshot.load(&l,layout);
        assert(manager.m_opacityEffectMap.at(1)==0.f && manager.trigger==99);
        EffectGameObject move;
        move.m_objectID=901;move.m_isTrigger=true;
        objects.v.push_back(&move);
        assert(!NativeLayout{}.scan(&l));
        l.m_objects=&a;l.m_effectManager=nullptr;
    }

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
    // An unsupported trigger ends the save states there. Earlier ones still work.
    portal.m_isTrigger=true;portal.m_positionX=390;
    cache.prepare(&l,tape,240,true,jobs);assert(cache.enabled && cache.layout.limitX==300);
    p={};l.m_gameState={};portal.m_activatedByPlayer1=false;
    for(int i=0;i<500;++i){step(i);if(i%4==3)cache.capture(&l,{i,(i+1)/4,int(i>=10)+int(i>=415)});}
    assert(!cache.saved.empty() && cache.plan.points.back().tick<300);
    assert(cache.restore(&l,tape,jobs[1],shifted(tape.inputs,jobs[1]),b) && b.tick<300);
    // Appending a timing spike keeps them. Losing a watched object does not.
    GameObject spike;a.v.push_back(&spike);
    assert(!cache.restore(&l,tape,jobs[1],shifted(tape.inputs,jobs[1]),b));
    cache.rebase(&l);assert(cache.restore(&l,tape,jobs[1],shifted(tape.inputs,jobs[1]),b));
    a.v.pop_back();cache.rebase(&l);
    // Back in the original state after the changed input means it survived.
    {
        auto at=std::lower_bound(cache.targets.begin(),cache.targets.end(),439)-cache.targets.begin();
        auto& want=cache.states[at];
        p.m_position={want.player.x,want.player.y};p.m_yVelocity=want.player.vy;p.m_holdingButtons[1]=false;
        l.m_gameState.m_levelTime=want.clock;l.m_gameState.m_currentProgress=want.progress;
        l.m_clicks=want.clicks+1;p.m_lastJumpTime=9;p.rotation=45;
        assert(cache.targets[at]==439);
        assert(cache.rejoins(&l,439,416) && !cache.rejoins(&l,439,439) && !cache.rejoins(&l,438,416));
        p.m_yVelocity+=.01;assert(!cache.rejoins(&l,439,416));
        p.m_yVelocity=want.player.vy;p.m_holdingButtons[1]=true;assert(!cache.rejoins(&l,439,416));
        l.m_clicks=0;
    }
    // A camera trigger is harmless, so nothing is cut off.
    portal.m_objectID=1913;cache.prepare(&l,tape,240,true,jobs);
    assert(cache.enabled && std::isinf(cache.layout.limitX));
    portal.m_objectID=0;portal.m_positionX=0;
    // Touch-only blocks and an Options trigger that unlinks dual gravity too.
    // Boost slides live on the player, so that option ends the save states.
    {
        EnhancedGameObject block;block.m_objectType=GameObjectType::Modifier;
        GameOptionsTrigger options;options.m_objectID=2899;options.m_isTrigger=true;options.m_positionX=285;
        options.m_unlinkDualGravity=GameOptionsSetting::On;
        Array level{{&options,&block}};l.m_objects=&level;
        for(int id:{1755,1813,1829,1859,2866}){
            block.m_objectID=id;cache.prepare(&l,tape,240,true,jobs);
            assert(cache.enabled && std::isinf(cache.layout.limitX) && cache.limits().empty());
        }
        options.m_boostSlide=GameOptionsSetting::On;cache.prepare(&l,tape,240,true,jobs);
        assert(cache.layout.limitX==195 && cache.limits()==". They end at x 195 because of object 2899");
        l.m_objects=&a;
    }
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
    // Echo: batch sizes follow the wall clock, so they differ on every run and
    // GD's leftover time differs with them. Save states still have to resume.
    for(bool outer:{true,false}){
        PlayerObject one;LevelEditorLayer e;Array none;
        e.m_player1=&one;e.m_objects=&none;
        Tape fast;const int n=60000;
        for(int i=0;i<n;++i)fast.tick(1.f/20000);
        std::vector<Trial> tests{{}};
        for(int i=0;i<40;++i){
            int at=1500+i*1400;
            fast.inputs.push_back({at,1,true,true});fast.inputs.push_back({at+500,1,true,false});
            for(int side:{-1,0,1})tests.push_back({i*2,at+side*83,side,1,i});
        }
        tests.push_back({});
        NativeResume cache;cache.outerClock=outer;
        cache.prepare(&e,fast,20000,true,tests);assert(cache.enabled);
        std::mt19937 rng(7);
        int tick=-1,cursor=0,frame=0;
        auto actions=fast.inputs;
        bool good=true;
        auto batch=[&]{
            // 5 to 30 ms of physics per redraw.
            int count=100+int(rng()%500);
            double total=e.m_extraDelta+count/20000.;
            e.m_extraDelta=total-std::round(total*240)/240;
            for(int i=0;i<count && tick+1<n;++i){
                ++tick;
                good=good && cache.check(&e,tick);
                bool change=false;
                while(cursor<int(actions.size()) && actions[cursor].tick==tick){
                    one.m_holdingButtons[1]=actions[cursor++].down;change=true;
                }
                if(change)good=good && cache.measured(&e,tick,cursor);
                one.m_position.x+=1;one.m_yVelocity+=one.m_holdingButtons[1]?.5:-.25;
            }
            ++frame;return count;
        };
        while(tick+1<n){int count=batch();if(tick+1<n)cache.capture(&e,{tick,frame,cursor},2*count);}
        assert(good && !cache.saved.empty());
        uint64_t lead=0;
        for(int k=1;k+1<int(tests.size());++k){
            auto job=tests[k];int branch=ResumePlan::branch(fast,job);
            actions=shifted(fast.inputs,job);
            one={};e.m_gameState={};
            Boundary b{};assert(cache.restore(&e,fast,job,actions,b));
            assert(b.tick<branch && one.m_position.x==b.tick+1);
            lead+=branch-b.tick;
            tick=b.tick;cursor=b.cursor;good=true;
            while(tick<branch)batch();
            if(!outer)break;
            assert(good && cache.checkAt==-1);
        }
        // Without the outer clock rule, leftover time alone rejected them.
        if(!outer){assert(!good && std::string(cache.why)=="leftover time");continue;}
        std::cout<<"Echo batches: "<<cache.saved.size()<<" save states, "<<lead/(tests.size()-2)<<" steps before each change\n";
        assert(lead/(tests.size()-2)<1300);
    }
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
