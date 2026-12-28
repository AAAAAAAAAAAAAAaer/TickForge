#include "Reader.hpp"

// This target is linked to the upstream single-file decoder, hidden from
// other Geode mods. There is no additional runtime dependency on zstd.
extern "C" unsigned long long ZSTD_getFrameContentSize(const void*,size_t);
extern "C" size_t ZSTD_decompress(void*,size_t,const void*,size_t);

namespace forge::formats {
namespace {
std::optional<uint64_t> varint(std::string_view& s){
    uint64_t value=0;
    for(unsigned shift=0;shift<64 && !s.empty();shift+=7){
        auto byte=uint8_t(s.front());
        s.remove_prefix(1);
        if(shift==63 && byte>1)return {};
        value|=uint64_t(byte&127)<<shift;
        if(!(byte&128))return value;
    }
    return {};
}
}
bool echoStart(Macro& out,std::string_view& bytes){
    if(!bytes.ends_with("ECSTART1"))return true;
    if(bytes.size()<12)return false;
    auto size=Reader(bytes.substr(bytes.size()-12)).number(4);
    if(!size || size>bytes.size()-12)return false;
    auto payload=bytes.substr(bytes.size()-12-size,size);
    bytes.remove_suffix(12+size);
    auto version=varint(payload);
    if(!version || *version<1 || *version>3)return false;
    if(*version==3){
        auto total=ZSTD_getFrameContentSize(payload.data(),payload.size());
        if(!total || total>Macro::maxBytes)return false;
        out.extra.resize(size_t(total));
        if(ZSTD_decompress(out.extra.data(),out.extra.size(),payload.data(),payload.size())!=total)return false;
    }else out.extra=payload;
    std::string_view body=out.extra;
    auto options=varint(body);
    // The section for a 2.1 attempt includes a legacy object-order table.
    // It cannot safely be substituted for the editor's 2.2 object order.
    if(!options || *options>7 || (*options&1))return false;
    out.startFlags=unsigned(*options);
    if(*options&2){
        std::array<float,4> positions{};
        for(auto& position:positions){
            auto value=varint(body);
            if(!value || *value>UINT32_MAX)return false;
            position=std::bit_cast<float>(uint32_t(*value));
            if(!std::isfinite(position))return false;
        }
        out.startPositions=positions;
    }
    return body.empty();
}
} // namespace forge::formats
