#pragma once
#include "VoiceBatchCommand.h"
#include <deque>
#include <utility>

namespace skellpreset::voice {
// Editor-session-only journal. The caller owns live-state validation and apply.
class Conversation {
public:
    static constexpr size_t capacity=16;
    void clear(){journal.clear();cursor=0;last.clear();}
    void record(MixBatch batch,std::vector<BatchIntent> intents){
        if(batch.status!=MixStatus::ready||batch.changes.empty()||intents.empty())return;
        while(journal.size()>cursor)journal.pop_back();
        journal.push_back({std::move(batch),std::move(intents)});
        if(journal.size()>capacity)journal.pop_front();
        cursor=journal.size();last=journal.back().intents;
    }
    const MixBatch* next(bool redo) const noexcept {
        if(redo)return cursor<journal.size()?&journal[cursor].batch:nullptr;
        return cursor>0?&journal[cursor-1].batch:nullptr;
    }
    void committed(bool redo){
        if(!next(redo))return;
        if(redo)++cursor;else --cursor;
        // Follow-up repeats only the last still-applied successful adjustment.
        last=cursor?journal[cursor-1].intents:std::vector<BatchIntent>{};
    }
    std::vector<BatchIntent> resolveFollowup(std::string_view speech) const {
        while(!speech.empty()&&(speech.back()=='.'||speech.back()=='!'||speech.back()==' '))speech.remove_suffix(1);
        const auto command=normalize(speech);
        if(command=="again"||command=="do that again"||command=="same adjustment again")return last;
        return parseBatch(speech);
    }
private:
    struct Step {MixBatch batch;std::vector<BatchIntent> intents;};
    std::deque<Step> journal;
    size_t cursor=0;
    std::vector<BatchIntent> last;
};
// Vocabulary hints only, never fuzzy selection. Limit to fit the child command line.
inline std::vector<std::string> vocabulary(const std::vector<Entry>& entries){
    std::vector<std::string> words;
    for(const auto& entry:entries){
        const auto name=normalize(entry.name);
        if(name.empty()||name.size()>48)continue;
        auto add=[&](std::string word){
            if(words.size()<48&&std::find(words.begin(),words.end(),word)==words.end())words.push_back(std::move(word));
        };
        if(resolve("load "+name,entries).status==Status::matched)add(name);
        if(entry.browserId<0&&name.size()>5&&name.compare(name.size()-5,5," main")==0){
            const auto alias=name.substr(0,name.size()-5);
            if(resolve("load "+alias,entries).status==Status::matched)add(alias);
        }
    }
    return words;
}
// Coarse recent input sample-peak calibration for new dynamics only.
// No claim of active RMS or level at the end of an arbitrary preceding rack.
inline MixBatch calibrateInsertion(MixBatch batch,float peak,bool measured,bool emptyRack){
    if(!measured||!emptyRack||!std::isfinite(peak)||peak<.001f||peak>1.f)return batch;
    const auto db=20.f*std::log10(peak);
    for(auto& change:batch.changes){
        if(change.before.type!=0)continue;
        auto& s=change.after;
        auto quant=[](float x){return std::round(std::clamp(x,0.f,1.f)*1000.f)/1000.f;};
        if(s.type==2)s.p[0]=quant((std::clamp(db-6.f,-36.f,-10.f)+48.f)/42.f);
        // De-esser detector is band dependent: do not derive a threshold from full-band peak.
        if(s.type==5)s.p[0]=quant(std::clamp((-12.f-db)/24.f,.025f,.2f));
    }
    return batch;
}
} // namespace skellpreset::voice
