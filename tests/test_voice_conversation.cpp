#include "../Source/ui/VoiceConversation.h"
#include <iostream>
#include <cstdlib>
using namespace skellpreset::voice;
int main(){
    using I=BatchIntent;
    int n=0;auto check=[&](bool b){if(!b){std::cerr<<"failed "<<n+1<<'\n';std::exit(1);}++n;};
    std::vector<MixSlot> slots(4);for(int i=0;i<4;++i){slots[i].id=i;slots[i].p.fill(.5f);slots[i].wet=1;}
    auto a=planBatch({I::moreCompression},slots),b=planBatch({I::aggressive},slots);
    Conversation h;check(!h.next(false)&&!h.next(true));check(h.resolveFollowup("again").empty());
    h.record(a,{I::moreCompression});h.record(b,{I::aggressive});
    check(h.resolveFollowup("do that again!")==std::vector<I>{I::aggressive});
    check(sameBatch(*h.next(false),b));h.committed(false);check(sameBatch(*h.next(false),a));
    check(h.resolveFollowup("again")==std::vector<I>{I::moreCompression});h.committed(false);check(!h.next(false));
    check(sameBatch(*h.next(true),a));h.committed(true);check(sameBatch(*h.next(true),b));
    h.record(a,{I::moreCompression});check(!h.next(true));
    for(int i=0;i<30;++i)h.record(a,{I::moreCompression});
    int undo=0;while(h.next(false)){h.committed(false);++undo;}check(undo==16);
    h.clear();check(!h.next(false)&&!h.next(true)&&h.resolveFollowup("again").empty());
    std::vector<Entry> entries{{43,"Alchemist"},{46,"Deuce"},{-1,"Yeat Main"},{-2,"Young Thug Main"},{-3,"bad;code"}};
    auto words=vocabulary(entries);check(words.size()==6);check(std::find(words.begin(),words.end(),"yeat")!=words.end());
    entries.push_back({-4,"Yeat"});words=vocabulary(entries);check(std::find(words.begin(),words.end(),"yeat")==words.end());
    auto quiet=calibrateInsertion(a,.03f,true,true),loud=calibrateInsertion(a,.7f,true,true);
    check(quiet.changes[0].after.p[0]<loud.changes[0].after.p[0]);
    check(sameBatch(a,calibrateInsertion(a,.03f,false,true)));
    check(sameBatch(a,calibrateInsertion(a,.03f,true,false)));
    check(sameBatch(a,calibrateInsertion(a,0.f,true,true)));
    check(sameBatch(a,calibrateInsertion(a,NAN,true,true)));
    check(calibrateInsertion(b,.7f,true,true).changes[0].after.p[0]<calibrateInsertion(b,.03f,true,true).changes[0].after.p[0]);
    std::cout<<n<<" conversation checks passed\n";
}
