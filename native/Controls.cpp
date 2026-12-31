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

struct Deaths final : Window {
    Session* owner=nullptr;
    size_t index=0;
    CCLabelBMFont *caption,*summary,*position,*motion,*flags;
    Choice prev,next;
    bool valid()const{return owner==current && owner && owner->mode==Mode::idle;}
    void refresh(){
        if(!valid() || owner->incidents.rows.empty()){onClose(nullptr);return;}
        auto& rows=owner->incidents.rows;
        index=std::min(index,rows.size()-1);
        auto& r=rows[index];auto& p=r.state;
        prev.enable(index>0);next.enable(index+1<rows.size());
        fit(caption,fmt::format("Death {} / {}     P{}   F{}-{}",index+1,rows.size(),r.player+1,r.first,r.last),.79f,315,gold);
        auto subject=r.uid<0?std::string("Unidentified solid or boundary"):
            fmt::format("{}   Object {}   UID {}",r.generated?"Generated":"Original or other group",r.type,r.uid);
        fit(summary,subject,.67f,334,r.generated?gold:coral);
        fit(position,fmt::format("{}   X {:.4f}   Y {:.4f}   Angle {:.2f}",p.mode,p.x,p.y,p.angle),.64f,337,pale);
        fit(motion,fmt::format("Vx {:.4f}   Vy {:.4f}   Gravity {:.4f}",p.vx,p.vy,p.gravity),.63f,337,pale);
        fit(flags,fmt::format("{}   {}   {}   Speed {:.3f}   Size {:.2f}",p.dual?"Dual":"Solo",
            p.flipped?"Inverted":"Normal",p.grounded?"Ground":"Air",p.speed,p.size),.62f,337,sky);
    }
    void turn(CCObject* sender){
        if(!valid())return;
        if(sender==prev.item && index)--index;
        if(sender==next.item)++index;
        refresh();
    }
    void remove(CCObject* sender){
        if(!valid())return;
        if(static_cast<CCNode*>(sender)->getTag()==1)owner->incidents.clear();
        else owner->incidents.remove(index);
        owner->drawIncidents();refresh();
    }
    bool setup(Session* s){
        if(!initWindow(382,221))return false;
        owner=s;setID("deaths-panel"_spr);
        caption=label(m_mainLayer,"",191,197,.72f,gold,315);
        band(191,127,352,106);
        summary=label(m_mainLayer,"",191,165,.65f,coral,337);
        position=label(m_mainLayer,"",191,140,.65f,pale,337);
        motion=label(m_mainLayer,"",191,117,.65f,pale,337);
        flags=label(m_mainLayer,"",191,93,.65f,sky,337);
        label(m_mainLayer,"Removing markers leaves the level and check result unchanged.",191,59,.54f,muted,341);
        prev=choice("prev-death"_spr,"<",37,28,41,25,menu_selector(Deaths::turn));
        next=choice("next-death"_spr,">",345,28,41,25,menu_selector(Deaths::turn));
        choice("remove-death"_spr,"Remove marker",126,28,117,25,menu_selector(Deaths::remove));
        choice("clear-deaths"_spr,"Clear all",254,28,117,25,menu_selector(Deaths::remove),slate,coral).item->setTag(1);
        refresh();return true;
    }
};

