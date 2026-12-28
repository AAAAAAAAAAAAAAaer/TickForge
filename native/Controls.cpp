#include "Widgets.hpp"
#include <charconv>
#include <Geode/utils/general.hpp>

namespace tf {
namespace {
constexpr int pageSize=5;
struct ReportRow {
    CCLabelBMFont *frame,*seconds,*input,*result;
    void clear(){
        for(auto node:{frame,seconds,input,result})node->setString("");
    }
    void show(Session const& session,Check const& check){
        auto event=session.tape.inputs[check.event];
        auto key=event.key==1?"Jump":event.key==2?"Left":"Right";
        auto edge=check.clicks>1?fmt::format("Swift x{}",check.clicks):std::string(event.down?"press":"release");
        bool tight=check.oneFrame(session.guarded);
        std::string outcome;
        if(tight)outcome=check.repaired?"1F fixed":"1F";
        else if(check.early==Result::unavailable || check.late==Result::unavailable)outcome="Off grid";
        else{
            auto append=[&](std::string_view what){if(!outcome.empty())outcome+=" + ";outcome+=what;};
            if(check.early==Result::open)append("Early");
            if(check.late==Result::open)append("Late");
            if(check.skipped==Result::open)append("Skip");
            if(outcome.empty())outcome="Incomplete";
        }
        fit(frame,fmt::format("F{}",event.tick),.60f,66,pale);
        fit(seconds,fmt::format("{:.6f}",session.tape.steps[event.tick].time),.60f,72,pale);
        fit(input,fmt::format("P{} {} {}",event.p1?1:2,key,edge),.60f,112,check.clicks>1?gold:pale);
        fit(result,outcome,.60f,98,tight?aqua:gold);
    }
};

struct Sheet final : Window {
    Session* s=nullptr;
    TextInput *group=nullptr,*rate=nullptr,*margin=nullptr;
    CCLabelBMFont *note=nullptr,*scopeHint=nullptr,*counter=nullptr,*subtitle=nullptr;
    std::array<ReportRow,pageSize> rows{};
    std::array<Choice,3> modes{};
    Choice previous,next,filter;
    int page=0;
    bool includeUp=false,only=false,all=false,stale=false;
    bool valid()const{
        return s && s==current && s->mode==Mode::idle && !s->ui->m_isPaused &&
               s->level->m_playbackMode==PlaybackMode::Not;
    }
    void noteText(std::string const& text,ccColor3B color){
        fit(note,text,.66f,360,color);
    }
    TextInput* number(std::string id,int value,float x,int digits){
        auto input=TextInput::create(107.f,"-");
        input->setCommonFilter(CommonFilter::Uint);input->setMaxCharCount(digits);
        input->setString(value?std::to_string(value):"");input->setID(std::move(id));
        input->setPosition({x,155});input->setScale(.79f);m_mainLayer->addChild(input,5);
        return input;
    }
    int value(TextInput* entry)const{
        auto const& str=entry->getString();int x=0;
        auto [end,ec]=std::from_chars(str.data(),str.data()+str.size(),x);
        return ec==std::errc() && end==str.data()+str.size()?x:0;
    }
    bool save(bool needsGroup=true){
        if(!valid())return false;
        if(!rate)return true;
        int g=value(group),t=value(rate);
        if((g<1 || g>9999) && (needsGroup || g || !group->getString().empty())){
            noteText("Enter a group from 1 to 9999 or use Free.",coral);return false;
        }
        if(t<1 || t>maxTPS){
            noteText("Target TPS must be between 1 and 999999.",coral);return false;
        }
        auto distance=parseMargin(margin->getString());
        if(!distance){
            noteText("Spike margin must be 0 to 30, with up to 3 decimals.",coral);return false;
        }
        bool changed=s->tps!=t || s->routeOnly!=only || s->releases!=includeUp ||
            s->spikeMargin!=*distance || (!s->hasEdits() && s->group!=g);
        if(!s->hasEdits())s->group=g;
        if(changed)s->resume.clear();
        if(s->reportReady && changed){
            s->reportReady=s->hasBaseline=false;s->windows.clear();
            s->status="Test settings changed. Recheck this route.";
        }
        s->tps=t;s->routeOnly=only;s->releases=includeUp;
        auto mod=Mod::get();
        if(s->spikeMargin!=*distance){
            s->spikeMargin=*distance;
            mod->setSettingValue<double>("spike-margin",*distance/1000.);
        }
        mod->setSavedValue("tps",t);
        mod->setSavedValue("releases",includeUp);
        mod->setSavedValue("route-only",only);
        return true;
    }
    void apply(CCObject*){
        if(!save(false))return;
        noteText(fmt::format("Saved. Spike margin is {:.3f} editor units.",s->spikeMargin/1000.),aqua);
    }
    void updateScope(){
        int active=only?2:includeUp?1:0;
        for(int i=0;i<3;++i)modes[i].select(i==active);
        auto msg=only?"Verify the route with damage on. Skip timing tests.":
            includeUp?"Test early and late presses and releases, plus skipped presses.":
            "Try each press one tick early, one tick late and skipped.";
        fit(scopeHint,msg,.58f,360,pale);
    }
    void selectScope(CCObject* sender){
        only=sender==modes[2].item;includeUp=sender==modes[1].item;
        updateScope();
    }
    void chooseFree(CCObject*){
        if(!valid() || s->hasEdits())return;
        auto id=s->freeID();
        if(!id){noteText("No free group found. Choose a dedicated group.",coral);return;}
        group->setString(std::to_string(id));
        noteText(fmt::format("Group {} is free.",id),aqua);
    }
    void match(CCObject*){
        if(!valid() || !s->rate)return;
        if(s->rate>maxTPS){noteText("The measured rate exceeds 999999 TPS.",coral);return;}
        rate->setString(std::to_string(s->rate));
        noteText(fmt::format("Matched {} TPS     /     One tick is {:.6f} ms",s->rate,1000./s->rate),aqua);
    }
    void capture(CCObject*){
        if(!save(false))return;
        auto owner=s;
        if(owner->hasEdits())owner->group=owner->freeID();
        onClose(nullptr);owner->record();
    }
    void pick(CCObject*){
        if(!save(false))return;
        auto owner=s;onClose(nullptr);pickMacro(owner);
    }
    void build(CCObject*){
        if(!save() || stale || s->hasEdits())return;
        if(!s->prime() || (!s->repairOnly && !s->build())){noteText(s->status,coral);return;}
        auto owner=s;
        onClose(nullptr);owner->startBuff();
    }
    void check(CCObject*){
        if(!save() || stale)return;
        if(!s->recheck()){noteText(s->status,coral);return;}
        onClose(nullptr);
    }
    void trim(CCObject*){
        if(only){noteText("Choose a timing test before trimming.",gold);return;}
        if(!save() || stale)return;
        if(!s->previewTrim()){noteText(s->status,coral);return;}
        auto msg=fmt::format("Test <cy>{}</c> hidden spikes in group <cy>{}</c>? "
            "Trim can open gaps. Use a dedicated group. Older spikes have no ownership tag.\n\n"
            "Only the tested {} are protected. Undo restores the removed spikes.",
            s->eligible.size(),s->group,includeUp?"presses and releases":"presses");
        geode::createQuickPopup("Trim group",msg,"Cancel","Test + trim",
            [sheet=Ref<Sheet>(this),owner=s](FLAlertLayer*,bool yes){
                if(current!=owner || owner->mode!=Mode::idle)return;
                if(!yes || !sheet->valid()){owner->resetReduction();return;}
                if(!owner->prepare(true)){sheet->noteText(owner->status,coral);return;}
                sheet->onClose(nullptr);owner->startPass();
            },true,false);
    }
    void help(CCObject*){
        auto guide=s->hasEdits()?
            "<cy>1F</c> means the recorded route survived and adjacent ticks failed. A press must also fail when skipped. "
            "F counts physics steps from zero. Swift groups presses on one button in a step.\n\n"
            "Early, Late and Skip show what survived. Off grid means an exact shift was unavailable. "
            "Recheck runs without editing.":
            "Use a <cy>copy</c> of your level. Record a playtest and press Stop, or import an Eclipse replay. "
            "Spike margin sets the minimum gap from your hitbox in editor units. Lower it for tighter timing.\n\n"
            "Buff adds hidden spikes on a free layer. Select an existing corridor group to repair it. "
            "It can move or remove hazards. Stop keeps edits. Use Undo for each change.";
        FLAlertLayer::create(nullptr,"TickForge",guide,"OK",nullptr,368.f)->show();
    }
    void showOther(CCObject*);
    void setupFields(){
        bool edited=s->hasEdits();
        bool empty=s->tape.steps.empty();
        for(int i=0;i<3;++i){
            float x=79+130*i;
            band(x,156,124,80);
            label(m_mainLayer,i==0?"Group ID":i==1?"Target TPS":"Spike margin",x,183,.37f,sky,112,"bigFont.fnt");
        }
        group=number("group"_spr,s->group,79,4);
        group->setEnabled(!edited);
        rate=number("rate"_spr,s->tps,209,6);
        margin=number("spike-margin"_spr,0,339,6);
        margin->setCommonFilter(CommonFilter::UFloat);
        margin->setString(fmt::format("{:.3f}",s->spikeMargin/1000.));
        if(!edited)choice("free"_spr,"Free group",79,129,103,19,menu_selector(Sheet::chooseFree),slate,aqua,.58f);
        else label(m_mainLayer,"In use",79,129,.56f,muted,84);
        auto matchButton=choice("match"_spr,"Match",209,129,103,19,menu_selector(Sheet::match),slate,aqua,.58f);
        matchButton.enable(s->rate>0 && !stale);
        choice("apply"_spr,"Apply settings",339,129,103,19,menu_selector(Sheet::apply),slate,aqua,.58f);
        band(209,87,385,47);
        modes[0]=choice("presses"_spr,"Presses",84,96,120,21,menu_selector(Sheet::selectScope));
        modes[1]=choice("both"_spr,"Presses + releases",209,96,120,21,menu_selector(Sheet::selectScope));
        modes[2]=choice("route"_spr,"Route only",334,96,120,21,menu_selector(Sheet::selectScope));
        scopeHint=label(m_mainLayer,"",209,74,.54f,pale,360);
        updateScope();
        auto guide=empty?"Record to measure TPS. The target sets the test interval.":
            edited?"Recheck tests the current level without moving or adding spikes.":
            s->contacts.empty()?"Buff adds hidden spikes. Use a copy. Undo removes the batch.":
            "Buff can move or remove existing hazards. Use a copy of the level.";
        label(m_mainLayer,stale?"Record again or import a replay to use this level.":guide,209,53,.54f,gold,382);
        if(empty || stale){
            action("record"_spr,"Record",117,28,161,menu_selector(Sheet::capture));
            action("import"_spr,"Import macro",298,28,169,menu_selector(Sheet::pick),false);
        }else{
            if(edited)choice("report"_spr,"Results",59,28,84,26,menu_selector(Sheet::showOther));
            else choice("record"_spr,"Record",59,28,84,26,menu_selector(Sheet::capture));
            choice("import"_spr,"Import",148,28,79,26,menu_selector(Sheet::pick));
            choice("trim"_spr,"Trim",234,28,77,26,menu_selector(Sheet::trim),slate,gold);
            if(edited)action("recheck"_spr,"Recheck",341,28,118,menu_selector(Sheet::check));
            else action("build"_spr,"Buff",341,28,118,menu_selector(Sheet::build));
        }
    }
    void updateRows(){
        auto n=int(all?s->checks.size():s->windows.size());
        int last=std::max(0,(n-1)/pageSize);
        page=std::clamp(page,0,last);
        previous.enable(page>0);next.enable(page<last);
        fit(counter,fmt::format("{}/{}  ({} rows)",page+1,last+1,n),.56f,77,muted);
        filter.select(!all);
        fit(filter.title,all?"Show 1F only":"Show all",.54f,93,all?pale:ink);
        for(int j=0;j<pageSize;++j){
            auto& row=rows[j];int i=pageSize*page+j;
            if(i>=n){row.clear();continue;}
            row.show(*s,s->checks[all?i:s->windows[i]]);
        }
        fit(subtitle,all?"All inputs":"1F windows",.51f,90,sky);
    }
    void toggleFilter(CCObject*){all=!all;page=0;updateRows();}
    void turn(CCObject* sender){page+=sender==next.item?1:-1;updateRows();}
    void copyReport(CCObject*){
        if(!valid())return;
        auto csv=s->reportCSV();
        if(csv.empty()){noteText("No current timing report. Run Recheck first.",coral);return;}
        if(geode::utils::clipboard::write(csv))noteText("Timing CSV copied. Paste into a spreadsheet.",aqua);
        else noteText("Clipboard unavailable. Try again.",coral);
    }
    void setupResults(){
        auto layer=s->hazardLayer?fmt::format("   /   Layer {}",s->hazardLayer):std::string{};
        label(m_mainLayer,fmt::format("Group {}{}   /   {} TPS   /   1F = {:.6f} ms",s->group,layer,s->tps,1000.0/s->tps),
            173,190,.56f,muted,306);
        auto copy=choice("copy-report"_spr,"Copy CSV",365,190,72,21,menu_selector(Sheet::copyReport),slate,aqua,.56f);
        copy.enable(!stale && s->reportReady && !s->checks.empty());
        band(209,125,385,106);
        if(s->reportReady && !s->checks.empty()){
            constexpr float x[]{58,131,227,340};
            const char* headers[]{"Frame","Seconds","Input","Result"};
            for(int i=0;i<4;++i)label(m_mainLayer,headers[i],x[i],165,.32f,sky,72,"bigFont.fnt");
            for(int i=0;i<pageSize;++i){
                float y=147-i*16.f;
                auto cell=[&](float pos){return label(m_mainLayer,"",pos,y,.55f,pale,98);};
                rows[i]={cell(x[0]),cell(x[1]),cell(x[2]),cell(x[3])};
            }
            if(s->checks.size()<=3){
                label(m_mainLayer,"1F means both shifts failed. A press also had to fail when skipped.",
                    209,86,.52f,muted,362);
            }
            subtitle=label(m_mainLayer,"",58,58,.56f,sky,82);
            counter=label(m_mainLayer,"",198,58,.56f,muted,75);
            previous=choice("previous"_spr,"<",140,58,33,20,menu_selector(Sheet::turn),slate,aqua,.67f);
            next=choice("next"_spr,">",256,58,33,20,menu_selector(Sheet::turn),slate,aqua,.67f);
            filter=choice("filter"_spr,"",347,58,103,20,menu_selector(Sheet::toggleFilter));
            all=s->windows.empty();
            updateRows();
            if(s->windows.empty() || s->windows.size()==s->checks.size()){
                filter.item->setVisible(false);
                label(m_mainLayer,fmt::format("{} {}",s->checks.size(),s->checks.size()==1?"input":"inputs"),347,58,.51f,muted,95);
            }
        }else{
            auto headline=s->reportReady?"Route verified":"No verified result";
            auto info=s->reportReady?
                (s->routeOnly?"Timing tests were off. Use Options to check presses.":"No inputs were selected for timing checks."):
                (stale?"Capture another route after editing the level.":"Use Recheck to test the edits without changing the level.");
            label(m_mainLayer,headline,209,149,.49f,s->reportReady?aqua:gold,346,"bigFont.fnt");
            label(m_mainLayer,info,209,124,.61f,pale,354);
            label(m_mainLayer,fmt::format("{} ticks   /   {:.3f} seconds   /   {}",s->tape.steps.size(),
                s->tape.clock,pressCount(s->tape.presses())),209,100,.59f,muted,353);
            label(m_mainLayer,"Use Undo in the editor to reverse changes.",209,58,.52f,muted,360);
        }
        choice("record"_spr,"New route",59,28,85,26,menu_selector(Sheet::capture));
        choice("import"_spr,"Import",147,28,77,26,menu_selector(Sheet::pick));
        auto settings=choice("options"_spr,"Options",235,28,83,26,menu_selector(Sheet::showOther));
        settings.enable(!stale);
        if(!stale)action("recheck"_spr,"Recheck",342,28,117,menu_selector(Sheet::check));
        else label(m_mainLayer,"Level changed",342,28,.55f,coral,108);
    }
    bool setup(Session* owner,bool options=false){
        if(!initWindow(418,278))return false;
        s=owner;includeUp=s->releases;only=s->routeOnly;
        auto snapshot=s->hasEdits()?s->builtStamp:s->recordStamp;
        stale=!s->tape.steps.empty() && snapshot && snapshot!=s->stamp();
        if(stale){
            s->reportReady=s->hasBaseline=false;s->windows.clear();
            s->status="Level changed. Record a fresh route to verify timing.";
        }
        setID("control-panel"_spr);
        label(m_mainLayer,"TickForge",26,254,.64f,gold,135,"bigFont.fnt",0);
        label(m_mainLayer,"v1.9.1",159,254,.54f,muted,49);
        auto phase=stale?"Level changed":options?"Options":s->reportReady?"Verified":
            s->hasEdits()?"Needs check":s->tape.steps.empty()?"Capture":"Route ready";
        auto tint=stale?coral:!options && s->reportReady?aqua:sky;
        label(m_mainLayer,phase,355,254,.38f,tint,153,"bigFont.fnt",1);
        choice("help"_spr,"?",386,254,30,23,menu_selector(Sheet::help),slate,aqua,.78f);
        band(209,219,385,33);
        note=label(m_mainLayer,"",209,219,.6f,pale,365);
        note->setID("status"_spr);
        noteText(s->status,stale?coral:s->reportReady?aqua:pale);
        if(s->hasEdits() && !options)setupResults();
        else setupFields();
        return true;
    }
};

void showSheet(Session* s,bool options){
    auto a=new Sheet;
    if(!a->setup(s,options)){delete a;return;}
    a->autorelease();a->show();
}
void Sheet::showOther(CCObject*){
    if(!valid())return;
    bool options=!rate;
    auto owner=s;onClose(nullptr);
    showSheet(owner,options);
}
}
void panel(Session* s){showSheet(s,false);}
} // namespace tf
