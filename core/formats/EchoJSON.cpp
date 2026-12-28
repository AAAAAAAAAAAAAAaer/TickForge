#include "Reader.hpp"
#include <charconv>
#include <locale>
#include <sstream>

namespace forge::formats {
namespace {
// Streaming reader for the two Echo JSON schemas. Keep only the current
// input and the decoded event list, even for very large debug exports.
class Json {
    std::string_view data;
    void ws(){while(!data.empty() && (data[0]==' ' || data[0]=='\t' || data[0]=='\n' || data[0]=='\r'))data.remove_prefix(1);}
    bool eat(char c){
        ws();
        if(data.empty() || data.front()!=c)return false;
        data.remove_prefix(1);return true;
    }
    bool token(std::string_view v){
        ws();
        if(!data.starts_with(v))return false;
        data.remove_prefix(v.size());return true;
    }
    bool string(std::string* dest=nullptr){
        if(!eat('"'))return false;
        if(dest)dest->clear();
        while(!data.empty()){
            unsigned char c=data.front();data.remove_prefix(1);
            if(c=='"')return true;
            if(c<32)return false;
            if(c=='\\'){
                if(data.empty())return false;
                c=data.front();data.remove_prefix(1);
                if(c=='u'){
                    auto value=[&]()->int{
                        if(data.size()<4)return -1;
                        unsigned n=0;
                        auto [end,ec]=std::from_chars(data.data(),data.data()+4,n,16);
                        if(ec!=std::errc{} || end!=data.data()+4)return -1;
                        data.remove_prefix(4);return int(n);
                    };
                    int u=value();
                    if(u<0 || (u>=0xdc00 && u<0xe000))return false;
                    if(u>=0xd800 && u<0xdc00){
                        if(!data.starts_with("\\u"))return false;
                        data.remove_prefix(2);
                        int trail=value();
                        if(trail<0xdc00 || trail>=0xe000)return false;
                        u=0x10000+((u-0xd800)<<10)+(trail-0xdc00);
                    }
                    if(dest){
                        if(u>=0x10000)dest->push_back(char(0xf0|(u>>18)));
                        if(u>=0x800)dest->push_back(char((u>=0x10000?0x80:0xe0)|((u>>12)&63)));
                        if(u>=0x80)dest->push_back(char((u>=0x800?0x80:0xc0)|((u>>6)&63)));
                        dest->push_back(char(u>=128?0x80|(u&63):u));
                    }
                    continue;
                }
                constexpr std::string_view escapes="\"\\/bfnrt",chars="\"\\/\b\f\n\r\t";
                auto k=escapes.find(char(c));
                if(k==std::string_view::npos)return false;
                c=chars[k];
            }
            if(dest)dest->push_back(char(c));
        }
        return false;
    }
    std::string_view numeric(){
        ws();
        auto start=data;
        auto take=[&](char c){if(data.empty() || data.front()!=c)return false;data.remove_prefix(1);return true;};
        auto digits=[&](){
            size_t n=data.size();
            while(!data.empty() && data[0]>='0' && data[0]<='9')data.remove_prefix(1);
            return data.size()!=n;
        };
        take('-');
        if(!take('0') && !digits())return {};
        if(take('.') && !digits())return {};
        if(take('e') || take('E')){
            if(!take('-'))take('+');
            if(!digits())return {};
        }
        return start.substr(0,start.size()-data.size());
    }
    template<class T> bool integer(T& n){
        auto s=numeric();
        if(s.empty() || s[0]=='-')return false;
        auto [end,ec]=std::from_chars(s.data(),s.data()+s.size(),n);
        return ec==std::errc{} && end==s.data()+s.size();
    }
    bool boolean(bool& value){
        if(token("true")){value=true;return true;}
        if(token("false")){value=false;return true;}
        return false;
    }
    bool object(auto visit){
        if(!eat('{'))return false;
        if(eat('}'))return true;
        std::string key;
        do{
            if(!string(&key) || !eat(':') || !visit(key))return false;
        }while(eat(','));
        return eat('}');
    }
    bool array(auto visit){
        if(!eat('['))return false;
        if(eat(']'))return true;
        do{if(!visit())return false;}while(eat(','));
        return eat(']');
    }
    bool skip(int depth=0){
        ws();
        if(depth>32 || data.empty())return false;
        switch(data[0]){
            case '{':return object([&](auto const&){return skip(depth+1);});
            case '[':return array([&]{return skip(depth+1);});
            case '"':return string();
            default:return token("true") || token("false") || token("null") || !numeric().empty();
        }
    }
    bool action(Macro& out,bool old){
        Event e{0,1,true,false,true};
        bool p2=false,frame=false,edge=false,player=false,keySeen=false;
        if(out.events.size()>=maxInputs)return false;
        if(!object([&](std::string const& key){
            if(key==(old?"Frame":"frame"))return !frame && (frame=integer(e.tick));
            if(key==(old?"Hold":"holding"))return !edge && (edge=boolean(e.down));
            if(key==(old?"Player 2":"player_2"))return !player && (player=boolean(p2));
            if(key=="button")return !keySeen && (keySeen=integer(e.key)) && e.key>=1 && e.key<=3;
            return skip();
        }) || !frame || !edge || (old && !player))return false;
        e.p1=!p2;out.events.push_back(e);
        return true;
    }
public:
    explicit Json(std::string_view v):data(v){}
    bool parse(Macro& out){
        bool events=false,old=false,rate=false,offset=false;
        bool valid=object([&](std::string const& key){
            if(key=="inputs" || key=="Echo Replay"){
                if(events)return false;
                events=true;old=key!="inputs";
                return array([&]{return action(out,old);});
            }
            if(key=="fps" || key=="FPS" || key=="tps"){
                if(rate)return false;
                auto number=numeric();
                if(number.empty() || number.size()>64)return false;
                std::istringstream input{std::string(number)};
                input.imbue(std::locale::classic());
                rate=bool(input>>out.rate) && input.eof();return rate;
            }
            if(key=="Starting Frame")return !offset && (offset=integer(out.offset));
            if(key=="seed"){
                uint64_t n=0;
                if(out.seed || !integer(n))return false;
                out.seed=n;return true;
            }
            if(key=="author")return string(&out.author);
            if(key=="description")return string(&out.description);
            if(key=="level")return string(&out.level);
            return skip();
        });
        ws();
        if(!valid || !data.empty() || !events)return out.fail("Invalid Echo JSON. Check frame, holding and player fields.");
        if(!rate)return out.fail("Echo JSON needs a numeric FPS value.");
        if(offset && !old)return out.fail("Starting Frame requires the legacy Echo Replay list.");
        for(auto& e:out.events){
            if(e.tick>INT32_MAX-out.offset)return out.fail("Echo start offset exceeds the frame limit.");
            e.tick+=out.offset;
        }
        return true;
    }
};
}
bool echoJSON(Macro& out,std::string_view bytes){
    out.format=Format::echo;
    return Json(bytes).parse(out);
}
} // namespace forge::formats