struct Sheet final : Window {
    Session* s=nullptr;
    TextInput *group=nullptr,*rate=nullptr,*margin=nullptr,*spacing=nullptr;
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
        input->setPosition({x,155});input->setScale(.76f);m_mainLayer->addChild(input,5);
        return input;
    }
    int value(TextInput* entry)const{
        auto const& str=entry->getString();int x=0;
        auto [end,ec]=std::from_chars(str.data(),str.data()+str.size(),x);
        return ec==std::errc() && end==str.data()+str.size()?x:0;
    }
    bool save(bool needsGroup=true){
        if(!valid())return false;
        if(!rate)return true; // Results page. Settings were saved earlier.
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
        int gap=value(spacing);
        if(gap<minSpacing || gap>maxSpacing){
            noteText(fmt::format("Spacing must be {} to {} percent of the player size.",minSpacing,maxSpacing),coral);return false;
        }
        bool changed=s->tps!=t || s->spikeSpacing!=gap || s->routeOnly!=only || s->releases!=includeUp ||
            s->spikeMargin!=*distance || (!s->hasEdits() && s->group!=g);
        if(!s->hasEdits())s->group=g;
        if(changed)s->resume.clear();
        if(s->reportReady && changed){
            s->reportReady=s->hasBaseline=false;s->windows.clear();
            s->status="Settings changed. Press Buff to apply them.";
        }
        s->tps=t;s->routeOnly=only;s->releases=includeUp;
        auto mod=Mod::get();
        if(s->spikeMargin!=*distance){
            s->spikeMargin=*distance;
            mod->setSettingValue<double>("spike-margin",*distance/1000.);
        }
        if(s->spikeSpacing!=gap){
            s->spikeSpacing=gap;
            mod->setSettingValue<int64_t>("spike-spacing",gap);
        }
        mod->setSavedValue("tps",t);
        mod->setSavedValue("releases",includeUp);
        mod->setSavedValue("route-only",only);
        return true;
    }
    void apply(CCObject*){
        if(!save(false))return;
        noteText(fmt::format("Saved. Margin {:.3f} units, spacing {}%.{}",s->spikeMargin/1000.,s->spikeSpacing,
            s->spikeSpacing>95?" The player may fit through the gaps.":""),s->spikeSpacing>95?gold:aqua);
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
        if(!save())return;
        if(!s->buff()){noteText(s->status,coral);return;}
        onClose(nullptr);
    }
    void resetField(CCObject* sender){
        if(!valid() || !margin)return;
        if(static_cast<CCNode*>(sender)->getID()=="reset-spacing"_spr)spacing->setString(std::to_string(defaultSpacing));
        else margin->setString(fmt::format("{:.3f}",defaultMargin/1000.));
        apply(nullptr);
    }
    void deaths(CCObject*){
        if(!valid())return;
        if(s->incidents.rows.empty()){noteText("No death markers on this route.",aqua);return;}
        auto popup=new Deaths;
        if(!popup->setup(s)){delete popup;return;}
        popup->autorelease();popup->show();
    }
    void check(CCObject* sender){
        bool repair=static_cast<CCNode*>(sender)->getID()=="recheck"_spr;
        if(!save(repair))return;
        if(!s->recheck(repair)){noteText(s->status,coral);return;}
        onClose(nullptr);
    }
    void trim(CCObject*){
        if(only){noteText("Choose a timing test before trimming.",gold);return;}
        if(!save() || stale)return;
        if(!s->previewTrim()){noteText(s->status,coral);return;}
        auto msg=fmt::format("Test <cy>{}</c> corridor spikes in group <cy>{}</c>? "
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
        auto guide="Import <cy>Echo (.echo, .echo.json)</c>, <cy>Silicate (.slc)</c> or <cy>Eclipse (.gdr2)</c>. "
            "Spike margin sets the gap from the recorded hitbox.\n\n"
            "<cy>Buff</c> runs everything: it scans the route, places spikes, times every click, repairs and verifies. "
            "Spacing sets the gap between spikes. Check scans without edits. "
            "Use a dedicated group on a copy. Stop keeps edits. Undo reverses changes. "
            "1F means both adjacent shifts and a skipped press failed.";
        FLAlertLayer::create(nullptr,"TickForge",guide,"OK",nullptr,368.f)->show();
    }
    void showOther(CCObject*);
    void setupFields(){
        bool edited=s->hasEdits();
        bool empty=s->tape.steps.empty();
        constexpr float column[]{63,160.3f,257.7f,355};
        const char* names[]{"Group ID","Target TPS","Spike margin","Spacing %"};
        for(int i=0;i<4;++i){
            band(column[i],156,93,80);
            label(m_mainLayer,names[i],column[i],183,.34f,sky,84,"bigFont.fnt");
        }
        group=number("group"_spr,s->group,column[0],4);
        group->setEnabled(!edited);
        rate=number("rate"_spr,s->tps,column[1],6);
        margin=number("spike-margin"_spr,0,column[2],6);
        margin->setCommonFilter(CommonFilter::UFloat);
        margin->setString(fmt::format("{:.3f}",s->spikeMargin/1000.));
        spacing=number("spike-spacing"_spr,s->spikeSpacing,column[3],3);
        if(!edited)choice("free"_spr,"Free group",column[0],129,81,19,menu_selector(Sheet::chooseFree),slate,aqua,.58f);
        else label(m_mainLayer,"In use",column[0],129,.56f,muted,84);
        auto matchButton=choice("match"_spr,"Match",column[1],129,81,19,menu_selector(Sheet::match),slate,aqua,.58f);
        matchButton.enable(s->rate>0 && !stale);
        choice("reset-margin"_spr,"Reset",column[2],129,81,19,menu_selector(Sheet::resetField),slate,gold,.57f);
        choice("reset-spacing"_spr,"Reset",334,129,39,19,menu_selector(Sheet::resetField),slate,gold,.57f);
        choice("apply"_spr,"Apply",376,129,39,19,menu_selector(Sheet::apply),slate,aqua,.57f);
        band(209,87,385,47);
        modes[0]=choice("presses"_spr,"Presses",84,96,120,21,menu_selector(Sheet::selectScope));
        modes[1]=choice("both"_spr,"Presses + releases",209,96,120,21,menu_selector(Sheet::selectScope));
        modes[2]=choice("route"_spr,"Route only",334,96,120,21,menu_selector(Sheet::selectScope));
        scopeHint=label(m_mainLayer,"",209,74,.54f,pale,360);
        updateScope();
        auto guide=empty?"Import Echo (.echo), Silicate (.slc) or Eclipse (.gdr2).":
            stale?"Level changed. Buff scans the new route, then rebuilds the spikes.":
            "Buff does everything in one press. Check only scans.";
        label(m_mainLayer,guide,209,53,.53f,gold,382);
        if(empty){
            action("record"_spr,"Record",117,28,161,menu_selector(Sheet::capture));
            action("import"_spr,"Import macro",298,28,169,menu_selector(Sheet::pick),false);
        }else{
            if(edited || s->reportReady)choice("report"_spr,"Results",46,28,58,25,menu_selector(Sheet::showOther));
            else choice("record"_spr,"Record",46,28,58,25,menu_selector(Sheet::capture));
            choice("import"_spr,"Import",109,28,58,25,menu_selector(Sheet::pick));
            choice("trim"_spr,"Trim",165,28,45,25,menu_selector(Sheet::trim),slate,gold).enable(!stale);
            choice("check"_spr,"Check",221,28,57,25,menu_selector(Sheet::check),slate,aqua);
            choice("recheck"_spr,"Recheck",289,28,68,25,menu_selector(Sheet::check),slate,gold);
            choice("build"_spr,"Buff",365,28,70,25,menu_selector(Sheet::build),aqua,ink);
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
        if(csv.empty()){noteText("No current timing report. Press Buff first.",coral);return;}
        if(geode::utils::clipboard::write(csv))noteText("Timing CSV copied. Paste into a spreadsheet.",aqua);
        else noteText("Clipboard unavailable. Try again.",coral);
    }
    void setupResults(){
        auto layer=s->hazardLayer?fmt::format("   /   Layer {}",s->hazardLayer):std::string{};
        auto details=fmt::format("Group {}{}   /   {} TPS   /   1F = {:.6f} ms",s->group,layer,s->tps,1000.0/s->tps);
        if(s->rate && s->rate!=s->tps)details=fmt::format("Group {}{}   /   {} TPS recorded   /   {} TPS target",s->group,layer,s->rate,s->tps);
        if(s->checks.size()>3 && s->reportReady)details=fmt::format("Group {}   /   {} TPS   /   {} resumes   /   {} ticks saved",s->group,s->tps,s->lastResumes,s->lastReused);
        label(m_mainLayer,details,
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
                label(m_mainLayer,fmt::format("{} resumes  /  {} ticks saved  /  {} fallbacks",s->lastResumes,s->lastReused,s->lastFallbacks),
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
                "Press Buff to run the whole cycle again.";
            label(m_mainLayer,headline,209,149,.49f,s->reportReady?aqua:gold,346,"bigFont.fnt");
            label(m_mainLayer,info,209,124,.61f,pale,354);
            label(m_mainLayer,fmt::format("{} ticks   /   {:.3f} seconds   /   {}",s->tape.steps.size(),
                s->tape.clock,pressCount(s->tape.presses())),209,100,.59f,muted,353);
            label(m_mainLayer,"Use Undo in the editor to reverse changes.",209,58,.52f,muted,360);
        }
        choice("record"_spr,"New route",50.5f,28,68,26,menu_selector(Sheet::capture));
        choice("import"_spr,"Import",117,28,56,26,menu_selector(Sheet::pick));
        choice("options"_spr,"Options",179.6f,28,60,26,menu_selector(Sheet::showOther));
        choice("check"_spr,"Check",240.2f,28,52,26,menu_selector(Sheet::check),slate,aqua);
        choice("recheck"_spr,"Recheck",304.8f,28,68,26,menu_selector(Sheet::check),slate,gold);
        choice("build"_spr,"Buff",372.4f,28,58,26,menu_selector(Sheet::build),aqua,ink);
    }
    bool setup(Session* owner,bool options=false){
        if(!initWindow(418,278))return false;
        s=owner;includeUp=s->releases;only=s->routeOnly;
        auto snapshot=s->hasEdits()?s->builtStamp:s->recordStamp;
        stale=!s->tape.steps.empty() && snapshot && snapshot!=s->stamp();
        if(stale){
            s->reportReady=s->hasBaseline=false;s->windows.clear();
            s->status="Level changed. Press Buff to rescan and rebuild.";
        }
        setID("control-panel"_spr);
        label(m_mainLayer,"TickForge",26,254,.64f,gold,135,"bigFont.fnt",0);
        label(m_mainLayer,Mod::get()->getVersion().toNonVString(),166,254,.49f,muted,73);
        auto phase=stale?"Level changed":options?"Options":s->reportReady?"Verified":
            s->hasEdits()?"Needs check":s->tape.steps.empty()?"Capture":"Route ready";
        auto tint=stale?coral:!options && s->reportReady?aqua:sky;
        if(s->incidents.rows.empty())label(m_mainLayer,phase,355,254,.38f,tint,146,"bigFont.fnt",1);
        else choice("deaths"_spr,fmt::format("Deaths ({})",s->incidents.rows.size()),291,254,125,23,menu_selector(Sheet::deaths),slate,coral);
        choice("help"_spr,"?",386,254,30,23,menu_selector(Sheet::help),slate,aqua,.78f);
        band(209,219,385,33);
        note=label(m_mainLayer,"",209,219,.6f,pale,365);
        note->setID("status"_spr);
        noteText(s->status,stale?coral:s->reportReady?aqua:pale);
        if((s->hasEdits() || s->reportReady) && !options)setupResults();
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
