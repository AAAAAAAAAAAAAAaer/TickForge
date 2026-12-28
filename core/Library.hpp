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
    static bool supported(std::string_view name){
        for(auto ext:{".gdr2",".gdr.json",".echo",".echo.json",".slc",".slc1",".slc2",".slc3"})
            if(name.ends_with(ext))return true;
        return false;
    }
    void scan(std::filesystem::path const& folder){scanAll({folder});}
    void scanAll(std::vector<std::filesystem::path> const& folders){
        files.clear();matches.clear();error.clear();
        for(auto const& folder:folders)append(folder);
        std::sort(files.begin(),files.end(),[](auto const& a,auto const& b){
            return a.when!=b.when?a.when>b.when:a.path<b.path;
        });
        files.erase(std::unique(files.begin(),files.end(),[](auto const& a,auto const& b){
            return a.path==b.path;
        }),files.end());
        filter({});
    }
private:
    void append(std::filesystem::path const& folder){
        namespace fs=std::filesystem;
        std::error_code ec;
        for(fs::directory_iterator it(folder,ec),end;!ec && it!=end;it.increment(ec)){
            auto path=it->path();
            auto utf8=path.filename().u8string();
            std::string name(reinterpret_cast<const char*>(utf8.data()),utf8.size());
            auto key=lowercase(name);
            if(!supported(key))continue;
            std::error_code err;
            if(!fs::is_regular_file(it->symlink_status(err)) || err)continue;
            auto when=it->last_write_time(err);
            if(err)continue;
            for(char& c:name)if(static_cast<unsigned char>(c)<32)c=' ';
            files.push_back({std::move(path),when,std::move(name),std::move(key)});
        }
        if(ec && ec!=std::errc::no_such_file_or_directory)
            error="A replay folder was inaccessible. Use Browse.";
    }
};
}
