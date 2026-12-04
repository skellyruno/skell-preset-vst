#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../Source/chain/FlPresetImport.h"
#include "../Source/chain/NativeFlangus.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
using namespace skellpreset::flimport;
static void put(Bytes& b,std::size_t pos,std::uint32_t v){for(unsigned k=0;k<4;++k)b.at(pos+k)=static_cast<std::uint8_t>(v>>(8*k));}
static void event(Bytes& b,unsigned id,const Bytes& payload){b.push_back(static_cast<std::uint8_t>(id));auto n=payload.size();while(n>=128){b.push_back(static_cast<std::uint8_t>((n&127)|128));n>>=7;}b.push_back(static_cast<std::uint8_t>(n));b.insert(b.end(),payload.begin(),payload.end());}
static void name(Bytes& b,const char* value){Bytes text;for(auto* p=value;*p;++p){text.push_back(static_cast<std::uint8_t>(*p));text.push_back(0);}text.insert(text.end(),{0,0});event(b,201,text);}
static Bytes wrap(const Bytes& stream,bool mixer=false){Bytes b{'F','L','h','d',6,0,0,0,static_cast<std::uint8_t>(mixer?64:48),0,0,0,0,0,'F','L','d','t',0,0,0,0};put(b,18,static_cast<std::uint32_t>(stream.size()));b.insert(b.end(),stream.begin(),stream.end());return b;}
static Bytes eqPayload(){Bytes b(354);put(b,0,8);put(b,4,static_cast<std::uint32_t>(-600));put(b,4+7*4,32768);put(b,4+14*4,32768);put(b,4+21*4,6);put(b,0x13e,1);return b;}
static Bytes flangusPayload(){const auto a=skell::private_research::FlangusAdapter::encodeState(skell::flangusfx::defaults);return Bytes(a.begin(),a.end());}
int main(int argc,char** argv){
    Bytes stream;name(stream,label(Effect::eq2));event(stream,213,eqPayload());
    const auto fst=wrap(stream);auto inv=inspect(fst);assert(inv.error.empty()&&!inv.mixer&&inv.records.size()==1);
    assert(directImport(inv).kind==DirectImport::Kind::standalone);
    auto eq=translate(inv.records.front());assert(eq.error.empty()&&eq.effect==Effect::eq2&&eq.on[0]&&!eq.on[1]&&!eq.on[7]);assert(std::abs(eq.params[1]-1.f/3.f)<1e-6f&&eq.params[0]==.5f);
    for(std::size_t n=0;n<fst.size();++n)assert(!inspect(Bytes(fst.begin(),fst.begin()+static_cast<std::ptrdiff_t>(n))).error.empty());
    auto bad=eqPayload();put(bad,0x13e,128);assert(!translate({label(Effect::eq2),bad}).error.empty());
    bad=eqPayload();put(bad,4+7*4,65537);assert(!translate({label(Effect::eq2),bad}).error.empty());
    bad=eqPayload();put(bad,4+35*4,750);assert(translate({label(Effect::eq2),bad}).mainDb==7.5f);
    const auto raw=flangusPayload();auto fl=translate({label(Effect::flangus),raw});assert(fl.error.empty());
    for(int i=0;i<8;++i)assert(skellpreset::dsp::NativeFlangus::raw(i,fl.params[static_cast<std::size_t>(i)])==skell::flangusfx::defaults[static_cast<std::size_t>(i)]);
    assert(!translate({"Fruity Wrapper",raw},Effect::flangus).error.empty());
    assert(!translate({label(Effect::flangus),raw},Effect::eq2).error.empty());
    assert(!translate({"",raw}).error.empty());assert(translate({"",raw},Effect::flangus).error.empty());
    auto badFl=raw;put(badFl,0,10);assert(!translate({label(Effect::flangus),badFl}).error.empty());
    name(stream,"Fruity Wrapper");event(stream,213,Bytes(1024));name(stream,label(Effect::flangus));event(stream,213,raw);
    inv=inspect(wrap(stream,true));assert(inv.error.empty()&&inv.mixer&&inv.records.size()==3);assert(inv.records[1].name=="Fruity Wrapper");
    assert(!translate(inv.records[1],Effect::flangus).error.empty()&&translate(inv.records[2]).error.empty());
    assert(!inspect(wrap({213,0xff,0xff,0xff,0xff,0x7f})).error.empty());
    assert(!inspect(wrap({213,0x80})).error.empty());
    Bytes mixer;
    for(unsigned n=0;n<10;++n){
        if(n==1){name(mixer,label(Effect::flangus));event(mixer,213,raw);}
        if(n==4){name(mixer,"Fruity Wrapper");event(mixer,213,Bytes(12));}
        if(n==7){name(mixer,label(Effect::eq2));event(mixer,213,eqPayload());}
        mixer.insert(mixer.end(),{98,static_cast<std::uint8_t>(n),0});
    }
    Bytes controls(384);
    for(unsigned i=0;i<20;++i){const auto at=12*i;controls[at+4]=static_cast<std::uint8_t>(i%2);controls[at+5]=0x1f;controls[at+6]=static_cast<std::uint8_t>(0xc0+i/2);controls[at+7]=0x70;put(controls,at+8,i%2?(i==3?6400:12800):(i==14?0:1));}
    auto good=mixer;event(good,225,controls);const auto mixed=inspect(wrap(good,true));assert(mixed.mixerSettingsValid);
    const auto decision=directImport(mixed);assert(decision.kind==DirectImport::Kind::rack&&decision.rack.omitted.size()==1);
    assert(directImport(inv).kind==DirectImport::Kind::rejected); // ambiguous mixer
    Inventory unnamed;unnamed.records.push_back({"",raw});assert(directImport(unnamed).kind==DirectImport::Kind::chooseIdentity);
    const auto plan=planRack(mixed);assert(plan.error.empty()&&plan.entries.size()==2&&plan.omitted.size()==1);
    auto withGain=mixed;for(auto& record:withGain.records)if(record.name==label(Effect::eq2))put(record.payload,144,265);
    const auto gainPlan=planRack(withGain);assert(gainPlan.error.empty()&&gainPlan.entries.size()==2&&gainPlan.omitted.size()==1);
    bool gainRetained=false;for(const auto& entry:gainPlan.entries)if(entry.settings.effect==Effect::eq2)gainRetained=entry.settings.mainDb==2.65f;assert(gainRetained);
    assert(mixed.sourceMixer==wrap(good,true)&&plan.sourceMixer==mixed.sourceMixer);
    assert(inspect(fst).sourceMixer.empty()&&inv.sourceMixer.empty());
    auto large=good;event(large,240,Bytes(maxArchivedMixerBytes));const auto largeMixer=inspect(wrap(large,true));assert(largeMixer.mixerSettingsValid&&largeMixer.sourceMixer.empty());
    assert(plan.entries[0].slot==1&&plan.entries[0].enabled&&plan.entries[0].wet==.5f);
    assert(plan.entries[1].slot==7&&!plan.entries[1].enabled&&plan.entries[1].wet==1.f);
    assert(directImport(inspect(wrap({213,0x80}))).kind==DirectImport::Kind::rejected);
    controls[18]=0;event(mixer,225,controls);assert(!inspect(wrap(mixer,true)).mixerSettingsValid);

    using C=skellpreset::studio::Chorus;
    Bytes ch(52);put(ch,0,1);
    for(std::size_t k=0;k<C::maxima.size();++k)put(ch,4+4*k,static_cast<unsigned>(C::defaults[k]));
    const auto cs=translate({label(Effect::chorus),ch});assert(cs.error.empty()&&module(cs.effect)==49);
    assert(C::rawFromNormalized(cs.params)==C::defaults);
    for(std::size_t k=0;k<C::maxima.size();++k){
        for(int v=0;v<=C::maxima[k];++v){auto params=cs.params;params[k]=float(v)/float(C::maxima[k]);assert(C::rawFromNormalized(params)[k]==v);}
        auto invalid=ch;put(invalid,4+4*k,static_cast<unsigned>(C::maxima[k]+1));assert(!translate({label(Effect::chorus),invalid}).error.empty());
    }
    assert(!translate({"",ch}).error.empty()&&translate({"",ch},Effect::chorus).error.empty());
    auto stereoBlock=Bytes(384);Bytes emptyMixer;
    for(unsigned k=0;k<10;++k)emptyMixer.insert(emptyMixer.end(),{98,static_cast<std::uint8_t>(k),0});
    for(unsigned k=0;k<20;++k){const auto at=12*k;stereoBlock[at+4]=static_cast<std::uint8_t>(k%2);stereoBlock[at+5]=0x1f;stereoBlock[at+6]=static_cast<std::uint8_t>(0xc0+k/2);stereoBlock[at+7]=0x70;put(stereoBlock,at+8,k%2?12800:1);}
    stereoBlock[22*12+4]=0xc2;stereoBlock[22*12+5]=0x1f;stereoBlock[22*12+6]=0xc0;stereoBlock[22*12+7]=0x70;put(stereoBlock,22*12+8,static_cast<std::uint32_t>(-64));
    auto stereoEvent=emptyMixer;event(stereoEvent,225,stereoBlock);const auto stereoPlan=planRack(inspect(wrap(stereoEvent,true)));assert(stereoPlan.error.empty()&&stereoPlan.stereoOnly&&stereoPlan.stereoSeparation== -96);
    put(stereoBlock,22*12+8,97);stereoEvent=emptyMixer;event(stereoEvent,225,stereoBlock);assert(!planRack(inspect(wrap(stereoEvent,true))).error.empty());
    // Synthetic wrapper: bounded identity records only. Never load a DLL or state.
    Bytes wrapper(4);put(wrapper,0,12);
    auto field=[&](unsigned tag,const Bytes& v){auto at=wrapper.size();wrapper.resize(at+12);put(wrapper,at,tag);put(wrapper,at+4,static_cast<unsigned>(v.size()));wrapper.insert(wrapper.end(),v.begin(),v.end());};
    auto chars=[](const char* str){return Bytes(str,str+std::char_traits<char>::length(str));};
    field(1,Bytes(20));field(2,Bytes(25));field(0x1e,Bytes(16));field(0x1f,Bytes(12));field(0x20,Bytes(12));field(0x32,Bytes(16));
    field(0x34,Bytes(16,9));field(0x36,chars("Test Vendor Effect"));field(0x37,chars("C:\\test.vst3"));field(0x38,chars("Test Vendor"));
    auto wi=wrapperInfo({"Fruity Wrapper",wrapper});assert(wi&&wi->name=="Test Vendor Effect"&&wi->format=="VST3"&&wi->identity.size()==16);
    assert(!translate({"Fruity Wrapper",wrapper}).error.empty());
    for(std::size_t n=0;n<wrapper.size();++n)assert(!wrapperInfo({"Fruity Wrapper",Bytes(wrapper.begin(),wrapper.begin()+static_cast<std::ptrdiff_t>(n))}));
    assert(wi->stateSize==0);
    const auto metadataSize=wrapper.size();field(0x35,Bytes{1,0,0,0,9,8,7});
    wi=wrapperInfo({"Fruity Wrapper",wrapper});assert(wi&&wi->stateOffset==metadataSize+12&&wi->stateSize==7);
    assert(wrapperInfo({"Fruity Wrapper",Bytes(wrapper.begin(),wrapper.begin()+static_cast<std::ptrdiff_t>(metadataSize))})->stateSize==0);
    for(std::size_t n=metadataSize+1;n<wrapper.size();++n)assert(!wrapperInfo({"Fruity Wrapper",Bytes(wrapper.begin(),wrapper.begin()+static_cast<std::ptrdiff_t>(n))}));
    auto invalidWrapper=wrapper;put(invalidWrapper,metadataSize+4,0xffffffffu);assert(!wrapperInfo({"Fruity Wrapper",invalidWrapper}));
    invalidWrapper=wrapper;invalidWrapper.push_back(0);assert(!wrapperInfo({"Fruity Wrapper",invalidWrapper}));
    // Never interpret FL parameter metadata as a controller stream.
    field(3,Bytes{0xab,0xcd});field(4,Bytes{0xef});
    wi=wrapperInfo({"Fruity Wrapper",wrapper});assert(wi&&!wi->vendorData.present);
    field(3,Bytes{1});assert(!wrapperInfo({"Fruity Wrapper",wrapper}));
    Bytes nested(4);put(nested,0,1);
    auto inner=[&](unsigned tag,const Bytes& v){auto at=nested.size();nested.resize(at+12);put(nested,at,tag);put(nested,at+4,static_cast<unsigned>(v.size()));nested.insert(nested.end(),v.begin(),v.end());};
    inner(1,Bytes(64));inner(3,Bytes{0xab,0xcd});inner(2,Bytes{});inner(4,Bytes{2,0,0,0,9,0,0,0,10,0,0,0});
    wrapper.resize(metadataSize);field(0x35,nested);
    wi=wrapperInfo({"Fruity Wrapper",wrapper});assert(wi&&wi->vendorData.present&&wi->vendorData.size==2&&wi->parameterIds.size==12);
    assert(u32(wrapper,wi->parameterIds.offset)==2);
    for(std::size_t n=0;n<nested.size();++n){
        wrapper.resize(metadataSize);field(0x35,Bytes(nested.begin(),nested.begin()+static_cast<std::ptrdiff_t>(n)));
        const auto truncated=wrapperInfo({"Fruity Wrapper",wrapper});assert(truncated&&!truncated->vendorData.present);
    }
    auto badNested=nested;put(badNested,badNested.size()-12,0xffffffffu);wrapper.resize(metadataSize);field(0x35,badNested);
    wi=wrapperInfo({"Fruity Wrapper",wrapper});assert(wi&&!wi->vendorData.present);
    inner(3,Bytes{1});wrapper.resize(metadataSize);field(0x35,nested);wi=wrapperInfo({"Fruity Wrapper",wrapper});assert(wi&&!wi->vendorData.present);
    // FloopHole upstream writes event 201 as ASCII + NUL, not UTF-16LE.
    for(const auto wanted:{Effect::eq2,Effect::chorus,Effect::flangus}){
        Bytes ascii;auto text=chars(label(wanted));text.push_back(0);event(ascii,201,text);
        event(ascii,213,wanted==Effect::eq2?eqPayload():wanted==Effect::chorus?ch:raw);
        auto doc=inspect(wrap(ascii));assert(doc.error.empty()&&doc.records.size()==1);
        assert(doc.records.front().name==label(wanted)&&translate(doc.records.front()).error.empty());
    }
    assert(nameAt(Bytes{'A',0,'B',0,0},0,5)=="(unsupported plugin name)");
    assert(nameAt(Bytes{'A',0,0,0,'B',0},0,6)=="(unsupported plugin name)");
    assert(nameAt(Bytes{'A','B','C'},0,3)=="(unsupported plugin name)");
    assert(nameAt(Bytes{'A',0},0,2)=="A");
    for(int a=1;a<argc;++a){std::ifstream f(argv[a],std::ios::binary);Bytes bytes((std::istreambuf_iterator<char>(f)),{});const auto doc=inspect(bytes);
        std::printf("%s: mixer=%d records=%zu %s\n",argv[a],int(doc.mixer),doc.records.size(),doc.error.c_str());
        const auto mapped=planRack(doc);if(!mapped.entries.empty())std::printf("  Mapped rack: %zu imported / %zu omitted\n",mapped.entries.size(),mapped.omitted.size());
        for(const auto& rec:doc.records){auto result=translate(rec);std::printf("  %s [%zu] %s\n",rec.name.empty()?"unnamed":recordDisplayName(rec).c_str(),rec.payload.size(),result.error.empty()?"SUPPORTED":result.error.c_str());
            if(const auto w=wrapperInfo(rec);w&&w->vendorData.present){
                assert(w->vendorData.offset+w->vendorData.size<=rec.payload.size());
                assert(w->parameterIds.offset+w->parameterIds.size<=rec.payload.size());
                const auto count=u32(rec.payload,w->parameterIds.offset);
                assert(std::uint64_t(count)*4+4==w->parameterIds.size);
                std::printf("    VST3 opaque vendor envelope=%zu bytes, FL parameter IDs=%u; restore blocked\n",w->vendorData.size,count);}
            if(rec.name.empty()&&!doc.mixer){auto explicitFl=translate(rec,Effect::flangus);if(explicitFl.error.empty())std::puts("    Explicit Flangus controls validated");if(translate(rec,Effect::chorus).error.empty())std::puts("    Explicit Chorus controls validated");}}
    }
    std::puts("PASS FL FST bounds, mapping, explicit unnamed identity, wrong-effect rejection, mixer inventory, raw Flangus parity.");
}
