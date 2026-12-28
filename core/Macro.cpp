#include "formats/Reader.hpp"
#include "Library.hpp"
#include <fstream>

namespace forge {
bool Macro::read(std::filesystem::path const& file){
    std::error_code ec;
    if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(file,ec)) || ec)
        return fail("Replay unavailable. Reopen the list and try again.");
    std::ifstream in(file,std::ios::binary|std::ios::ate);
    auto end=in.tellg();
    if(!in || end<0)return fail("Cannot read this replay.");
    if(end>std::streamoff(maxBytes))return fail("Replay exceeds the 16 MiB limit.");
    std::string bytes(size_t(end),0);
    in.seekg(0);
    if(!in.read(bytes.data(),std::streamsize(bytes.size())) || in.peek()!=std::char_traits<char>::eof() || in.bad())
        return fail("Replay changed while reading. Try again.");
    auto name=file.filename().u8string();
    return parse(bytes,std::string_view(reinterpret_cast<char const*>(name.data()),name.size()));
}

bool Macro::parse(std::string_view bytes,std::string_view filename){
    *this={};
    if(bytes.size()>maxBytes)return fail("Replay exceeds the 16 MiB limit.");
    if(bytes.empty())return fail("Empty replay. Save a recording with at least one press.");
    if(bytes.starts_with("GDR"))return formats::eclipse(*this,bytes);
    bool ok=false;
    if(bytes.starts_with("SLC3RPLY"))ok=formats::silicate(*this,bytes,3);
    else if(bytes.starts_with("SILL"))ok=formats::silicate(*this,bytes,2);
    else if(bytes.starts_with("SLC"))return fail("Unsupported Silicate version. Export an SLC3 replay.");
    else if(bytes.starts_with("ECH2") || bytes.starts_with("META"))ok=formats::echo(*this,bytes);
    else{
        auto name=Library::lowercase(std::string(filename));
        auto json=bytes;
        if(json.starts_with("\xef\xbb\xbf"))json.remove_prefix(3);
        auto at=json.find_first_not_of(" \r\n\t");
        if(at!=std::string_view::npos && json[at]=='{')ok=formats::echoJSON(*this,json.substr(at));
        else if(name.ends_with(".slc") || name.ends_with(".slc1"))
            ok=formats::silicate(*this,bytes,1); // no signature in v1
        else if(name.ends_with(".echo"))return fail("Unknown Echo header. Export an ECH2 replay.");
        else return fail("Unknown format. Choose Echo, Silicate or Eclipse GDR2.");
    }
    if(!ok)return false;
    if(!validRate(rate))return fail("Missing or invalid physics rate. Re-export with TPS.");
    if(events.size()>maxInputs)return fail("Replay exceeds 400,000 inputs.");
    int previous=-1;
    for(auto e:events){
        if(e.tick<previous || e.tick<0 || e.key<1 || e.key>3)return fail("Invalid frame order or button.");
        previous=e.tick;
        presses+=e.down;
    }
    if(!presses)return fail("No button presses. Choose a complete recording.");
    return true;
}
} // namespace forge
