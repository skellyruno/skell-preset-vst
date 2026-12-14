#pragma once
#include "../Source/chain/HostedPresetSerialization.h"
#include "../Source/host/HostedNativeFL.h"
static void hostedStateCases(const juce::File& dir){
    namespace P=skellpreset::package;namespace H=skellpreset::hostedPreset;
    {
        juce::MemoryBlock boundary(skellpreset::isolated::maxStateBytes,true);
        check(skellpreset::host::HostedNativeFL::decodePayload(boundary.toBase64Encoding()).has_value(),"Native worker accepts a complete 2 MiB state");
        boundary.setSize(skellpreset::isolated::maxStateBytes+1,true);
        check(!skellpreset::host::HostedNativeFL::decodePayload(boundary.toBase64Encoding()).has_value(),"Native worker rejects over-capacity state without truncation");
    }
    {
        P::Document native,recalled;auto& slot=native.slots[0];slot.type=34;slot.importedFLName="Fruity Parametric EQ 2";slot.importedFLState=juce::MemoryBlock("source",6).toBase64Encoding();
        const auto saved=testFile(dir,"mapped-original-source");
        check(P::write(saved,native).wasOk()&&P::read(saved,recalled).wasOk()&&recalled.slots[0].importedFLState==slot.importedFLState,"Mapped original source survives package recall");
        slot.importedFLName="arbitrary.dll";check(P::write(saved,native).failed(),"Reject unrelated original source identity");
        slot.importedFLName="Fruity Parametric EQ 2";slot.importedFLState="2147483647.A";check(P::write(saved,native).failed(),"Reject oversized mapped source before decode");
    }
    juce::MemoryOutputStream fixture;
    fixture.write("VST3",4);fixture.writeInt(1);fixture.write("0123456789ABCDEF0123456789ABCDEF",32);
    constexpr int payload=1024*1024;fixture.writeInt64(48+payload);
    juce::MemoryBlock raw(payload);juce::Random(762).fillBitsRandomly(raw.getData(),raw.getSize());fixture.write(raw.getData(),raw.getSize());
    fixture.write("List",4);fixture.writeInt(1);fixture.write("Comp",4);fixture.writeInt64(48);fixture.writeInt64(payload);
    const auto bytes=fixture.getMemoryBlock();const auto encoded=bytes.toBase64Encoding();
    check(H::decode(encoded).has_value(),"Validate bounded standard VST3 envelope");
    check(H::classHash(H::fullClassKey(bytes)).has_value()&&H::valid("Missing.vst3",H::fullClassKey(bytes),encoded),"Retain full-FUID missing VST3 state");
    check(!H::valid("Missing.vst3","vst3-class:fuid:FEDCBA9876543210FEDCBA9876543210",encoded),"Reject mismatched full-FUID placeholder metadata");
    P::Document rack;for(int i=0;i<2;++i){auto& s=rack.slots[(size_t)i];s.type=12;s.enabled=true;s.hostBundle="Owned Fixture.vst3";s.hostClass="vst3-class:1234:Owned Fixture";s.hostState=encoded;}
    auto second=bytes;static_cast<char*>(second.getData())[60]^=1;rack.slots[1].hostState=second.toBase64Encoding();
    const auto file=testFile(dir,"large-hosted-rack");P::Document recalled;
    check(P::write(file,rack).wasOk()&&P::read(file,recalled).wasOk()&&recalled.slots[0].hostState==encoded&&recalled.slots[1].hostState==rack.slots[1].hostState,"Two distinct large VST3 states survive native package recall");
    juce::MemoryBlock before;file.loadFileAsData(before);
    for(const auto* invalid:{"../Owned Fixture.vst3","C:\\Owned Fixture.vst3","Owned Fixture.dll","bad\n.vst3"}){
        rack.slots[0].hostBundle=invalid;check(P::write(file,rack).failed(),"Reject executable path or invalid hosted bundle identity");
    }
    juce::MemoryBlock after;file.loadFileAsData(after);check(before==after,"Invalid hosted identity cannot overwrite a working preset");
    rack.slots[0].hostBundle="Owned Fixture.vst3";rack.slots[0].type=1;
    check(P::write(file,rack).failed(),"Reject VST3 state attached to a native effect");
    for(const auto& invalid:{juce::String("2147483647.A"),encoded+"A",juce::String("0.")})check(!H::decode(invalid),"Reject unbounded or malformed hosted state before allocation");
    auto corrupt=bytes;auto* p=static_cast<unsigned char*>(corrupt.getData());std::memset(p+40,0xff,8);
    check(!H::validBytes(corrupt),"Reject overflowing VST3 chunk-list offset");
    corrupt=bytes;p=static_cast<unsigned char*>(corrupt.getData());std::memset(p+48+payload+20,0xff,8);
    check(!H::validBytes(corrupt),"Reject overflowing VST3 component length");
    P::Document legacy;legacy.slots[0].type=12;legacy.slots[0].enabled=true;
    check(P::write(file,legacy).wasOk()&&P::read(file,recalled).wasOk()&&recalled.slots[0].hostState.isEmpty(),"Historical empty VST3 placeholders remain readable");
}
