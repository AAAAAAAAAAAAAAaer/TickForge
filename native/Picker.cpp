#include "Widgets.hpp"
#include "Library.hpp"
#include <Geode/loader/Dirs.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>

namespace tf {
struct MacroPicker final : Window {
    Session* session=nullptr;
    Library library;
    std::array<Choice,5> rows{};
    Choice previous,next,browse;
    async::TaskHolder<Library> scan;
    async::TaskHolder<Macro> decode;
    async::TaskHolder<geode::utils::file::PickResult> dialog;
    bool busy=false,closed=false;
    bool active()const{
        return !closed && session && current==session && session->mode==Mode::idle &&
               session->level->m_playbackMode==PlaybackMode::Not && !session->ui->m_isPaused;
    }
    CCLabelBMFont* msg=nullptr;
    TextInput* search=nullptr;
    int page=0;
    void message(std::string const& m,ccColor3B color=coral){
        fit(msg,m,.59f,287,color);
    }
    void refresh(){
        int n=int(library.matches.size());
        int last=std::max(0,(n-1)/5);
        page=std::clamp(page,0,last);
        previous.enable(page>0);next.enable(page<last);
        for(int j=0;j<5;++j){
            int at=page*5+j;
            auto const& row=rows[j];
            row.item->setVisible(at<n);
            if(at<n){
                auto const& file=library.files[library.matches[at]];
                auto title=fmt::format("{}.   {}",at+1,file.name);
                fit(row.title,title,.66f,352,pale);
            }
        }
        if(busy)return;
        if(!library.error.empty())message(library.error);
        else if(library.files.empty())message("No saved replays. Use Browse to choose a file.",gold);
        else if(!n)message("No matches. Try a shorter name.",gold);
        else message(fmt::format("{} files     /     Page {} of {}",n,page+1,last+1),muted);
    }
    void turn(CCObject* sender){
        page+=sender==next.item?1:-1;
        refresh();
    }
    void onClose(CCObject* sender)override{
        closed=true;scan.cancel();decode.cancel();dialog.cancel();
        auto owner=session;
        Popup::onClose(sender);
        if(current==owner && owner && owner->mode==Mode::idle)owner->openDelay=1;
    }
    void read(std::filesystem::path path){
        busy=true;
        message("Reading replay... Close to cancel.",aqua);
        // Worker owns only a path and value data. TaskHolder cancels the
        // main-thread continuation when the popup is dismissed.
        decode.spawn(async::runtime().spawnBlocking<Macro>([path=std::move(path)]{
            Macro input;
            if(!input.read(path) && input.error.empty())input.fail("Invalid replay.");
            return input;
        }),[this](Macro input){
            busy=false;
            if(!active())return;
            if(!input.error.empty()){message(input.error);return;}
            if(input.events.empty() || input.events.back().tick>=int(maxSteps)){
                message("Replay exceeds the physics step limit. Export a shorter section.");return;
            }
            auto owner=session;
            if(owner->hasEdits())owner->group=owner->freeID();
            closed=true;scan.cancel();
            Popup::onClose(nullptr);
            owner->launchMacro(std::move(input));
        });
    }
    void chooseFile(CCObject*){
        if(!active() || busy)return;
        using namespace geode::utils;
        busy=true;
        dialog.spawn(file::pick(file::PickMode::OpenFile,file::FilePickOptions{
            .filters={{"Replays",{"*.echo","*.echo.json","*.gdr2","*.gdr.json","*.slc","*.slc1","*.slc2","*.slc3"}},
                      {"All files",{"*"}}}
        }),[this](file::PickResult result){
            busy=false;
            if(!active())return;
            if(!result.isOk()){message("Could not open the file picker. Try a replay folder.");return;}
            if(auto& path=result.unwrap();path)read(std::filesystem::path(path->native()));
            else refresh();
        });
    }
    void loadMacro(CCObject* sender){
        if(!active() || busy)return;
        int i=page*5+static_cast<CCNode*>(sender)->getTag();
        if(i<0 || i>=int(library.matches.size()))return;
        read(library.files[library.matches[i]].path);
    }
    void findFiles(){
        using std::filesystem::path;
        auto mods=path(geode::dirs::getModsSaveDir().native());
        auto persistent=path(geode::dirs::getModPersistentDir().native());
        std::vector<path> folders{mods/"eclipse.eclipse-menu"/"replays",mods/"decks.echo"/"replays",
            mods/"peony.silicate"/"replays",persistent/"peony.silicate"/"replays",
            persistent/"decks.echo"/"replays",mods/"tickforge.tickforge"/"replays"};
        message("Looking for replays...",muted);
        scan.spawn(async::runtime().spawnBlocking<Library>([paths=std::move(folders)]{
            Library result;
            result.scanAll(paths);
            return result;
        }),[this](Library result){
            if(closed || session!=current)return;
            library=std::move(result);
            library.filter(search->getString());page=0;refresh();
        });
    }
    bool setup(Session* s){
        if(!initWindow(418,278))return false;
        session=s;setID("picker"_spr);
        label(m_mainLayer,"Replays",23,254,.60f,gold,103,"bigFont.fnt",0);
        label(m_mainLayer,"Echo   /   Silicate   /   Eclipse",220,254,.55f,muted,168);
        browse=choice("browse"_spr,"Browse",356,254,86,23,menu_selector(MacroPicker::chooseFile),slate,aqua,.64f);
        search=TextInput::create(455.f,"Search by filename","chatFont.fnt");
        search->setFontScale(.85f);search->setPlaceholderScale(.76f);search->setScale(.84f);search->setMaxCharCount(72);
        search->setID("search"_spr);search->setPosition({209,222});m_mainLayer->addChild(search,5);
        search->setCallback([this](std::string const& value){
            library.filter(value);page=0;refresh();
        });
        for(int i=0;i<5;++i){
            rows[i]=choice("tickforge.tickforge/file-"+std::to_string(i),"",209,187-i*32.f,382,28,
                menu_selector(MacroPicker::loadMacro),i%2?slate:ink);
            rows[i].item->setTag(i);
            rows[i].title->setAnchorPoint({0,.5f});rows[i].title->setPositionX(13);
        }
        previous=choice("previous"_spr,"<",36,25,38,23,menu_selector(MacroPicker::turn),slate,aqua,.76f);
        next=choice("next"_spr,">",382,25,38,23,menu_selector(MacroPicker::turn),slate,aqua,.76f);
        msg=label(m_mainLayer,"",209,25,.6f,muted,298);
        msg->setID("picker-status"_spr);
        refresh();findFiles();return true;
    }
};
void pickMacro(Session* s){
    auto a=new MacroPicker;
    if(!a->setup(s)){
        delete a;s->status="Could not open the replay list.";s->openDelay=1;return;
    }
    a->autorelease();a->show();
}
}
