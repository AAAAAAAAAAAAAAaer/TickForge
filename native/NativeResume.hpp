#pragma once
#include "Resume.hpp"
#include "CheckpointWorld.hpp"
#include "PlayerState.hpp"
#include <memory>


namespace tf {
using namespace forge;

struct NativePoint {
    GJGameState game;
    SavedPlayer p1;
    std::unique_ptr<SavedPlayer> p2;
    WorldFrame world;
    decltype(LevelEditorLayer::m_queuedButtons) queued;
    double remainder,timestamp,timePlayed;
    uint64_t random,replaySeed,recordSeed;
    int step,tickIndex,clickIndex,clicks,resumeTimer;
    bool started;
    bool jumping,between,substeps,clickOnSteps;
    explicit NativePoint(LevelEditorLayer* l):game(l->m_gameState),queued(l->m_queuedButtons),
        remainder(l->m_extraDelta),timestamp(l->m_timestamp),timePlayed(l->m_timePlayed),
        random(l->m_randomSeed),replaySeed(l->m_replayRandSeed),recordSeed(l->m_recordSeed),
        step(l->m_currentStep),tickIndex(l->m_tickIndex),clickIndex(l->m_clickIndex),clicks(l->m_clicks),resumeTimer(l->m_resumeTimer),started(l->m_started),
        jumping(l->m_jumping),between(l->m_isBetweenSteps),substeps(l->m_clickBetweenSteps),clickOnSteps(l->m_clickOnSteps){}
    bool take(LevelEditorLayer* l,NativeLayout const& layout,NativePoint const* prev){
        if(!p1.take(l->m_player1))return false;
        if(game.m_isDualMode || layout.twoPlayer){
            p2=std::make_unique<SavedPlayer>();
            if(!p2->take(l->m_player2))return false;
        }
        return world.take(l,layout,prev?&prev->world:nullptr);
    }
    bool usable(LevelEditorLayer* l,NativeLayout const& layout)const{
        return (!p2 || l->m_player2) && substeps==l->m_clickBetweenSteps && clickOnSteps==l->m_clickOnSteps &&
               ((!world.effects && !world.opacity) || l->m_effectManager) && world.matches(layout);
    }
    void load(LevelEditorLayer* l,NativeLayout const& layout)const{
        l->m_gameState=game;
        p1.load(l->m_player1);
        if(p2)p2->load(l->m_player2);
        world.load(l,layout);
        // Loading players or toggles can itself modify GD's gameplay counters.
        l->m_gameState=game;
        l->m_extraDelta=remainder;l->m_timestamp=timestamp;l->m_timePlayed=timePlayed;
        l->m_randomSeed=random;l->m_replayRandSeed=replaySeed;l->m_recordSeed=recordSeed;
        l->m_currentStep=step;l->m_tickIndex=tickIndex;l->m_clickIndex=clickIndex;
        l->m_clicks=clicks;l->m_jumping=jumping;l->m_isBetweenSteps=between;
        l->m_resumeTimer=resumeTimer;l->m_started=started;
        l->m_queuedButtons=queued;
    }
};

// A logical click checkpoint is a whole native frame plus the immutable
// substep/event slice through its exact physics tick. It is safe to share the
// base of adjacent Swift inputs. Never run the editor from a partial update.
struct CommandPoint {
    int tick,cursor;
    InputState state;
};

struct NativeResume {
    ResumePlan plan;
    NativeLayout layout;
    std::vector<int> targets;
    std::vector<InputState> states;
    std::vector<CommandPoint> commands;
    std::vector<std::unique_ptr<NativePoint>> saved;
    PlayerObject *owner=nullptr,*other=nullptr;
    LevelEditorLayer* layer=nullptr;
    int checkAt=-1;
    size_t compareAt=0,commandAt=0;
    bool enabled=false;
    int skipped=0,failures=0;
    uint64_t reused=0,count=0;
    static constexpr size_t budget=128u*1024*1024;
    static constexpr int maxFailures=3;
    bool coldOnce=false,reached=false;
    // A TPS bypass owns the batches. GD's leftover time then only reflects where
    // the last batch ended, and never decides how many steps run.
    bool outerClock=false;
    char const* why="";
    size_t bytes=0;
    size_t points()const{return saved.size();}
    std::string limits()const{
        if(layout.limitID)return fmt::format(". They end at x {:.0f} because of object {}",layout.limitX,layout.limitID);
        return saved.empty() && *why?fmt::format(". Blocked by {}",why):"";
    }
    InputState read(LevelEditorLayer* l)const{
        auto s=InputState::read(l);
        if(outerClock)s.remainder=0;
        return s;
    }
    void clear(){
        enabled=coldOnce=reached=false;checkAt=-1;skipped=0;compareAt=commandAt=bytes=0;
        owner=other=nullptr;layer=nullptr;layout={};plan={};why="";
        saved.clear();targets.clear();states.clear();commands.clear();
    }
    // The original run alone populates the cache. A variation or a corrected
    // run never becomes the input to a different trial.
    void prepare(LevelEditorLayer* l,Tape const& tape,int rate,bool use,std::vector<Trial> const& jobs){
        clear();
        if(!use || failures>=maxFailures || !l || tape.steps.empty() || jobs.size()<2)return;
        for(auto t:jobs)if(t.which>=0){
            int at=ResumePlan::branch(tape,t);
            if(at<0){clear();return;}
            targets.push_back(at);
        }
        if(targets.empty() || !layout.scan(l)){clear();return;}
        for(auto const& e:tape.inputs)targets.push_back(e.tick);
        std::sort(targets.begin(),targets.end());
        targets.erase(std::unique(targets.begin(),targets.end()),targets.end());
        size_t validation=targets.size()*sizeof(InputState)+tape.inputs.size()*sizeof(CommandPoint);
        if(validation>budget/2){clear();return;}
        bytes=validation;
        states.reserve(targets.size());commands.reserve(tape.inputs.size());
        plan.reset(tape,rate);
        auto capacity=unsigned((budget-validation)/(sizeof(NativePoint)+2*sizeof(PlayerCheckpoint)+8192+layout.estimate()));
        plan.schedule(tape,targets,capacity,outerClock);
        // Look for a rejoin soon after each click, not only at the next one.
        if(validation<budget/16){
            for(size_t i=targets.size();i--;)for(int ms:{4,25,100,300}){
                int at=targets[i]+std::max(1,int(int64_t(rate)*ms/1000));
                if(at<int(tape.steps.size()))targets.push_back(at);
            }
            std::sort(targets.begin(),targets.end());
            targets.erase(std::unique(targets.begin(),targets.end()),targets.end());
            states.reserve(targets.size());
        }
        layer=l;enabled=true;
    }
    // Timing spikes are appended after every watched object and never touch the
    // original route, so adding or removing the last one keeps each save state.
    void rebase(LevelEditorLayer* l){if(enabled)layout.objectCount=l->m_objects->count();}
    // A variation in the same state as the original at a later input has the
    // same future. It survived, so the rest of the level need not be replayed.
    bool rejoins(LevelEditorLayer* l,int tick,int after)const{
        if(!enabled || tick<=after || states.size()!=targets.size())return false;
        auto it=std::lower_bound(targets.begin(),targets.end(),tick);
        if(it==targets.end() || *it!=tick || !InputState::readable(l))return false;
        return read(l).rejoins(states[it-targets.begin()]);
    }
    bool check(LevelEditorLayer* l,int tick){
        if(!enabled || tick<0)return true;
        if(skipped){
            if(checkAt<0)return true;
            if(compareAt>=targets.size() || tick>targets[compareAt])return false;
            if(tick<targets[compareAt])return true;
            if(!InputState::readable(l))return false;
            auto actual=read(l);
            auto const& expected=states[compareAt];
            if(expected!=actual){
                why=actual.differs(expected);
                // An FPS/TPS bypass can introduce a sub-nanosecond residual.
                // Resynchronize only this accumulator and only after every
                // other field and the recorded tick duration match exactly.
                if(!(std::abs(expected.remainder-actual.remainder)<=1e-9))return false;
                actual.remainder=expected.remainder;
                if(expected!=actual)return false;
                l->m_extraDelta=expected.remainder;
            }
            ++compareAt;
            if(tick==checkAt)checkAt=-1;
            return true;
        }
        if(states.size()<targets.size() && targets[states.size()]==tick){
            if(!InputState::readable(l)){clear();return true;}
            states.push_back(read(l));
        }
        return true;
    }
    bool measured(LevelEditorLayer* l,int tick,int cursor){
        if(!enabled || !cursor)return true;
        if(skipped){
            if(checkAt<0 || commandAt>=commands.size())return true;
            auto& expected=commands[commandAt];
            if(expected.tick>tick)return true;
            if(expected.tick!=tick || expected.cursor!=cursor || !InputState::readable(l)){why="input order";return false;}
            auto actual=read(l);
            if(expected.state!=actual){why=actual.differs(expected.state);return false;}
            ++commandAt;return true;
        }
        if(!commands.empty() && cursor==commands.back().cursor)return true;
        if(!InputState::readable(l)){clear();return true;}
        commands.push_back({tick,cursor,read(l)});
        return true;
    }
    void capture(LevelEditorLayer* l,Boundary b,int lead=0){
        if(!enabled)return;
        reached=reached || layout.beyond(l);
        if(reached || b.tick>=targets.back() || !plan.due(b.tick,lead))return;
        auto p=l->m_player1;auto& g=l->m_gameState;
        if(!InputState::readable(l) || layer!=l || (owner && (p!=owner || other!=l->m_player2))){
            clear();return;
        }
        if(!g.m_dynamicMoveActions.empty() || !g.m_dynamicRotateActions.empty() ||
           // GD inserts empty event buckets on the very first jump.
           // Only a registered listener represents extra trigger state.
           std::any_of(g.m_gameEventTriggers.begin(),g.m_gameEventTriggers.end(),
               [](auto const& event){return !event.second.empty();}) || !g.m_stateObjects.empty() ||
           g.m_activatedObjectIDs.size()>4096 || g.m_gameObjectPhysics.size()>512 ||
           l->m_queuedButtons.size()>4096){why="active triggers";return;}
        size_t cost=sizeof(NativePoint)+sizeof(PlayerCheckpoint)*(1+(g.m_isDualMode || layout.twoPlayer))+
            layout.estimate()+8192+g.m_activatedObjectIDs.size()*80+g.m_gameObjectPhysics.size()*256+
            g.m_positionHistory.size()*sizeof(float)+l->m_queuedButtons.size()*sizeof(l->m_queuedButtons[0]);
        if(bytes+cost>budget){why="the memory limit";return;}
        auto point=std::make_unique<NativePoint>(l);
        if(!point->take(l,layout,saved.empty()?nullptr:saved.back().get())){why="the player or object state";return;}
        owner=p;other=l->m_player2;bytes+=cost;
        plan.add(b,lead);saved.push_back(std::move(point));
    }
    bool restore(LevelEditorLayer* l,Tape const& tape,Trial job,auto const& actions,Boundary& out){
        if(!enabled || !owner || l!=layer || owner!=l->m_player1 || other!=l->m_player2 ||
           states.size()!=targets.size() || !layout.compatible(l))return false;
        int k=plan.pick(tape,job,actions);
        // Avoid teleporting moving editor objects between spatial sections.
        // Rebuild their motion from the newest base with a matching pose.
        while(k>=0 && !saved[k]->usable(l,layout))--k;
        if(k<0)return false;
        int branch=ResumePlan::branch(tape,job);
        out=plan.points[k];
        auto it=std::lower_bound(targets.begin(),targets.end(),branch);
        if(it==targets.end() || *it!=branch)return false;
        compareAt=std::upper_bound(targets.begin(),targets.end(),out.tick)-targets.begin();
        commandAt=std::upper_bound(commands.begin(),commands.end(),out.tick,
            [](int tick,CommandPoint const& c){return tick<c.tick;})-commands.begin();
        saved[k]->load(l,layout);
        skipped=out.tick+1;checkAt=branch;
        return true;
    }
};
}
