#include "PresetPackage.h"
#include "NativeMatchedVocalSerialization.h"
#include "EffectRegistry.h"
#include "NativeDelaySerialization.h"
#include "NativeFlSerialization.h"
#include "../host/HostedNativeFL.h"
#include "FlMixerArchive.h"
#include "PresetStateResources.h"
#include "HostedPresetSerialization.h"
#include <cmath>
#include <memory>
#include <juce_cryptography/juce_cryptography.h>

namespace skellpreset::package {
namespace {
constexpr juce::int64 maxJsonBytes = 256 * 1024;

bool finiteRange(float value, float low, float high) noexcept {
    return std::isfinite(value) && value >= low && value <= high;
}
bool validText(const juce::String& s, int maxLength) {
    return s.isNotEmpty() && s.length() <= maxLength && ! s.containsChar('\0');
}
bool isNumber(const juce::var& v) noexcept {
    return v.isInt() || v.isInt64() || v.isDouble();
}
bool decodeFloat(const juce::var& v, float low, float high, float& out) {
    if (! isNumber(v)) return false;
    const auto number = static_cast<double>(v);
    if (! std::isfinite(number) || number < low || number > high) return false;
    out = static_cast<float>(number);
    return true;
}
bool decodeInteger(const juce::var& v, int lo, int hi, int& out) {
    if (! isNumber(v)) return false;
    const auto number = static_cast<double>(v);
    if (! std::isfinite(number) || number != std::floor(number)
        || number < lo || number > hi) return false;
    out = (int)number;
    return true;
}
bool hasJsonProperty(const juce::var& object, const char* name) {
    const auto* dynamic = object.getDynamicObject();
    return dynamic != nullptr && dynamic->hasProperty(juce::Identifier(name));
}
bool boundedMetadata(const juce::String& text){
    int depth=0;bool quoted=false,escaped=false;
    for(const auto* cursor=text.toRawUTF8();*cursor;++cursor){const auto c=*cursor;
        if(quoted){
            if(escaped){if(c=='u'&&std::strncmp(cursor+1,"0000",4)==0)return false;escaped=false;}
            else if(c=='\\')escaped=true;else if(c=='"')quoted=false;
        }else if(c=='"')quoted=true;
        else if(c=='{'||c=='['){if(++depth>32)return false;}
        else if(c=='}'||c==']'){if(--depth<0)return false;}
    }
    return !quoted&&depth==0;
}

juce::Result validate(const Document& d) {
    if (! validText(d.name, 96) || ! validText(d.author, 96)
        || ! validText(d.bank, 64)) return juce::Result::fail("Invalid preset name, author or bank");
    if(d.originalFlMixer.isNotEmpty()&&!flimport::decodeMixerArchive(d.originalFlMixer))return juce::Result::fail("Invalid original FL mixer archive");
    if (d.stereoSeparation < -96 || d.stereoSeparation > 96
        || d.mode < 0 || d.mode > 3 || d.activeSlotCount < legacySlotCount
        || d.activeSlotCount > slotCount || ! finiteRange(d.inputDb, -24, 24)
        || ! finiteRange(d.mix, 0, 1) || ! finiteRange(d.outputDb, -24, 24)
        || d.micPreInput < 0 || d.micPreInput > 3
        || d.micPreTarget < 0 || d.micPreTarget > 3
        || ! finiteRange(d.micPreAmount,0,1)
        || ! finiteRange(d.micPreTrim,0,1)
        || ! finiteRange(d.micGateThreshold,-80.f,-10.f)
        || ! finiteRange(d.micGateRelease,20.f,1000.f)
        || ! finiteRange(d.micGateHold,0.f,250.f)
         || ! finiteRange(d.micGateAttackMs,.5f,25.f)
         || ! finiteRange(d.micGateHysteresisDb,0.f,12.f)
         || ! finiteRange(d.micGateDepth,0.f,1.f)
         || ! finiteRange(d.micTubeGain,-12.f,12.f) || ! finiteRange(d.micTubeDrive,0.f,1.f)
         || ! finiteRange(d.micTubeAir,0.f,6.f) || ! finiteRange(d.micTubeTrim,-12.f,12.f))
        return juce::Result::fail("Invalid global parameter range");
    for(size_t i=0;i<d.auxSend.size();++i)if(!finiteRange(d.auxSend[i],0.f,1.f)||!finiteRange(d.auxReturn[i],0.f,1.f))return juce::Result::fail("Invalid send rack gain");
    for (const auto v : d.macros)
        if (! finiteRange(v, 0, 1)) return juce::Result::fail("Invalid macro value");
    for(const auto v:d.rackSound)if(!finiteRange(v,-1,1))return juce::Result::fail("Invalid rack sound control");
    std::array<bool, slotCount> used {};
    for (const auto& slot : d.slots) {
        if (slot.slotId < 0 || slot.slotId >= slotCount || used[(size_t)slot.slotId]
            || slot.type < 0 || slot.type >= skellpreset::registry::count()
            || ! finiteRange(slot.wet, 0, 1))
            return juce::Result::fail("Invalid chain slot");
        if(slot.type==59){
            if(!nativeMatch::decode(slot.type,slot.nativeMatchState))return juce::Result::fail("Invalid shared vocal chain state");
        }else if(slot.nativeMatchState.isNotEmpty())return juce::Result::fail("Shared vocal state on wrong effect");
        const bool hasHosted=slot.hostBundle.isNotEmpty()||slot.hostClass.isNotEmpty()||slot.hostState.isNotEmpty();
        if((slot.hostLabel.isNotEmpty()&&!validText(slot.hostLabel,120))||(slot.type!=12&&slot.hostLabel.isNotEmpty()))return juce::Result::fail("Invalid hosted effect label");
        // Old archives could contain a blank external placeholder. Preserve
        // that identity but never let it inherit a previous live insert.
        if(hasHosted&&(slot.type!=12||!hostedPreset::valid(slot.hostBundle,slot.hostClass,slot.hostState)))
            return juce::Result::fail("Invalid hosted VST3 identity or preset state");
        if(slot.type==58){
            if(!host::HostedNativeFL::valid({slot.originalFLId,slot.originalFLInstall,slot.originalFLState})||slot.originalFLState.isEmpty())return juce::Result::fail("Invalid original FL identity or state");
        }else if(slot.originalFLId.isNotEmpty()||slot.originalFLInstall.isNotEmpty()||slot.originalFLState.isNotEmpty())return juce::Result::fail("Original FL state on wrong effect");
        if(slot.importedFLName.isNotEmpty()||slot.importedFLState.isNotEmpty()){
            const juce::String name=slot.type==34?"Fruity Parametric EQ 2":slot.type==47?"Fruity Flangus":slot.type==49?"Fruity Chorus":slot.type==53?"Fruity Compressor":"";
            juce::MemoryBlock raw;
            if(name.isEmpty()||slot.importedFLName!=name||!stateEncoding::declaredSize(slot.importedFLState.toRawUTF8(),1,4096)||!raw.fromBase64Encoding(slot.importedFLState)||raw.getSize()>4096||raw.toBase64Encoding()!=slot.importedFLState)return juce::Result::fail("Invalid imported original FL source");
        }
        if(nativeFl::isType(slot.type)){
            if(!nativeFl::decode(slot.type,slot.nativeFlState))return juce::Result::fail("Invalid native FL state");
        }else if(slot.nativeFlState.isNotEmpty())return juce::Result::fail("Native FL state on wrong effect");
        if(nativeDelay::isType(slot.type)){
            if(!nativeDelay::decode(slot.type,slot.nativeDelayState))return juce::Result::fail("Invalid native delay state");
        }else if(slot.nativeDelayState.isNotEmpty())return juce::Result::fail("Native delay state on wrong effect");
        if(slot.flangusPrecise&&slot.type!=47)return juce::Result::fail("Precise Flangus flag on wrong effect");
        used[(size_t)slot.slotId] = true;
        for (const auto v : slot.params)
            if (! finiteRange(v, 0, 1)) return juce::Result::fail("Invalid slot parameter");
        if(!finiteRange(slot.eqOutputDb,-18.f,18.f))return juce::Result::fail("Invalid EQ output gain");
        for (const auto q : slot.eqQ)
            if (! finiteRange(q,0,1))return juce::Result::fail("Invalid EQ bandwidth");
        for(int k=0;k<8;++k)
            if(slot.studioEqKind[(size_t)k]<0 || slot.studioEqKind[(size_t)k]>4)
                return juce::Result::fail("Invalid Studio EQ filter type");
        for(float depth:slot.studioEqDynamic)if(!finiteRange(depth,0.f,1.f))return juce::Result::fail("Invalid EQ dynamic depth");
        for(float v:slot.studioEqThreshold)if(!finiteRange(v,-80.f,0.f))return juce::Result::fail("Invalid EQ Threshold");
        for(float v:slot.studioEqAttack)if(!finiteRange(v,0.5f,200.f))return juce::Result::fail("Invalid EQ Attack");
        for(float v:slot.studioEqRelease)if(!finiteRange(v,5.f,2000.f))return juce::Result::fail("Invalid EQ Release");
        for(float v:slot.studioEqSlope)if(!finiteRange(v,0.f,2.f)||v!=std::round(v))return juce::Result::fail("Invalid EQ Slope");
        for(float v:slot.studioEqExtraShape)if(!finiteRange(v,0.f,2.f)||v!=std::round(v))return juce::Result::fail("Invalid EQ ExtraShape");
        if(slot.auxLane<0||slot.auxLane>6)return juce::Result::fail("Invalid send rack assignment");
        if(slot.duckSource<0 || slot.duckSource>2)return juce::Result::fail("Invalid duck source");
        if(slot.duckRack<0||slot.duckRack>6)return juce::Result::fail("Invalid rack key");
        if(!finiteRange(slot.duckDepth,0.f,1.f) ||
           !finiteRange(slot.duckThreshold,-60.f,-12.f) ||
           !finiteRange(slot.duckRelease,50.f,1500.f) ||
           !finiteRange(slot.duckAttack,2.f,80.f) ||
           !finiteRange(slot.limitAttack,0.f,3.f) || !finiteRange(slot.limitRelease,5.f,500.f))
            return juce::Result::fail("Invalid wet sidechain controls");
        if(!finiteRange(slot.eqLowCut,0,1)||!finiteRange(slot.eqHighCut,0,1))
            return juce::Result::fail("Invalid EQ cut control");
    }
    return juce::Result::ok();
}

juce::var toJson(const Document& d) {
    auto* root = new juce::DynamicObject;
    const bool hosted=std::any_of(d.slots.begin(),d.slots.end(),[](const Slot& s){return s.hostState.isNotEmpty();});
    root->setProperty("schemaVersion", hosted?resourceSchemaVersion:schemaVersion);
    root->setProperty("activeSlotCount", d.activeSlotCount);
    root->setProperty("name", d.name);
    root->setProperty("author", d.author);
    root->setProperty("bank", d.bank);
    if(d.originalFlMixer.isNotEmpty())root->setProperty("originalFlMixer",d.originalFlMixer);
    auto* global = new juce::DynamicObject;
    global->setProperty("mode", d.mode);
    global->setProperty("inputDb", d.inputDb);
    global->setProperty("mix", d.mix);
    global->setProperty("outputDb", d.outputDb);
    global->setProperty("micPreOn", d.micPreOn);
    global->setProperty("micPreInput", d.micPreInput);
    global->setProperty("micPreTarget", d.micPreTarget);
    global->setProperty("micPreAmount", d.micPreAmount);
    global->setProperty("micPreTrim", d.micPreTrim);
    global->setProperty("micGateOn", d.micGateOn);
    global->setProperty("micGateThreshold", d.micGateThreshold);
    global->setProperty("micGateRelease", d.micGateRelease);
    global->setProperty("micGateHold", d.micGateHold);
    global->setProperty("micGateAttackMs",d.micGateAttackMs);
    global->setProperty("micGateHysteresisDb",d.micGateHysteresisDb);
    global->setProperty("micGateDepth",d.micGateDepth);
    global->setProperty("stereoSeparation",d.stereoSeparation);
    {juce::Array<juce::var> lanes;
        bool expanded=false;for(size_t i=3;i<d.auxSend.size();++i)
            expanded|=d.auxEnabled[i]||d.auxTapMain[i]||d.auxInlineReturn[i]||d.auxSend[i]!=1.f||d.auxReturn[i]!=.35f;
        for(const auto& slot:d.slots)expanded|=slot.auxLane>3||slot.duckRack>3;
        const size_t count=expanded?d.auxSend.size():3u;
        for(size_t i=0;i<count;++i){auto* lane=new juce::DynamicObject;lane->setProperty("enabled",d.auxEnabled[i]);lane->setProperty("send",d.auxSend[i]);lane->setProperty("return",d.auxReturn[i]);if(d.auxTapMain[i])lane->setProperty("tapMain",true);if(d.auxInlineReturn[i])lane->setProperty("inlineReturn",true);lanes.add(juce::var(lane));}global->setProperty("auxRacks",juce::var(lanes));}
    global->setProperty("micTubeOn",d.micTubeOn);
    global->setProperty("micTubeGain",d.micTubeGain);global->setProperty("micTubeDrive",d.micTubeDrive);
    global->setProperty("micTubeAir",d.micTubeAir);global->setProperty("micTubeTrim",d.micTubeTrim);
    juce::Array<juce::var> macros;
    for (float value : d.macros) macros.add(value);
    global->setProperty("macros", juce::var(macros));
    juce::Array<juce::var> rackSound;for(float value:d.rackSound)rackSound.add(value);
    global->setProperty("rackSound",juce::var(rackSound));
    root->setProperty("globals", juce::var(global));
    juce::Array<juce::var> chain;
    for (const auto& slot : d.slots) {
        auto* item = new juce::DynamicObject;
        item->setProperty("slotId", slot.slotId);
        item->setProperty("type", slot.type);
        item->setProperty("enabled", slot.enabled);
        item->setProperty("wet", slot.wet);
        juce::Array<juce::var> params;
        for (float value : slot.params) params.add(value);
        item->setProperty("params", juce::var(params));
        if(slot.flangusPrecise)item->setProperty("flangusPrecise",true);
        if(slot.type==58){item->setProperty("originalFLId",slot.originalFLId);item->setProperty("originalFLInstall",slot.originalFLInstall);item->setProperty("originalFLState",slot.originalFLState);}
        if(slot.importedFLState.isNotEmpty()){item->setProperty("importedFLName",slot.importedFLName);item->setProperty("importedFLState",slot.importedFLState);}
        if(slot.hostLabel.isNotEmpty())item->setProperty("hostLabel",slot.hostLabel);
        if(slot.nativeFlState.isNotEmpty())item->setProperty("nativeFlState",slot.nativeFlState);
        if(slot.nativeMatchState.isNotEmpty())item->setProperty("nativeMatchState",slot.nativeMatchState);
        if(slot.nativeDelayState.isNotEmpty())item->setProperty("nativeDelayState",slot.nativeDelayState);
        if(slot.hostState.isNotEmpty()){item->setProperty("hostBundle",slot.hostBundle);item->setProperty("hostClass",slot.hostClass);item->setProperty("hostState",slot.hostState);}
        item->setProperty("eqOutputDb",slot.eqOutputDb);
        juce::Array<juce::var> eqQ;
        for(float value:slot.eqQ)eqQ.add(value);
        item->setProperty("eqQ",juce::var(eqQ));
        juce::Array<juce::var> kinds,enabled;
        for(int k=0;k<8;++k){
            kinds.add(slot.studioEqKind[(size_t)k]);
            enabled.add(slot.studioEqOn[(size_t)k]);
        }
        item->setProperty("studioEqKind",juce::var(kinds));
        item->setProperty("studioEqOn",juce::var(enabled));
        juce::Array<juce::var> dynamics;for(float depth:slot.studioEqDynamic)dynamics.add(depth);
        item->setProperty("studioEqDynamic",juce::var(dynamics));
        {juce::Array<juce::var> v;for(float x:slot.studioEqThreshold)v.add(x);item->setProperty("studioEqThreshold",juce::var(v));}
        {juce::Array<juce::var> v;for(float x:slot.studioEqAttack)v.add(x);item->setProperty("studioEqAttack",juce::var(v));}
        {juce::Array<juce::var> v;for(float x:slot.studioEqRelease)v.add(x);item->setProperty("studioEqRelease",juce::var(v));}
        {juce::Array<juce::var> v;for(float x:slot.studioEqSlope)v.add(x);item->setProperty("studioEqSlope",juce::var(v));}
        {juce::Array<juce::var> v;for(float x:slot.studioEqExtraShape)v.add(x);item->setProperty("studioEqExtraShape",juce::var(v));}
        item->setProperty("eqLowCut",slot.eqLowCut);
        item->setProperty("eqHighCut",slot.eqHighCut);
        item->setProperty("duckOn",slot.duckOn);
        item->setProperty("rightFirst",slot.rightFirst);
        item->setProperty("dubDuckOn",slot.dubDuckOn);
        item->setProperty("duckSource",slot.duckSource);
        if(slot.duckRack!=0)item->setProperty("duckRack",slot.duckRack);
        item->setProperty("parallelReturn",slot.parallelReturn);
        if(slot.auxLane!=0)item->setProperty("auxLane",slot.auxLane);
        item->setProperty("duckExternal",slot.duckExternal);
        item->setProperty("duckEffect",slot.duckEffect);
        item->setProperty("duckDepth",slot.duckDepth);
        item->setProperty("duckThreshold",slot.duckThreshold);
        item->setProperty("duckRelease",slot.duckRelease);
        item->setProperty("duckAttack",slot.duckAttack);
        item->setProperty("limitAttack",slot.limitAttack);item->setProperty("limitRelease",slot.limitRelease);
        chain.add(juce::var(item));
    }
    root->setProperty("chain", juce::var(chain));
    return juce::var(root);
}

juce::Result fromJson(const juce::var& root, Document& out) {
    if (! root.isObject()) return juce::Result::fail("preset.json must be an object");
    Document candidate;
    int version=0;
    if (! decodeInteger(root.getProperty("schemaVersion", {}), 1, resourceSchemaVersion, version))
        return juce::Result::fail("Unsupported schema version");
    if (version == 1) candidate.activeSlotCount = legacySlotCount;
    else if (! decodeInteger(root.getProperty("activeSlotCount", {}),
                             legacySlotCount, slotCount, candidate.activeSlotCount))
        return juce::Result::fail("Invalid rack slot count");
    const auto name=root.getProperty("name", {});
    const auto author=root.getProperty("author", {});
    const auto bank=root.getProperty("bank", {});
    if (! name.isString() || ! author.isString() || ! bank.isString())
        return juce::Result::fail("Missing preset identity");
    candidate.name=name.toString();candidate.author=author.toString();candidate.bank=bank.toString();
    if(hasJsonProperty(root,"originalFlMixer")){
        const auto source=root.getProperty("originalFlMixer",{});
        if(!source.isString()||!flimport::decodeMixerArchive(source.toString()))return juce::Result::fail("Invalid original FL mixer archive");
        candidate.originalFlMixer=source.toString();
    }
    const auto globals=root.getProperty("globals", {});
    if (! globals.isObject() || ! decodeInteger(globals.getProperty("mode", {}), 0, 3, candidate.mode)
        || ! decodeFloat(globals.getProperty("inputDb", {}), -24, 24, candidate.inputDb)
        || ! decodeFloat(globals.getProperty("mix", {}), 0, 1, candidate.mix)
        || ! decodeFloat(globals.getProperty("outputDb", {}), -24, 24, candidate.outputDb))
        return juce::Result::fail("Invalid global values");
    // Optional added fields: do not invalidate v1 or v2 user archives.
    // Distinguish an absent property from explicit JSON null. JUCE represents
    // JSON null as a void var, so isVoid() alone would silently accept null.
    if (hasJsonProperty(globals,"micPreOn")) {
        const auto value=globals.getProperty("micPreOn",{});
        if(!value.isBool())return juce::Result::fail("Invalid mic enabled value");
        candidate.micPreOn=(bool)value;
    }
    if (hasJsonProperty(globals,"micPreInput")
        && !decodeInteger(globals.getProperty("micPreInput",{}),0,3,candidate.micPreInput))
        return juce::Result::fail("Invalid mic input profile");
    if (hasJsonProperty(globals,"micPreTarget")
        && !decodeInteger(globals.getProperty("micPreTarget",{}),0,3,candidate.micPreTarget))
        return juce::Result::fail("Invalid mic target profile");
    if (hasJsonProperty(globals,"micPreAmount")
        && !decodeFloat(globals.getProperty("micPreAmount",{}),0,1,candidate.micPreAmount))
        return juce::Result::fail("Invalid mic amount");
    if (hasJsonProperty(globals,"micPreTrim")
        && !decodeFloat(globals.getProperty("micPreTrim",{}),0,1,candidate.micPreTrim))
        return juce::Result::fail("Invalid mic trim");
    // The new input gate is an optional v2 extension. Existing packages
    // without these fields remain OFF with APVTS defaults. Explicit null,
    // malformed or out-of-range values reject the whole ZIP transactionally.
    if (hasJsonProperty(globals,"micGateOn")) {
        const auto enabled=globals.getProperty("micGateOn",{});
        if(!enabled.isBool())return juce::Result::fail("Invalid mic gate enabled value");
        candidate.micGateOn=(bool)enabled;
    }
    if (hasJsonProperty(globals,"micGateThreshold") &&
        !decodeFloat(globals.getProperty("micGateThreshold",{}),
                     -80.f,-10.f,candidate.micGateThreshold))
        return juce::Result::fail("Invalid mic gate threshold");
    if (hasJsonProperty(globals,"micGateRelease") &&
        !decodeFloat(globals.getProperty("micGateRelease",{}),
                     20.f,1000.f,candidate.micGateRelease))
        return juce::Result::fail("Invalid mic gate release");
    if (hasJsonProperty(globals,"micGateHold") &&
        !decodeFloat(globals.getProperty("micGateHold",{}),
                     0.f,250.f,candidate.micGateHold))
        return juce::Result::fail("Invalid mic gate hold");
    if(hasJsonProperty(globals,"micGateAttackMs") &&
       !decodeFloat(globals.getProperty("micGateAttackMs",{}),.5f,25.f,candidate.micGateAttackMs))
        return juce::Result::fail("Invalid mic gate attack");
    if(hasJsonProperty(globals,"micGateHysteresisDb") &&
       !decodeFloat(globals.getProperty("micGateHysteresisDb",{}),0.f,12.f,candidate.micGateHysteresisDb))
        return juce::Result::fail("Invalid mic gate hysteresis");
    if(hasJsonProperty(globals,"micGateDepth") &&
       !decodeFloat(globals.getProperty("micGateDepth",{}),0.f,1.f,candidate.micGateDepth))
        return juce::Result::fail("Invalid mic gate reduction");
    if(hasJsonProperty(globals,"micTubeOn")) {
        const auto enabled=globals.getProperty("micTubeOn",{});
        if(!enabled.isBool())return juce::Result::fail("Invalid mic preamp enable");
        candidate.micTubeOn=(bool)enabled;
    }
    struct TubeField {const char* id;float lo,hi;float* destination;};
    for(const auto& field:std::array<TubeField,4>{{{"micTubeGain",-12.f,12.f,&candidate.micTubeGain},
        {"micTubeDrive",0.f,1.f,&candidate.micTubeDrive},{"micTubeAir",0.f,6.f,&candidate.micTubeAir},
        {"micTubeTrim",-12.f,12.f,&candidate.micTubeTrim}}})
        if(hasJsonProperty(globals,field.id) && !decodeFloat(globals.getProperty(field.id,{}),field.lo,field.hi,*field.destination))
            return juce::Result::fail("Invalid mic preamp parameter");
    // Stereo separation is a strict integer in the supplied raw range. Absent
    // in pre-R6 archives, where candidate.stereoSeparation stays at neutral 0.
    if(hasJsonProperty(globals,"auxRacks")){
        const auto lanes=globals.getProperty("auxRacks",{});
        if(!lanes.isArray()||(lanes.getArray()->size()!=3&&lanes.getArray()->size()!=6))return juce::Result::fail("Invalid send rack array");
        for(int i=0;i<lanes.getArray()->size();++i){const auto lane=(*lanes.getArray())[i];const auto on=lane.getProperty("enabled",{});
            if(!on.isBool()||!decodeFloat(lane.getProperty("send",{}),0.f,1.f,candidate.auxSend[(size_t)i])||!decodeFloat(lane.getProperty("return",{}),0.f,1.f,candidate.auxReturn[(size_t)i]))return juce::Result::fail("Invalid send rack settings");
            candidate.auxEnabled[(size_t)i]=(bool)on;
            if(hasJsonProperty(lane,"tapMain")){const auto tap=lane.getProperty("tapMain",{});if(!tap.isBool())return juce::Result::fail("Invalid send rack tap");candidate.auxTapMain[(size_t)i]=(bool)tap;}
            if(hasJsonProperty(lane,"inlineReturn")){const auto ret=lane.getProperty("inlineReturn",{});if(!ret.isBool())return juce::Result::fail("Invalid inline return");candidate.auxInlineReturn[(size_t)i]=(bool)ret;}}
    }
    if(hasJsonProperty(globals,"stereoSeparation") &&
       !decodeInteger(globals.getProperty("stereoSeparation",{}),-96,96,
                      candidate.stereoSeparation))
        return juce::Result::fail("Invalid stereo separation");
    // Schema-v2 macros were added as an optional extension. Older v1/v2
    // archives without the property retain neutral 50% host defaults.
    // If present (including explicit null), the array remains strictly
    // validated and transactional.
    if (hasJsonProperty(globals,"macros")) {
        const auto macros=globals.getProperty("macros",{});
        if (!macros.isArray() || macros.getArray()->size() != (int)candidate.macros.size())
            return juce::Result::fail("Eight macros required");
        for (int k=0;k<(int)candidate.macros.size();++k)
            if (!decodeFloat((*macros.getArray())[k],0,1,candidate.macros[(size_t)k]))
                return juce::Result::fail("Invalid macro value");
    }
    const auto chain=root.getProperty("chain", {});
    if(hasJsonProperty(globals,"rackSound")){
        const auto amounts=globals.getProperty("rackSound",{});
        if(!amounts.isArray()||amounts.getArray()->size()!=4)return juce::Result::fail("Four rack sound controls required");
        for(int k=0;k<4;++k)if(!decodeFloat((*amounts.getArray())[k],-1,1,candidate.rackSound[(size_t)k]))return juce::Result::fail("Invalid rack sound control");
    }
    const int encodedSlots=version==1?legacySlotCount:slotCount;
    if (! chain.isArray() || chain.getArray()->size()!=encodedSlots)
        return juce::Result::fail("Invalid chain slot count for schema");
    // V1 had ten physical IDs. New inactive slots are appended in stable order.
    for (int i=encodedSlots;i<slotCount;++i) {
        candidate.slots[(size_t)i].slotId=i;
        candidate.slots[(size_t)i].type=0;
        candidate.slots[(size_t)i].enabled=false;
        candidate.slots[(size_t)i].wet=1.f;
        candidate.slots[(size_t)i].params.fill(.5f);
    }
    for (int i=0;i<encodedSlots;++i) {
        const auto item=(*chain.getArray())[i];
        if (!item.isObject() || item.getDynamicObject()==nullptr)
            return juce::Result::fail("Invalid chain entry");
        auto& slot=candidate.slots[(size_t)i];
        const auto enabled=item.getProperty("enabled", {});
        if (! decodeInteger(item.getProperty("slotId", {}),0,encodedSlots-1,slot.slotId)
            || ! decodeInteger(item.getProperty("type", {}),0,
                            skellpreset::registry::count()-1,slot.type)
            || ! enabled.isBool()
            || ! decodeFloat(item.getProperty("wet", {}),0,1,slot.wet))
            return juce::Result::fail("Invalid chain metadata");
        slot.enabled=(bool)enabled;
        for(const auto* key:{"hostBundle","hostClass","hostState"})if(hasJsonProperty(item,key)&&!item.getProperty(key,{}).isString())return juce::Result::fail("Invalid hosted VST3 metadata encoding");
        slot.hostBundle=item.getProperty("hostBundle",{}).toString();slot.hostClass=item.getProperty("hostClass",{}).toString();slot.hostState=item.getProperty("hostState",{}).toString();
        for(const auto* key:{"originalFLId","originalFLInstall","originalFLState"})if(hasJsonProperty(item,key)&&!item.getProperty(key,{}).isString())return juce::Result::fail("Invalid original FL metadata encoding");
        slot.originalFLId=item.getProperty("originalFLId",{}).toString();slot.originalFLInstall=item.getProperty("originalFLInstall",{}).toString();slot.originalFLState=item.getProperty("originalFLState",{}).toString();
        if(hasJsonProperty(item,"hostLabel")&&!item.getProperty("hostLabel",{}).isString())return juce::Result::fail("Invalid hosted effect label");
        slot.hostLabel=item.getProperty("hostLabel",{}).toString();
        for(const auto* key:{"importedFLName","importedFLState"})if(hasJsonProperty(item,key)&&!item.getProperty(key,{}).isString())return juce::Result::fail("Invalid imported FL source encoding");
        slot.importedFLName=item.getProperty("importedFLName",{}).toString();slot.importedFLState=item.getProperty("importedFLState",{}).toString();
        if(hasJsonProperty(item,"nativeMatchState")){
            const auto text=item.getProperty("nativeMatchState",{});
            if(!text.isString())return juce::Result::fail("Invalid shared vocal chain encoding");
            slot.nativeMatchState=text.toString();
        }
        if(hasJsonProperty(item,"nativeFlState")){
            const auto rawState=item.getProperty("nativeFlState",{});
            if(!rawState.isString())return juce::Result::fail("Invalid native FL state encoding");
            slot.nativeFlState=rawState.toString();
        }
        if(hasJsonProperty(item,"nativeDelayState")){
            const auto rawState=item.getProperty("nativeDelayState",{});
            if(!rawState.isString())return juce::Result::fail("Invalid native delay state encoding");
            slot.nativeDelayState=rawState.toString();
        }
        if(hasJsonProperty(item,"flangusPrecise")){
            const auto flag=item.getProperty("flangusPrecise",{});
            if(!flag.isBool()||((bool)flag&&slot.type!=47))return juce::Result::fail("Invalid precise Flangus flag");
            slot.flangusPrecise=(bool)flag;
        }
        const auto params=item.getProperty("params", {});
        if (! params.isArray() || params.getArray()->size()!=parameterCount)
            return juce::Result::fail("Each slot requires sixteen parameters");
        for (int k=0;k<parameterCount;++k)
            if (! decodeFloat((*params.getArray())[k],0,1,slot.params[(size_t)k]))
                return juce::Result::fail("Invalid module parameter");
        // Optional extension is compatible with native schema-v1/v2 presets.
        // Malformed Q arrays are rejected transactionally instead of ignored.
        if(hasJsonProperty(item,"eqOutputDb")&&!decodeFloat(item.getProperty("eqOutputDb",{}),-18.f,18.f,slot.eqOutputDb))return juce::Result::fail("Invalid EQ output gain");
        const auto eqQ=item.getProperty("eqQ",{});
        if(hasJsonProperty(item,"eqQ")) {
            if(!eqQ.isArray() || eqQ.getArray()->size()!=8)
                return juce::Result::fail("Invalid eight-band EQ Q array");
            for(int k=0;k<8;++k)
                if(!decodeFloat((*eqQ.getArray())[k],0,1,slot.eqQ[(size_t)k]))
                    return juce::Result::fail("Invalid EQ Q value");
        }
        // Optional Studio band types and enable flags. A bad array
        // rejects the whole ZIP before any destination state is modified.
        const auto kinds=item.getProperty("studioEqKind",{});
        const auto active=item.getProperty("studioEqOn",{});
        if(hasJsonProperty(item,"studioEqKind")){
            if(!kinds.isArray() || kinds.getArray()->size()!=8)
                return juce::Result::fail("Invalid Studio EQ type array");
            for(int k=0;k<8;++k)
                if(!decodeInteger((*kinds.getArray())[k],0,4,
                        slot.studioEqKind[(size_t)k]))
                    return juce::Result::fail("Invalid Studio EQ type value");
        }
        if(hasJsonProperty(item,"studioEqOn")){
            if(!active.isArray() || active.getArray()->size()!=8)
                return juce::Result::fail("Invalid Studio EQ enable array");
            for(int k=0;k<8;++k){
                if(!(*active.getArray())[k].isBool())
                    return juce::Result::fail("Invalid Studio EQ enable value");
                slot.studioEqOn[(size_t)k]=(bool)(*active.getArray())[k];
            }
        }
        if(hasJsonProperty(item,"studioEqDynamic")){
            const auto values=item.getProperty("studioEqDynamic",{});
            if(!values.isArray()||values.getArray()->size()!=8)return juce::Result::fail("Invalid EQ dynamic array");
            for(int k=0;k<8;++k)if(!decodeFloat((*values.getArray())[k],0.f,1.f,slot.studioEqDynamic[(size_t)k]))return juce::Result::fail("Invalid EQ dynamic depth");
        }
        if(hasJsonProperty(item,"studioEqThreshold")){
            const auto values=item.getProperty("studioEqThreshold",{});
            if(!values.isArray()||values.getArray()->size()!=8)return juce::Result::fail("Invalid EQ Threshold array");
            for(int k=0;k<8;++k)if(!decodeFloat((*values.getArray())[k],-80.f,0.f,slot.studioEqThreshold[(size_t)k]))return juce::Result::fail("Invalid EQ Threshold");
        }
        if(hasJsonProperty(item,"studioEqAttack")){
            const auto values=item.getProperty("studioEqAttack",{});
            if(!values.isArray()||values.getArray()->size()!=8)return juce::Result::fail("Invalid EQ Attack array");
            for(int k=0;k<8;++k)if(!decodeFloat((*values.getArray())[k],0.5f,200.f,slot.studioEqAttack[(size_t)k]))return juce::Result::fail("Invalid EQ Attack");
        }
        if(hasJsonProperty(item,"studioEqRelease")){
            const auto values=item.getProperty("studioEqRelease",{});
            if(!values.isArray()||values.getArray()->size()!=8)return juce::Result::fail("Invalid EQ Release array");
            for(int k=0;k<8;++k)if(!decodeFloat((*values.getArray())[k],5.f,2000.f,slot.studioEqRelease[(size_t)k]))return juce::Result::fail("Invalid EQ Release");
        }
        if(hasJsonProperty(item,"studioEqSlope")){
            const auto values=item.getProperty("studioEqSlope",{});
            if(!values.isArray()||values.getArray()->size()!=8)return juce::Result::fail("Invalid EQ Slope array");
            for(int k=0;k<8;++k)if(!decodeFloat((*values.getArray())[k],0.f,2.f,slot.studioEqSlope[(size_t)k])||slot.studioEqSlope[(size_t)k]!=std::round(slot.studioEqSlope[(size_t)k]))return juce::Result::fail("Invalid EQ Slope");
        }
        if(hasJsonProperty(item,"studioEqExtraShape")){
            const auto values=item.getProperty("studioEqExtraShape",{});
            if(!values.isArray()||values.getArray()->size()!=8)return juce::Result::fail("Invalid EQ extra shape array");
            for(int k=0;k<8;++k)if(!decodeFloat((*values.getArray())[k],0.f,2.f,slot.studioEqExtraShape[(size_t)k])||slot.studioEqExtraShape[(size_t)k]!=std::round(slot.studioEqExtraShape[(size_t)k]))return juce::Result::fail("Invalid EQ extra shape");
        }
        // If absent, old presets remain dry/FX identical. Bad values are
        // rejected before ANY live destination parameters are changed.
        if(hasJsonProperty(item,"duckOn")) {
            const auto duckEnabled=item.getProperty("duckOn",{});
            if(!duckEnabled.isBool())
                return juce::Result::fail("Invalid wet sidechain enable");
            slot.duckOn=(bool)duckEnabled;
        }
        if(hasJsonProperty(item,"rightFirst")) {
            const auto v=item.getProperty("rightFirst",{});
            if(!v.isBool())return juce::Result::fail("Invalid right-first send flag");
            slot.rightFirst=(bool)v;
        }
        if(hasJsonProperty(item,"dubDuckOn")) {
            const auto v=item.getProperty("dubDuckOn",{});
            if(!v.isBool())return juce::Result::fail("Invalid dub sidechain flag");
            slot.dubDuckOn=(bool)v;
        }
        if(hasJsonProperty(item,"auxLane")&&!decodeInteger(item.getProperty("auxLane",{}),0,6,slot.auxLane))return juce::Result::fail("Invalid send rack assignment");
        if(hasJsonProperty(item,"duckRack")&&!decodeInteger(item.getProperty("duckRack",{}),0,6,slot.duckRack))return juce::Result::fail("Invalid rack key");
        if(hasJsonProperty(item,"duckSource") && !decodeInteger(item.getProperty("duckSource",{}),0,2,slot.duckSource))
            return juce::Result::fail("Invalid duck source");
        if(hasJsonProperty(item,"duckEffect")) {
            const auto flag=item.getProperty("duckEffect",{});
            if(!flag.isBool())return juce::Result::fail("Invalid effect sidechain flag");
            slot.duckEffect=(bool)flag;
        }
        if(hasJsonProperty(item,"duckExternal")) {
            const auto flag=item.getProperty("duckExternal",{});
            if(!flag.isBool())return juce::Result::fail("Invalid external sidechain flag");
            slot.duckExternal=(bool)flag;
        }
        if(hasJsonProperty(item,"parallelReturn")) {
            const auto flag=item.getProperty("parallelReturn",{});
            if(!flag.isBool())return juce::Result::fail("Invalid parallel return flag");
            slot.parallelReturn=(bool)flag;
        }
        if((hasJsonProperty(item,"duckDepth") &&
            !decodeFloat(item.getProperty("duckDepth",{}),0.f,1.f,slot.duckDepth)) ||
           (hasJsonProperty(item,"duckThreshold") &&
            !decodeFloat(item.getProperty("duckThreshold",{}),-60.f,-12.f,
                         slot.duckThreshold)) ||
           (hasJsonProperty(item,"duckRelease") &&
            !decodeFloat(item.getProperty("duckRelease",{}),50.f,1500.f,
                         slot.duckRelease)) ||
           (hasJsonProperty(item,"duckAttack") &&
            !decodeFloat(item.getProperty("duckAttack",{}),2.f,80.f,
                         slot.duckAttack)) ||
           (hasJsonProperty(item,"limitAttack") && !decodeFloat(item.getProperty("limitAttack",{}),0.f,3.f,slot.limitAttack)) ||
           (hasJsonProperty(item,"limitRelease") && !decodeFloat(item.getProperty("limitRelease",{}),5.f,500.f,slot.limitRelease)))
            return juce::Result::fail("Invalid slot dynamics parameter");
        // Optional extensions keep legacy .skellpreset v1 and v2 readable.
        const auto lo=item.getProperty("eqLowCut",{});
        const auto hi=item.getProperty("eqHighCut",{});
        if((hasJsonProperty(item,"eqLowCut") && !decodeFloat(lo,0,1,slot.eqLowCut))
            ||(hasJsonProperty(item,"eqHighCut") && !decodeFloat(hi,0,1,slot.eqHighCut)))
            return juce::Result::fail("Invalid EQ cut value");
    }
    if (auto status=validate(candidate);status.failed())return status;
    out=std::move(candidate); // transactional: no partial changes on bad packages
    return juce::Result::ok();
}
} // namespace

juce::Result write(const juce::File& target,const Document& document) {
    if (! target.hasFileExtension(".skellpreset"))
        return juce::Result::fail("Choose a .skellpreset file");
    if (auto status=validate(document);status.failed())return status;
    auto metadata=toJson(document);
    auto json=juce::JSON::toString(metadata, true);
    juce::ZipFile::Builder builder;
    std::vector<resources::Member> members;
    if(json.getNumBytesAsUTF8()>maxJsonBytes){
        if(auto status=resources::encode(metadata,members);status.failed())return status;
        json=juce::JSON::toString(metadata,true);
        if(json.getNumBytesAsUTF8()>maxJsonBytes)return juce::Result::fail("Preset metadata exceeds size limit");
    }
    builder.addEntry(new juce::MemoryInputStream(json.toRawUTF8(), (size_t)json.getNumBytesAsUTF8(), true),
                     6, "preset.json", juce::Time::getCurrentTime());
    for(const auto& member:members)builder.addEntry(new juce::MemoryInputStream(member.text.toRawUTF8(),member.text.getNumBytesAsUTF8(),true),6,member.file,juce::Time::getCurrentTime());
    juce::TemporaryFile temp(target);
    {
        auto output=temp.getFile().createOutputStream();
        if (! output)return juce::Result::fail("Unable to create preset file");
        if (! builder.writeToStream(*output,nullptr))return juce::Result::fail("ZIP writer failed");
        output->flush();
        if (output->getStatus().failed())return juce::Result::fail("Preset write failed");
        if(output->getPosition()>maxArchiveBytes)return juce::Result::fail("Preset archive exceeds size limit");
    }
    if (! temp.overwriteTargetFileWithTemporary())return juce::Result::fail("Could not atomically save preset");
    return juce::Result::ok();
}

static juce::Result readArchive(juce::ZipFile& archive,Document& result) {
    if(archive.getNumEntries()<1||archive.getNumEntries()>resources::maxEntries)return juce::Result::fail("Invalid preset archive member count");
    juce::StringArray names;juce::int64 expanded=0;
    for(int i=0;i<archive.getNumEntries();++i){const auto* member=archive.getEntry(i);
        if(!member||member->isSymbolicLink||member->uncompressedSize<=0||names.contains(member->filename))return juce::Result::fail("Invalid or duplicate preset archive member");
        names.add(member->filename);const auto limit=member->filename=="preset.json"?maxJsonBytes:resources::maxMemberBytes;
        if(member->uncompressedSize>limit)return juce::Result::fail("Preset archive member exceeds size limit");
        expanded+=member->uncompressedSize;if(expanded>resources::maxTotalBytes+maxJsonBytes)return juce::Result::fail("Preset expansion budget exceeded");
    }
    const int metadata=archive.getIndexOfFileName("preset.json",false);
    if(metadata<0)return juce::Result::fail("Preset metadata is missing");
    const auto* entry=archive.getEntry(metadata);
    if (! entry || entry->filename!="preset.json" || entry->isSymbolicLink
        || entry->uncompressedSize<=0 || entry->uncompressedSize>maxJsonBytes)
        return juce::Result::fail("Invalid or unsafe archive entry");
    std::unique_ptr<juce::InputStream> stream(archive.createStreamForEntry(metadata));
    if (! stream)return juce::Result::fail("Corrupted preset archive");
    juce::MemoryBlock data;
    stream->readIntoMemoryBlock(data, (size_t)maxJsonBytes+1);
    if (data.getSize()!=(size_t)entry->uncompressedSize)
        return juce::Result::fail("Truncated or oversized preset JSON");
    const auto text=juce::String::fromUTF8(static_cast<const char*>(data.getData()),static_cast<int>(data.getSize()));
    if(text.getNumBytesAsUTF8()!=data.getSize()||std::memcmp(text.toRawUTF8(),data.getData(),data.getSize())!=0||!boundedMetadata(text))return juce::Result::fail("Invalid preset text encoding or nesting");
    auto document=juce::JSON::parse(text);
    if(auto status=resources::decode(document,archive,metadata);status.failed())return status;
    return fromJson(document,result);
}
juce::Result read(const juce::File& source,Document& result) {
    if (! source.existsAsFile() || source.getSize()>maxArchiveBytes
        || ! source.hasFileExtension(".skellpreset"))
        return juce::Result::fail("Not a valid .skellpreset file");
    juce::ZipFile archive(source);
    return readArchive(archive,result);
}
juce::Result readMemory(const juce::MemoryBlock& source,Document& result) {
    if(source.getSize()==0 || source.getSize()>(size_t)maxArchiveBytes)
        return juce::Result::fail("Invalid preset byte count");
    juce::MemoryInputStream input(source,false);
    juce::ZipFile archive(input);
    return readArchive(archive,result);
}
} // namespace skellpreset::package
