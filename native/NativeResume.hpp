#pragma once
#include "Resume.hpp"
#include <memory>
#include <map>

namespace tf {
using namespace forge;
using geode::Ref;
// The editor has no PlayLayer checkpoint loader. Use GD's own player
// serializer and a value copy of the gameplay clock/state for static layouts.
struct NativePoint {
    Ref<PlayerCheckpoint> player;
    GJGameState game;
    // In the editor, loadFromCheckpoint restores the render node but leaves
    // the integrator at spawn. Keep the unrounded physics position as well.
    decltype(PlayerObject::m_position) position{};
    std::map<int,bool> held;
    double remainder,timestamp,timePlayed,velocity,lastJump;
    uint64_t random,replaySeed;
    int step,tickIndex,clickIndex,clicks;
    bool jumping,ringJump;
    float speedAC;
    std::vector<unsigned char> active;
    explicit NativePoint(LevelEditorLayer* l):game(l->m_gameState){
        auto p=l->m_player1;
        player=PlayerCheckpoint::create();
        if(!player)return;
        position=p->m_position;
        p->saveToCheckpoint(player);
        held=p->m_holdingButtons;velocity=p->m_yVelocity;lastJump=p->m_lastJumpTime;
        ringJump=p->m_stateRingJump;speedAC=p->m_playerSpeedAC;
        remainder=l->m_extraDelta;timestamp=l->m_timestamp;timePlayed=l->m_timePlayed;
        random=l->m_randomSeed;replaySeed=l->m_replayRandSeed;
        step=l->m_currentStep;tickIndex=l->m_tickIndex;clickIndex=l->m_clickIndex;
        clicks=l->m_clicks;jumping=l->m_jumping;
    }
    void load(LevelEditorLayer* l)const{
        auto p=l->m_player1;
        l->m_gameState=game;
        p->loadFromCheckpoint(player);
        p->m_position=position;
        l->m_gameState=game;
        p->m_holdingButtons=held;p->m_yVelocity=velocity;p->m_lastJumpTime=lastJump;
        p->m_stateRingJump=ringJump;p->m_playerSpeedAC=speedAC;
        l->m_extraDelta=remainder;l->m_timestamp=timestamp;l->m_timePlayed=timePlayed;
        l->m_randomSeed=random;l->m_replayRandSeed=replaySeed;
        l->m_currentStep=step;l->m_tickIndex=tickIndex;l->m_clickIndex=clickIndex;
        l->m_clicks=clicks;l->m_jumping=jumping;
        l->m_queuedButtons.clear();
    }
};
// Capture the native state immediately before each altered command. A
// position match alone cannot distinguish a released button from a hold.
struct InputState {
    double x,y,velocity,gravity,clock;
    float size,speed,gravityMod;
    unsigned progress;
    std::array<bool,18> flags;
    static InputState read(LevelEditorLayer* l){
        auto p=l->m_player1;
        auto held=[&](int key){
            auto it=p->m_holdingButtons.find(key);
            return it!=p->m_holdingButtons.end() && it->second;
        };
        return {p->m_position.x,p->m_position.y,p->m_yVelocity,p->m_gravity,l->m_gameState.m_levelTime,
            p->m_vehicleSize,p->m_playerSpeed,p->m_gravityMod,l->m_gameState.m_currentProgress,
            {held(1),held(2),held(3),p->m_isShip,p->m_isBall,p->m_isDart,p->m_isRobot,p->m_isSpider,
             p->m_isSwing,p->m_isBird,p->m_isUpsideDown,p->m_isSideways,p->m_isOnGround,p->m_isGoingLeft,
             p->m_jumpBuffered,p->m_wasJumpBuffered,p->m_isDashing,l->m_gameState.m_isDualMode}};
    }
    bool operator==(InputState const&)const=default;
};
struct NativeResume {
    std::vector<int> targets;
    std::vector<InputState> states;
    int checkAt=-1;
    bool check(LevelEditorLayer* l,int tick){
        if(!enabled || tick<0)return true;
        if(skipped){
            if(tick!=checkAt)return true;
            checkAt=-1;
            auto i=std::lower_bound(targets.begin(),targets.end(),tick)-targets.begin();
            return l->m_player1 && size_t(i)<states.size() && targets[i]==tick &&
                   states[i]==InputState::read(l);
        }
        if(states.size()<targets.size() && targets[states.size()]==tick){
            if(!l->m_player1){clear();return true;}
            states.push_back(InputState::read(l));
        }
        return true;
    }
    ResumePlan plan;
    std::vector<std::unique_ptr<NativePoint>> saved;
    std::vector<EnhancedGameObject*> interactive;
    PlayerObject* owner=nullptr;
    bool enabled=false;
    int skipped=0,failures=0;
    uint64_t reused=0,count=0;
    void clear(){
        targets.clear();states.clear();checkAt=-1;
        enabled=false;owner=nullptr;saved.clear();plan.points.clear();interactive.clear();skipped=0;
    }
    void prepare(LevelEditorLayer* l,Tape const& tape,int rate,bool use,std::vector<Trial> const& jobs){
        clear();
        if(!use || failures>=2 || !l->m_objects || tape.steps.empty() ||
           (l->m_levelSettings && l->m_levelSettings->m_twoPlayerMode))return;
        for(unsigned i=0;i<l->m_objects->count();++i){
            auto o=static_cast<GameObject*>(l->m_objects->objectAtIndex(i));
            if(!o)continue;
            using T=GameObjectType;
            // Do not resume across persistent world changes or dynamic geometry.
            if(o->m_isTrigger && !o->m_isColorTrigger && o->m_objectID!=31 &&
               o->m_objectID!=1007 && o->m_objectID!=1006)return;
            switch(o->m_objectType){
                case T::Solid:case T::Hazard:case T::Slope:case T::Decoration:continue;
                case T::DualPortal:case T::SoloPortal:case T::Breakable:case T::CollisionObject:
                case T::CustomRing:case T::AnimatedHazard:case T::Collectible:case T::UserCoin:
                case T::SecretCoin:case T::TeleportOrb:case T::TeleportPortal:return;
                case T::Modifier:
                    if(o->m_objectID!=31 && o->m_objectID!=200 && o->m_objectID!=201 &&
                       o->m_objectID!=202 && o->m_objectID!=203 && o->m_objectID!=1334 &&
                       !o->m_isColorTrigger && o->m_objectID!=1007 && o->m_objectID!=1006)return;
                    break;
                default:break;
            }
            if(auto obj=geode::cast::typeinfo_cast<EnhancedGameObject*>(o))interactive.push_back(obj);
            if(interactive.size()>8192)return;
        }
        for(auto t:jobs)if(t.which>=0)targets.push_back(ResumePlan::branch(tape,t));
        std::sort(targets.begin(),targets.end());
        targets.erase(std::unique(targets.begin(),targets.end()),targets.end());
        if(targets.empty())return;
        plan.reset(tape,rate);enabled=true;
    }
    void prepareRecording(LevelEditorLayer* l,bool use){
        Tape start;start.tick(1.f/240);start.inputs.push_back({int(maxSteps)-1});
        prepare(l,start,240,use,{{0,int(maxSteps)-1,-1}});
    }
    void capture(LevelEditorLayer* l,Boundary b){
        if(!enabled || b.tick+3>targets.back())return;
        if(plan.points.size()>=ResumePlan::limit && b.tick>=plan.next){
            // Unknown-length recording. Thin equally across the whole timeline.
            for(size_t j=0;j<saved.size()/2;++j){
                plan.points[j]=plan.points[2*j+1];saved[j]=std::move(saved[2*j+1]);
            }
            saved.resize(saved.size()/2);plan.points.resize(saved.size());plan.stride*=2;
            plan.next=plan.points.back().tick+plan.stride;
        }
        if(!plan.due(b.tick))return;
        auto p=l->m_player1;auto& g=l->m_gameState;
        if(!p || p->m_isPlatformer || g.m_isDualMode || !g.m_dynamicMoveActions.empty() ||
           !g.m_dynamicRotateActions.empty() || !g.m_gameEventTriggers.empty() ||
           !g.m_stateObjects.empty() || g.m_activatedObjectIDs.size()>4096 ||
           g.m_gameObjectPhysics.size()>128 || (owner && owner!=p)){clear();return;}
        if(p->m_isDashing || p->m_isOnSlope || p->m_wasOnSlope ||
           (p->m_touchingRings && p->m_touchingRings->count()))return;
        owner=p;
        auto point=std::make_unique<NativePoint>(l);
        if(!point->player){clear();return;}
        point->active.reserve(interactive.size());
        for(auto o:interactive)
            point->active.push_back(o->m_activated | (o->m_activatedByPlayer1<<1) | (o->m_activatedByPlayer2<<2));
        plan.add(b);saved.push_back(std::move(point));
    }
    bool restore(LevelEditorLayer* l,Tape const& tape,Trial job,auto const& actions,Boundary& out){
        if(!enabled || !owner || owner!=l->m_player1 || l->m_gameState.m_isDualMode || states.size()!=targets.size())return false;
        int k=plan.pick(tape,job,actions);
        if(k<0)return false;
        loadPoint(l,k,out);checkAt=ResumePlan::branch(tape,job);return true;
    }
    bool before(LevelEditorLayer* l,Tape const& tape,int first,auto const& actions,Boundary& out){
        if(!enabled || !owner || owner!=l->m_player1 || l->m_gameState.m_isDualMode || first<3)return false;
        int k=plan.before(tape,first,actions);
        if(k<0)return false;
        loadPoint(l,k,out);checkAt=-1;return true;
    }
    void loadPoint(LevelEditorLayer* l,int k,Boundary& out){
        auto& point=*saved[k];
        out=plan.points[k];
        point.load(l);
        for(size_t j=0;j<interactive.size();++j){
            auto o=interactive[j];unsigned flags=point.active[j];
            o->m_activated=flags&1;o->m_activatedByPlayer1=flags&2;o->m_activatedByPlayer2=flags&4;
        }
        skipped=out.tick+1;
    }
};
}
