#pragma once

#include <TickForgeHost.hpp>
#include "Prune.hpp"
#include "Replay.hpp"
#include "Correction.hpp"
#include "Macro.hpp"
#include "Incidents.hpp"
#include <chrono>
#include <functional>
#include <memory>

namespace tf {
using namespace forge;
constexpr ccColor3B aqua{87,237,218}, gold{255,202,99}, pale{217,230,250}, coral{255,132,111};
inline std::string pressCount(int n){return fmt::format("{} {}",n,n==1?"press":"presses");}
enum class Mode {idle,record,test};
enum class Result {untested,blocked,open,unavailable};
struct Check {
    int event;
    Result early=Result::untested,late=Result::untested;
    Result skipped=Result::untested;
    int clicks=0;
    bool repaired=false;
    bool oneFrame(bool guarded)const{
        return locked() && (!guarded || !clicks || skipped==Result::blocked);
    }
    bool locked()const{return early==Result::blocked && late==Result::blocked;}
};
struct Session;
inline Session* current=nullptr;
void panel(Session* s);
Box rect(GameObject* object);
Physics physics(PlayerObject* player,LevelEditorLayer* level);

// One editor owns a session. All game objects are borrowed from that editor,
// and are accessed only on its update thread. An immutable recording is shared
// by the planner, the trial input view and the final playback verifier.
struct Session : CCNode {
    EditorUI* ui=nullptr;
    LevelEditorLayer* level=nullptr;
    CCMenu* tool=nullptr;
    CCLabelBMFont* hud=nullptr;
    Ref<CCDrawNode> ghost=nullptr;
    Mode mode=Mode::idle;
    int group=1,tps=240,rate=0,placed=0;
    int spikeMargin=defaultMargin,spikeSpacing=defaultSpacing;
    float clearance()const{return marginDistance(spikeMargin);}
    short hazardLayer=0;
    std::array<short,10000> alphaLayers{};
    bool releases=false,damaged=false,inside=false,inject=false,ownStop=false;
    bool running=false,pending=false,invalid=false,hasBaseline=false;
    int openDelay=0,hold=0;
    Tape tape;
    InputScope inputScope;
    int directPresses=0,recordedPresses=0;
    size_t queuedCount=0,lastPreview=0;
    std::string status="Play a route, then stop the editor playtest.";
    std::vector<Trial> trials;
    std::vector<Check> checks;
    EventSequence actions;
    int testIndex=0,frame=0,tick=-1,cursor=0,failTick=-1;
    unsigned seen=0;
    std::string failure;
    uint64_t builtStamp=0;
    Ref<UndoObject> batch=nullptr;
    std::unique_ptr<Guard> original;
    Shape shape{};
    std::optional<Spot> suggestion;
    bool retried=false;
    int extra=0;
    GatePool gates;
    std::array<Box,2> trail{};
    std::array<int,2> trailTick{-1,-1};
    bool verifying=false;
    std::vector<Spot> alternatives;
    bool reportReady=false,readOnly=false;
    int trimmed=-1;
    bool hasEdits()const{return placed || repairOnly || trimmed>=0;}
    bool recheck(bool repair=true);
    // One press: clear the old corridor, refresh a changed route, place, time
    // every click from its save state, repair, then a full run with damage on.
    bool buff();
    bool launchBuff();
    bool clearCorridor();
    bool gridded()const;
    bool rebuild=false;
    Incidents incidents;
    Ref<CCDrawNode> markers=nullptr;
    void drawIncidents();
    bool recover(PlayerObject* player);
    void markIncident(PlayerObject* p,GameObject* o,int at,Box obstacle);
    bool onlyGenerated();
    int passes=0,unknownDeath=-1;
    bool refreshing=false,assisted=false;
    std::unique_ptr<Tape> refreshed;
    SourceInfo source;
    int liveCount=0;
    std::vector<int> windows;
    std::unordered_map<int,std::vector<PlayerButtonCommand>> queues;
    Macro macro;
    bool importing=false,importRateChecked=false;
    size_t macroAt=0;
    double endImport=1e30;
    bool guarded=true;
    bool turbo=true;
    std::chrono::steady_clock::time_point started{};
    uint64_t simulatedSteps=0,lastResumes=0,lastReused=0;
    int lastFallbacks=0;
    NativeResume resume;
    bool rejoined=false;
    Reduction reduce;
    std::vector<GameObject*> eligible;
    std::unordered_map<GameObject*,unsigned> member;
    // Part of Session. Only editor recordings and explicit diagnostic passes
    // filter the native hazard list. Solids, portals and input processing stay live.
    enum class Stage { timing, diagnose, local, finalRun };
    Stage stage=Stage::timing;
    Guard solidIndex,liveSolids;
    std::unordered_map<GameObject*,Box> lastSolid;
    int localEnd=-1;bool nativeLists=false;
    bool routeOnly=false;
    std::map<GameObject*,Contact> contacts;
    std::unordered_map<int,unsigned> attempts;
    std::unordered_map<int,Guard> constraints;
    size_t contactData=0;
    std::vector<GameObject*> candidates;
    PlayerObject* collecting=nullptr;
    bool sampled=false,repairOnly=false,scanned=false;
    int moved=0,deleted=0,firstUnsafe=INT32_MAX,lastUnsafe=-1;
    int offGrid=0,checksMade=0;
    // Failed replays in a row, and the recorded step that crushed the player.
    int misses=0,crushed=-1;
    uint64_t recordStamp=0;
    bool savedNoclip=false,usingEclipse=false;
    // Import at the file's physics rate. Never rescale inputs to hide a rate
    // mismatch, and never persist the temporary rate after a run.
    double importRate=0,previousRate=240;
    bool changingRate=false,previousBypass=false;

