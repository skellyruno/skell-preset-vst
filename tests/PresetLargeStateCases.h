#pragma once
#include "../Source/host/IsolatedAudioTransport.h"
// Actual native archive reader/writer regression; all opaque bytes are synthetic.
static void largeStateCases(const juce::File& dir){
    namespace P=skellpreset::package;
    juce::MemoryBlock raw(1024*1024);juce::Random random(7301);random.fillBitsRandomly(raw.getData(),raw.getSize());
    P::Document source;source.name="Large native rack";source.activeSlotCount=16;
    for(auto& slot:source.slots){static_cast<unsigned char*>(raw.getData())[0]=static_cast<unsigned char>(slot.slotId);slot.type=58;slot.enabled=true;slot.originalFLId=slot.slotId%2?"Fruity Love Philter":"Fruity Limiter";slot.originalFLInstall="FL Studio 2025";slot.originalFLState=raw.toBase64Encoding();}
    std::swap(source.slots[2],source.slots[7]);const auto encoded=source.slots[15].originalFLState;
    const auto path=testFile(dir,"sixteen-large-states");
    check(P::write(path,source).wasOk(),"Save sixteen full 1 MiB native states");
    check(path.getSize()>4*1024*1024&&path.getSize()<P::maxArchiveBytes,"Large incompressible rack exceeds old archive cap within new bound");
    P::Document loaded;const auto read=P::read(path,loaded);
    check(read.wasOk(),"Read large native state archive");
    bool exact=read.wasOk();for(size_t i=0;i<loaded.slots.size();++i){const auto& slot=loaded.slots[i];exact&=slot.type==58&&slot.slotId==source.slots[i].slotId&&slot.originalFLId==source.slots[i].originalFLId&&slot.originalFLState==source.slots[i].originalFLState;}
    check(exact,"All sixteen native states remain byte-exact");
    juce::ZipFile archive(path);const int jsonIndex=archive.getIndexOfFileName("preset.json",false);
    check(jsonIndex>=0&&archive.getNumEntries()==17&&archive.getEntry(jsonIndex)->uncompressedSize<=256*1024,"Large archive retains bounded metadata and one state per slot");
    if(jsonIndex<0)return;
    std::unique_ptr<juce::InputStream> metadata(archive.createStreamForEntry(jsonIndex));
    const auto json=metadata?metadata->readEntireStreamAsString():juce::String{};
    check(static_cast<int>(juce::JSON::parse(json).getProperty("schemaVersion",{}))==3,"Only large archives select resource schema v3");
    const auto rewrite=[&](const char* suffix,int operation){
        const auto target=testFile(dir,suffix);juce::ZipFile::Builder builder;
        for(int i=0;i<archive.getNumEntries();++i){const auto* entry=archive.getEntry(i);
            if(operation==1&&i!=jsonIndex)continue; // required resource missing
            std::unique_ptr<juce::InputStream> input(archive.createStreamForEntry(i));juce::MemoryBlock data;
            if(!input){check(false,"Read integrity fixture source");return;}
            input->readIntoMemoryBlock(data);
            if(operation==0&&i!=jsonIndex)static_cast<char*>(data.getData())[data.getSize()/2]^=1;
            if(operation==3&&i==jsonIndex){auto root=juce::JSON::parse(json);auto chain=root.getProperty("chain",{});
                if(auto* slots=chain.getArray())(*slots)[0].getProperty("originalFLStateResource",{}).getDynamicObject()->setProperty("file","../outside");
                const auto changed=juce::JSON::toString(root);data=juce::MemoryBlock(changed.toRawUTF8(),changed.getNumBytesAsUTF8());}
            builder.addEntry(new juce::MemoryInputStream(data,true),6,entry->filename,juce::Time::getCurrentTime());
        }
        if(operation==2)builder.addEntry(new juce::MemoryInputStream("x",1,true),6,"../outside",juce::Time::getCurrentTime());
        if(operation==4)builder.addEntry(new juce::MemoryInputStream(json.toRawUTF8(),json.getNumBytesAsUTF8(),true),6,"preset.json",juce::Time::getCurrentTime());
        auto output=target.createOutputStream();if(!output||!builder.writeToStream(*output,nullptr)){check(false,"Write integrity fixture");return;}output.reset();
        P::Document previous=loaded;const auto result=P::read(target,previous);
        check(result.failed()&&previous.name==loaded.name&&previous.slots[15].originalFLState==encoded,suffix);
    };
    rewrite("Reject changed resource digest without modifying loaded preset",0);
    rewrite("Reject missing state resources transactionally",1);
    rewrite("Reject unreferenced traversal archive member",2);
    rewrite("Reject resource filename traversal",3);
    rewrite("Reject duplicate metadata members",4);
    const auto deepFile=testFile(dir,"deep-metadata");
    const auto deep="{\"extra\":"+juce::String::repeatedString("[",24000)+"0"+juce::String::repeatedString("]",24000)+","+json.substring(1);
    createArchive(deepFile,"preset.json",deep.toStdString());
    P::Document previous=loaded;
    check(P::read(deepFile,previous).failed()&&previous.slots[15].originalFLState==encoded,"Reject deeply nested metadata before recursive parsing");
    juce::MemoryBlock before;path.loadFileAsData(before);
    source.stereoSeparation=97;
    check(P::write(path,source).failed(),"Writer rejects invalid stereo separation before overwrite");
    juce::MemoryBlock after;path.loadFileAsData(after);check(before==after,"Failed overwrite preserves existing archive byte-for-byte");
    source.stereoSeparation=0;juce::MemoryBlock tooBig(skellpreset::isolated::maxStateBytes+1,true);source.slots[0].originalFLState=tooBig.toBase64Encoding();
    check(P::write(path,source).failed(),"Reject native state beyond 2 MiB without truncation");
    after.reset();path.loadFileAsData(after);check(before==after,"Oversized-state failure preserves the working preset");
    P::Document match;match.activeSlotCount=16;
    const auto recipe=nativeMatchedVocalFixture()+juce::String::repeatedString(" ",20000);
    for(auto& slot:match.slots){slot.type=59;slot.enabled=true;slot.nativeMatchState=recipe;}
    const auto matchFile=testFile(dir,"large-native-sound-match");P::Document recalled;
    check(P::write(matchFile,match).wasOk()&&P::read(matchFile,recalled).wasOk()&&recalled.slots[15].nativeMatchState==recipe,"Large Native Sound Match states use lossless resource storage");
}
