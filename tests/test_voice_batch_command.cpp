#include "../Source/ui/VoiceBatchCommand.h"
#include <iostream>
#include <cstdlib>
using namespace skellpreset::voice;
int main(){
    using I=BatchIntent;using S=MixStatus;
    int n=0;auto check=[&](bool v){if(!v){std::cerr<<"failed "<<n+1<<'\n';std::exit(1);}++n;};
    std::vector<MixSlot> rack;for(int i=0;i<10;++i){MixSlot s;s.id=i;s.p.fill(.5f);s.wet=1; rack.push_back(s);}
    auto actions=parseBatch("Make my vocals brighter, wider and more aggressive.");
    check(actions.size()==3&&actions[2]==I::aggressive);
    check(parseBatch("more reverb and less reverb").empty());
    check(parseBatch("more delay and tempo synced delay").empty());
    check(parseBatch("more reverb and delete files").empty());
    check(parseBatch("don't make my vocals brighter").empty());
    check(parseBatch("more reverb,").empty());
    check(parseBatch("more reverb and wider and more compression and brighter and more delay").empty());
    auto batch=planBatch(actions,rack);check(batch.status==S::ready&&batch.changes.size()==3);
    check(batch.changes[0].after.type==1&&batch.changes[1].after.type==16&&batch.changes[2].after.type==5);
    check(batch.changes[0].before.id==0&&batch.changes[2].after.id==2);
    check(sameBatch(batch,planBatch(actions,rack)));
    auto beat=planBatch(parseBatch("sync delay to the beat"),rack);
    check(beat.status==S::ready&&beat.changes[0].after.type==24&&beat.changes[0].after.p[0]==.375f);
    rack[3].type=7;rack[3].enabled=true;
    check(planBatch({I::beatDelay},rack).status==S::ambiguous);
    auto existing=planBatch({I::moreDelay},rack);check(existing.status==S::atLimit);
    rack[3].wet=.4f;existing=planBatch({I::moreDelay,I::wider},rack);
    check(existing.status==S::ready&&existing.changes[0].after.wet==.45f&&existing.changes[1].after.id==4);
    rack[3].enabled=false;check(planBatch({I::moreDelay},rack).status==S::ambiguous);
    rack[3].type=3;check(planBatch({I::wider},rack).status==S::ambiguous);
    rack[3].type=0;check(planBatch({I::lessReverb},rack).status==S::missing);
    rack.resize(1);check(planBatch(actions,rack).status==S::missing&&planBatch(actions,rack).changes.empty());
    check(planBatch({I::none},rack).status!=S::ready);
    std::cout<<n<<" batch assertions passed\n";
}
