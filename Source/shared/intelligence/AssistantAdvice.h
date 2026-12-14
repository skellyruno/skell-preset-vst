#pragma once
#include "ProductCatalog.h"
#include "LiveVocalAnalysis.h"
#include <algorithm>
#include <string>
#include <vector>
#include <cmath>

namespace skellcore::intelligence {
// Pure message-thread advisory API. Never call it from processBlock.
inline std::string normalizeAssistant(std::string_view text){
    if(text.size()>256)return {};
    std::string s;
    for(unsigned char c:text){
        if(c<32||c>126)return {};
        if(c==' '||c=='-'||c=='_'){if(!s.empty()&&s.back()!=' ')s.push_back(' ');continue;}
        if(c>='A'&&c<='Z')c=static_cast<unsigned char>(c-'A'+'a');
        s.push_back(static_cast<char>(c));
    }
    while(!s.empty()&&(s.back()==' '||s.back()=='.'||s.back()=='!'||s.back()=='?'))s.pop_back();
    return s;
}
inline bool assistantStarts(std::string_view s,std::string_view prefix) noexcept {return s.size()>=prefix.size()&&s.substr(0,prefix.size())==prefix;}
inline bool isDiscovery(std::string_view q) {
    for(auto prefix:{"find ","recommend ","suggest ","which ","what plugin","help me find "})if(assistantStarts(q,prefix))return true;
    return false;
}
inline std::string catalogTerms(std::string_view input){
    auto s=" "+normalizeAssistant(input)+" ";
    for(const auto term:{" de esser "," de essing "," deesser "," deessing "," vocals "}){
        const std::string_view t(term);const std::string replacement=t==" vocals "?" vocal ":" deess ";
        for(size_t pos=0;(pos=s.find(term,pos))!=std::string::npos;pos+=replacement.size()-1)s.replace(pos,t.size(),replacement);
    }
    return s.substr(1,s.size()-2);
}
inline std::vector<ProductEntry> discoverProducts(std::string_view query){
    const auto q=catalogTerms(query);if(q.empty())return {};
    std::vector<std::string> words;
    constexpr std::string_view stops="|the|and|for|with|what|which|plugin|plugins|help|find|need|want|best|should|use|that|recommend|product|products|suggest|audio|";
    for(size_t pos=0;pos<q.size();){const auto end=q.find(' ',pos);auto w=q.substr(pos,end==std::string::npos?end:end-pos);if(w.size()>=3&&stops.find("|"+w+"|")==std::string_view::npos)words.push_back(std::move(w));if(end==std::string::npos)break;pos=end+1;}
    if(words.empty())return {};
    auto hasWord=[](const std::string& s,const std::string& w){return (" "+s+" ").find(" "+w+" ")!=std::string::npos;};
    struct Ranked {ProductEntry p;int score;};std::vector<Ranked> ranked;
    for(auto p:productCatalog){
        const auto name=catalogTerms(p.name);int score=q.find(name)!=std::string::npos?12:0;
        std::vector<std::string> tags;for(size_t pos=0;pos<p.tags.size();){const auto end=p.tags.find('|',pos);tags.push_back(catalogTerms(p.tags.substr(pos,end==std::string_view::npos?end:end-pos)));if(end==std::string_view::npos)break;pos=end+1;}
        for(const auto& w:words){if(hasWord(name,w))score+=3;for(const auto& tag:tags)if(hasWord(tag,w))score+=2;}
        for(const auto& tag:tags)if(tag.find(' ')!=std::string::npos&&q.find(tag)!=std::string::npos)score+=4;
        if(score>0)ranked.push_back({p,score});
    }
    std::sort(ranked.begin(),ranked.end(),[](const auto& a,const auto& b){return a.score==b.score?a.p.id<b.p.id:a.score>b.score;});
    std::vector<ProductEntry> result;for(size_t i=0;i<std::min<size_t>(5,ranked.size());++i)result.push_back(ranked[i].p);return result;
}
struct MixAdvice {bool valid=false,headroom=false,compression=false,deess=false,monoCheck=false;float compressorThresholdDb=0.f;};
inline MixAdvice adviseVocal(const VocalMetrics& m,bool fresh) noexcept {
    auto bounded=[](float v,float lo,float hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
    if(!fresh||!m.valid||!bounded(m.rmsDb,-120,30)||!bounded(m.peakDb,m.rmsDb,30)||!bounded(m.dynamicDb,0,120)||!bounded(m.correlation,-1,1)||!bounded(m.sibilanceDb,-120,120))return {};
    return {true,m.peakDb>=-1.f,m.dynamicDb>14.f,m.sibilanceDb>-4.f,m.correlation<0.f,std::clamp(m.rmsDb+3.f,-42.f,-10.f)};
}
inline bool isVocalAdvice(std::string_view q) noexcept {
    return q=="how should i mix my vocals"||q=="recommend vocal adjustments"||q=="auto mix my vocals"||q=="what should i fix";
}
} // namespace skellcore::intelligence
