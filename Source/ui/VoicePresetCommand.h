#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <algorithm>

namespace skellpreset::voice {
struct Entry { int browserId; std::string name; };
enum class Status { invalid, missing, ambiguous, matched };
struct Match { Status status=Status::invalid; int browserId=0; };

struct Recognized { std::string transcript; double confidence=0.0; bool valid=false; };
inline Recognized parseRecognition(std::string_view output) {
    if(output.size()>1024||output.rfind("OK|",0)!=0)return {};
    output.remove_prefix(3);
    const auto split=output.find('|');
    if(split==std::string_view::npos||split==0||split>24)return {};
    const auto score=output.substr(0,split);
    output.remove_prefix(split+1);
    if(output.empty()||output.size()>256||output.find('|')!=std::string_view::npos)return {};
    for(unsigned char c:output)if(c<32||c==127)return {};
    double value=0.,scale=1.;bool dot=false,digit=false;
    for(char c:score){
        if(c=='.'&&!dot){dot=true;continue;}
        if(c<'0'||c>'9')return {};
        digit=true;
        if(dot){scale*=.1;value+=(c-'0')*scale;}
        else value=value*10.+(c-'0');
    }
    if(!digit||value<0.||value>1.)return {};
    return {std::string(output),value,true};
}
inline bool canAutoLoad(const Recognized& result) noexcept {
    return result.valid&&result.confidence>=.85&&result.confidence<=1.;
}

inline std::string normalize(std::string_view text) {
    if(text.size()>256)return {};
    std::string out;
    for(unsigned char c:text) {
        if(c>=128 || c<32)return {};
        if(c>='A' && c<='Z')c=static_cast<unsigned char>(c-'A'+'a');
        if((c>='a'&&c<='z')||(c>='0'&&c<='9'))out.push_back(static_cast<char>(c));
        else if(c==' '||c=='-'||c=='_') {
            if(!out.empty()&&out.back()!=' ')out.push_back(' ');
        } else return {}; // Do not erase punctuation/negation inside commands.
    }
    if(!out.empty()&&out.back()==' ')out.pop_back();
    return out;
}
inline std::string target(std::string_view speech) {
    if(speech.size()>256)return {};
    while(!speech.empty() && (speech.back()=='.'||speech.back()=='!'||speech.back()==' '))speech.remove_suffix(1);
    auto value=normalize(speech);
    if(value.rfind("please ",0)==0)value.erase(0,7);
    for(const std::string_view prefix:{"make me sound like ","load ","switch to ","select ","use "}) {
        if(value.rfind(prefix,0)!=0)continue;
        value.erase(0,prefix.size());
        if(value.rfind("the ",0)==0)value.erase(0,4);
        if(value.size()>7&&value.compare(value.size()-7,7," please")==0)value.resize(value.size()-7);
        if(value.size()>7&&value.compare(value.size()-7,7," preset")==0)value.resize(value.size()-7);
        return value;
    }
    return {};
}
inline Match resolve(std::string_view speech,const std::vector<Entry>& entries) {
    if(entries.size()>202)return {};
    const auto requested=target(speech);
    if(requested.empty())return {};
    std::vector<int> ids;
    for(const auto& entry:entries) {
        const auto name=normalize(entry.name);
        if(name.empty())continue;
        const bool mainAlias=entry.browserId<0 && name.size()>5 && name.compare(name.size()-5,5," main")==0
            && name.substr(0,name.size()-5)==requested;
        if((name==requested||mainAlias)&&std::find(ids.begin(),ids.end(),entry.browserId)==ids.end())ids.push_back(entry.browserId);
    }
    if(ids.empty())return {Status::missing,0};
    if(ids.size()!=1)return {Status::ambiguous,0};
    return {Status::matched,ids.front()};
}
} // namespace skellpreset::voice