    unsigned recordCount=0;
    int lastHUD=-1;


    // Playback
    void cacheFrame(int lead=0);
    void resumeTrial();
    bool retryCold();
    void saveFrame(float dt);
    // Fixed-step routes can acknowledge the number of commands GD actually
    // ran. A throttled update must not consume the next recorded boundary.
    double replayHz=0;
    // A TPS bypass runs the physics itself, outside updateEditor.
    bool deferred=false;
    void drive(std::function<void()> const& batch);
    bool stalled();
    unsigned redraw=0;
    std::chrono::steady_clock::time_point progressed{};
    // Set while recording if any physics step runs outside updateEditor.
    bool updating=false,late=false;
    int previousEnd=-1;
    unsigned stalledFrames=0;
    void indexReplay();
    bool acknowledgeFrame(int previousTick);
    bool exhausted()const;
    float replayFrame();
    bool live(GJBaseGameLayer* l)const;
    void finish(std::string msg,bool show=true);
    void importDue();
    void launchMacro(Macro input);
    void record();
    void begin();
    void stop();
    void manualStop(bool died=false);
    void crush();
    void completeRecord();
    void update(float)override;
    void damage();
    void onCommand(float dt);
    void playDirect(forge::Event const& e);
    void playInputs();
    void onPlayerInput(bool down,int key,bool first,bool twoPlayer);
    void onInput(bool down,int key,bool p1,bool direct=false);
    void collision(int p,Box before,Box after,bool hit);

    // Controls
    static Session* make(EditorUI* ui,LevelEditorLayer* layer);
    void onEnter()override;
    void onExit()override;
    ~Session()override;
    int freeID();
    void onOpen(CCObject*);
    void setHUD(std::string msg,ccColor3B color=aqua);
    void makePreview();
    void preview();

    // Placement
    uint64_t stamp()const;
    void removeBatch(CCArray* result);
    short freeHazardLayer()const;
    GameObject* spike(Spot point,Box& hitbox,bool probe=false);
    std::optional<Shape> measure();
    bool build();
    bool place(std::vector<Spot> const& points);
    void sampleGate(int p,Box actual,Step const& ref);
    void findGates();
    bool tighten();
    void discardMiss();
    static constexpr int alphaID=1007;
    static constexpr float alphaStartX=1.f;
    static EffectGameObject* startAlpha(GameObject* o);
    void refreshAlphaLayers();
    bool alphaGroupAvailable();
    bool chooseAlphaLayer();
    GameObject* createStartAlpha();
    unsigned batchSpikeCount()const;
    bool signature(GameObject* o)const;
    bool locked(GameObject* o)const;

    // Trim
    bool collectGroup(Guard const& range);
    bool applyTrim();
    bool currentPaste()const;
    bool masked(GameObject* o)const;
    void resetReduction();
    bool prepare(bool old);
    bool previewTrim();
    void maskCandidates(std::vector<GameObject*>& hazards,int& count,int start);
    bool refine();
    void nextPass(int locked);

    // Timing
    int expectedSteps()const;
    void queueSpecial(Stage kind,int at);
    void startTiming();
    void startBuff();
    void completedTiming(int unknown);
    bool nextTrial();
    std::string progress()const;
    void failRun(std::string message);
    void afterReplay();
    void finishVerified();
    void startPass();
    void audit();
    int publishWindows();
    std::string reportCSV()const;
    void makeTrials();
    void endTrial();

    // Repair
    bool diagnostic()const;
    bool originalJob()const;
    bool checking()const;
    void resetRepairs();
    static bool generated(GameObject* o);
    void rebuildSolids();
    void logHits();
    void beginContacts(PlayerObject* p);
    void inspectCandidates(std::vector<GameObject*>& list,int& count,int start);
    void sampleContacts(PlayerObject* p);
    void finishContacts(PlayerObject* p);
    CCArray* filterBeam(CCArray* hazards,Box beam);
    void findBuried(Guard& route);
    bool reposition(GameObject* o,Spot target);
    bool correctContacts(Guard const& route);
    bool prime();
    bool commitCorrections();

    // Eclipse
    bool strictDamage()const;
    bool enableDamage();
    bool matchPhysics();
    void restoreDamage();
};
} // namespace tf
