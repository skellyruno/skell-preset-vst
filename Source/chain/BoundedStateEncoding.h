#pragma once
#include <cstddef>
#include <optional>
#include <string_view>
namespace skellpreset::stateEncoding {
// JUCE MemoryBlock allocates its declared decimal size before parsing
// the 6-bit payload. Reject oversized and malformed inputs before decoding.
inline std::optional<std::size_t> declaredSize(std::string_view text,std::size_t min,std::size_t max) noexcept {
    if(min>max||max>16u*1024u*1024u||text.empty()||text.size()>max*2+16)return {};
    const auto dot=text.find('.');
    if(dot==std::string_view::npos||dot==0||dot>8||(dot>1&&text[0]=='0'))return {};
    std::size_t bytes=0;
    for(std::size_t i=0;i<dot;++i){
        const char c=text[i];if(c<'0'||c>'9')return {};
        const auto digit=std::size_t(c-'0');
        if(bytes>max/10||(bytes==max/10&&digit>max%10))return {};
        bytes=bytes*10+digit;
    }
    if(bytes<min||bytes>max||text.size()-dot-1!=(bytes*8+5)/6)return {};
    for(std::size_t i=dot+1;i<text.size();++i){
        const char c=text[i];
        if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='+'))return {};
    }
    return bytes;
}
}
