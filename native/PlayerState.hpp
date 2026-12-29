#pragma once
#include <array>
#include <map>

namespace tf {
// PlayerCheckpoint handles the native mode, slope, ring, dash and portal
// state. GD's editor loader can leave the integrator at spawn even though
// the sprite looks correct. Preserve the physics inputs explicitly as well.
struct PlayerState {
    float x,y,rotation,scale,speed,gravityMod,speedAC;
    double vy,vx,gravity,lastJump;
    std::array<bool,28> flags;
    static PlayerState read(PlayerObject* p){
        auto held=[&](int key){
            auto it=p->m_holdingButtons.find(key);
            return it!=p->m_holdingButtons.end() && it->second;
        };
        return {p->m_position.x,p->m_position.y,p->getRotation(),p->m_vehicleSize,p->m_playerSpeed,
            p->m_gravityMod,p->m_playerSpeedAC,p->m_yVelocity,p->m_platformerXVelocity,
            p->m_gravity,p->m_lastJumpTime,
            {held(1),held(2),held(3),p->m_isShip,p->m_isBall,p->m_isDart,p->m_isRobot,p->m_isSpider,
             p->m_isSwing,p->m_isBird,p->m_isUpsideDown,p->m_isSideways,p->m_isOnGround,p->m_isGoingLeft,
             p->m_jumpBuffered,p->m_wasJumpBuffered,p->m_isDashing,p->m_stateRingJump,
             p->m_stateJumpBuffered,p->m_statePreJump,p->m_isOnSlope,p->m_wasOnSlope,
             p->m_holdingLeft,p->m_holdingRight,p->m_leftPressedFirst,p->m_isPlatformer,
             p->m_inputsLocked,p->m_isRising}};
    }
    bool operator==(PlayerState const&)const=default;
    void apply(PlayerObject* p)const{
        p->m_position.x=x;p->m_position.y=y;p->setRotation(rotation);
        p->m_yVelocity=vy;p->m_platformerXVelocity=vx;p->m_lastJumpTime=lastJump;
        p->m_playerSpeedAC=speedAC;p->m_gravity=gravity;p->m_gravityMod=gravityMod;
        p->m_jumpBuffered=flags[14];p->m_wasJumpBuffered=flags[15];p->m_stateRingJump=flags[17];
        p->m_stateJumpBuffered=flags[18];p->m_statePreJump=flags[19];
        p->m_holdingLeft=flags[22];p->m_holdingRight=flags[23];p->m_leftPressedFirst=flags[24];
        p->m_inputsLocked=flags[26];p->m_isRising=flags[27];
    }
};

struct SavedPlayer {
    geode::Ref<PlayerCheckpoint> checkpoint=nullptr;
    PlayerState state{};
    decltype(PlayerObject::m_holdingButtons) held;
    decltype(PlayerObject::m_lastPlayerPos) last{};
    decltype(PlayerObject::m_lastPortalPos) portal{};
    GameObject* lastPortal=nullptr;
    double landed=0,flipped=0;
    float rotation=0;
    bool take(PlayerObject* p){
        if(!p || p->m_isDead || (p->m_touchingRings && p->m_touchingRings->count()))return false;
        checkpoint=PlayerCheckpoint::create();
        if(!checkpoint)return false;
        state=PlayerState::read(p);held=p->m_holdingButtons;
        last=p->m_lastPlayerPos;portal=p->m_lastPortalPos;lastPortal=p->m_lastActivatedPortal;
        landed=p->m_lastLandTime;flipped=p->m_lastFlipTime;rotation=p->m_lastRotation;
        p->saveToCheckpoint(checkpoint);
        return true;
    }
    void load(PlayerObject* p)const{
        p->loadFromCheckpoint(checkpoint);
        p->m_holdingButtons=held;p->m_lastPlayerPos=last;p->m_lastPortalPos=portal;
        p->m_lastActivatedPortal=lastPortal;p->m_lastLandTime=landed;
        p->m_lastFlipTime=flipped;p->m_lastRotation=rotation;
        state.apply(p);
    }
};

// Check both players and physics clocks at the command boundary. Rendering,
// audio and wall time are deliberately not part of the comparison.
struct InputState {
    PlayerState player{};
    std::optional<PlayerState> second;
    double clock{},remainder{};
    uint64_t seed{},replaySeed{};
    unsigned progress{},command{};
    float timeWarp{};
    int step{},tick{},clicks{};
    bool dual{},jumping{},between{};
    bool operator==(InputState const&)const=default;
    // Ignore history that cannot change later physics: counters, the time of
    // the last jump and the sprite angle.
    bool rejoins(InputState const& original)const{
        auto a=*this;
        if(!(std::abs(a.remainder-original.remainder)<=1e-9))return false;
        a.remainder=original.remainder;a.clicks=original.clicks;
        auto forget=[](PlayerState& p,PlayerState const& q){p.lastJump=q.lastJump;p.rotation=q.rotation;};
        forget(a.player,original.player);
        if(a.second && original.second)forget(*a.second,*original.second);
        return a==original;
    }
    // Names the first difference for the log.
    char const* differs(InputState const& b)const{
        if(player.x!=b.player.x || player.y!=b.player.y)return "position";
        if(player.vy!=b.player.vy || player.vx!=b.player.vx)return "velocity";
        if(player.rotation!=b.player.rotation)return "rotation";
        if(player.lastJump!=b.player.lastJump)return "last jump";
        if(player.flags!=b.player.flags)return "player flags";
        if(player!=b.player)return "player size, speed or gravity";
        if(second!=b.second)return "second player";
        if(clock!=b.clock)return "level time";
        if(remainder!=b.remainder)return "leftover time";
        if(seed!=b.seed || replaySeed!=b.replaySeed)return "random seed";
        if(progress!=b.progress || command!=b.command)return "command index";
        if(step!=b.step || tick!=b.tick)return "step counter";
        if(clicks!=b.clicks)return "click count";
        return "level flags";
    }
    static bool readable(LevelEditorLayer* l){
        return l->m_player1 && (!(l->m_gameState.m_isDualMode ||
            (l->m_levelSettings && l->m_levelSettings->m_twoPlayerMode)) || l->m_player2);
    }
    static InputState read(LevelEditorLayer* l){
        auto& g=l->m_gameState;
        InputState s;
        s.player=PlayerState::read(l->m_player1);
        if(g.m_isDualMode || (l->m_levelSettings && l->m_levelSettings->m_twoPlayerMode))
            s.second=PlayerState::read(l->m_player2);
        s.clock=g.m_levelTime;s.remainder=l->m_extraDelta;
        s.seed=l->m_randomSeed;s.replaySeed=l->m_replayRandSeed;
        s.progress=g.m_currentProgress;s.command=g.m_commandIndex;s.timeWarp=g.m_timeWarp;
        s.step=l->m_currentStep;s.tick=l->m_tickIndex;s.clicks=l->m_clicks;
        s.dual=g.m_isDualMode;s.jumping=l->m_jumping;s.between=l->m_isBetweenSteps;
        return s;
    }
};
}
