#pragma once
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace forge {
struct Library {
    struct Entry {
        std::filesystem::path path;
        std::filesystem::file_time_type when;
        std::string name;
        std::string search;
    };
    std::vector<Entry> files;
    std::vector<size_t> matches;
    std::string error;
    static std::string lowercase(std::string value){
        for(char& c:value)if(c>='A' && c<='Z')c=char(c+'a'-'A');
        return value;
    }
    void filter(std::string term){
        term=lowercase(std::move(term));
        matches.clear();
        for(size_t i=0;i<files.size();++i)
            if(files[i].search.find(term)!=std::string::npos)matches.push_back(i);
    }
    void scan(std::filesystem::path const& folder){
        namespace fs=std::filesystem;
        files.clear();error.clear();
        std::error_code ec;
        for(fs::directory_iterator it(folder,ec),end;!ec && it!=end;it.increment(ec)){
            auto path=it->path();
            auto utf8=path.filename().u8string();
            std::string name(reinterpret_cast<const char*>(utf8.data()),utf8.size());
            auto key=lowercase(name);
            if(!key.ends_with(".gdr2") && !key.ends_with(".gdr.json"))continue;
            std::error_code err;
            if(!fs::is_regular_file(it->symlink_status(err)) || err)continue;
            auto when=it->last_write_time(err);
            if(err)continue;
            for(char& c:name)if(static_cast<unsigned char>(c)<32)c=' ';
            files.push_back({std::move(path),when,std::move(name),std::move(key)});
        }
        if(ec && ec!=std::errc::no_such_file_or_directory)error="Cannot access the Eclipse replay folder.";
        std::sort(files.begin(),files.end(),[](auto const& a,auto const& b){
            return a.when!=b.when?a.when>b.when:a.path<b.path;
        });
        filter({});
    }
};
}
