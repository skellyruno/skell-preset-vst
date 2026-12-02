#include "../Source/ui/VoiceMixCommand.h"
#include <iostream>
#include <cstdlib>
#include <limits>
using namespace skellpreset::voice;
int main(){
    using A=MixAction; using S=MixStatus;
    int count=0;
    auto check=[&](bool b){if(!b){std::cerr<<"failed check "<<count+1<<'\n';std::exit(1);}++count;};
    MixSlot eq{2,1,true,.8f},rev{4,6,true,.2f},delay{7,7,true,.4f},width{1,16,true,1.f},comp{8,2,true,1.f},deess{9,11,true,1.f};
    for(auto* s:{&eq,&rev,&delay,&width,&comp,&deess})s->p.fill(.5f);
    eq.p[0]=.8f;
    std::vector<MixSlot> rack{eq,rev,delay,width,comp,deess};
    check(mixAction("Please make my vocals brighter!")==A::brighter);
    check(mixAction("give me less reverb please")==A::lessReverb);
    check(mixAction("don't give me more reverb")==A::none);
    check(mixAction("make the adlibs wider")==A::none);
    check(mixAction("more reverb and delay")==A::none);
    check(mixAction("load Yeat")==A::none);
    const auto bright=planMix(A::brighter,rack);
    check(bright.status==S::ready&&bright.slot==2&&bright.param==1&&std::abs((bright.after-bright.before)*24.f-1.f)<.02f);
    check(planMix(A::darker,rack).after<.5f);
    const auto wet=planMix(A::moreReverb,rack);
    check(wet.status==S::ready&&wet.slot==4&&wet.param==-1&&std::abs(wet.after-.25f)<.001f);
    check(planMix(A::lessDelay,rack).after==.35f);
    check(planMix(A::wider,rack).after==.55f);
    check(planMix(A::narrower,rack).after==.45f);
    check(planMix(A::moreCompression,rack).after<.5f);
    check(planMix(A::lessCompression,rack).after>.5f);
    check(planMix(A::moreDeess,rack).param==1&&planMix(A::moreDeess,rack).after<.5f);
    check(planMix(A::lessDeess,rack).after>.5f);
    check(sameMixEdit(wet,planMix(A::moreReverb,rack)));
    rack[1].wet=.3f;check(!sameMixEdit(wet,planMix(A::moreReverb,rack)));
    rack[1].enabled=false;check(planMix(A::moreReverb,rack).status==S::missing);
    rack[1].enabled=true;rack[1].wet=1.f;check(planMix(A::moreReverb,rack).status==S::atLimit);
    rack[1].wet=.2f;auto second=rev;second.id=12;rack.push_back(second);check(planMix(A::moreReverb,rack).status==S::ambiguous);
    rack.pop_back();rack[0].p[0]=.1f;check(planMix(A::brighter,rack).status==S::missing);
    rack[0].p[0]=std::numeric_limits<float>::quiet_NaN();check(planMix(A::wider,rack).status==S::unsupported);
    rack[0]=eq;rack.push_back(eq);check(planMix(A::wider,rack).status==S::unsupported);
    check(planMix(A::moreDelay,{}).status==S::missing);
    std::cout<<count<<" mix command assertions passed\n";
}
