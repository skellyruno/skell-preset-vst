#pragma once
#include "../Source/chain/MatchMixRefinement.h"
inline int matchWorkflowAudit(const juce::File& dryFile,const juce::File& referenceFile,const juce::File& report){
    using namespace skellpreset::liveMatch;
    if(report.exists())return 2;
    auto read=[](const juce::File& file,Audio& audio){
        if(file.getSize()<=0||file.getSize()>128*1024*1024)return false;
        juce::AudioFormatManager formats;formats.registerBasicFormats();std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        if(!reader||reader->numChannels<1||reader->numChannels>2||reader->sampleRate<8000||reader->sampleRate>192000)return false;
        const int n=(int)std::min(reader->lengthInSamples,(juce::int64)(reader->sampleRate*20));juce::AudioBuffer<float> buffer(2,n);
        if(n<reader->sampleRate*6||!reader->read(&buffer,0,n,0,true,true))return false;
        audio.rate=reader->sampleRate;audio.stereo.resize((size_t)n*2);
        for(int i=0;i<n;++i){audio.stereo[(size_t)i*2]=buffer.getSample(0,i);audio.stereo[(size_t)i*2+1]=reader->numChannels==1?buffer.getSample(0,i):buffer.getSample(1,i);}return true;
    };
    Audio dry,reference;if(!read(dryFile,dry)||!read(referenceFile,reference))return 2;
    const auto a=measure(dry,{0,dry.frames()},nullptr,nullptr,true),b=measure(reference,{0,reference.frames()},nullptr,nullptr,true);
    std::fprintf(stderr,"Reference benchmark: uncached source analysis\n");std::fflush(stderr);
    const auto t0=juce::Time::getMillisecondCounterHiRes();const auto before=optimizeReferenceMix(dry,a,reference,b,nullptr,nullptr,false);
    const auto t1=juce::Time::getMillisecondCounterHiRes();
    std::fprintf(stderr,"Reference benchmark: cached source analysis\n");std::fflush(stderr);
    const auto after=optimizeReferenceMix(dry,a,reference,b,nullptr,nullptr,true);const auto t2=juce::Time::getMillisecondCounterHiRes();
    bool same=before.result.valid==after.result.valid&&before.paired==after.paired&&before.result.final==after.result.final&&before.result.holdoutFinal==after.result.holdoutFinal&&before.result.tested==after.result.tested;
    NativeCandidate left(dry.rate,before.result.recipe),right(dry.rate,after.result.recipe);
    for(size_t i=0;i<dry.frames()&&same;++i)same=left.process(dry.stereo[2*i],dry.stereo[2*i+1])==right.process(dry.stereo[2*i],dry.stereo[2*i+1]);
    auto* result=new juce::DynamicObject;result->setProperty("uncached_ms",t1-t0);result->setProperty("cached_ms",t2-t1);result->setProperty("exact_scores_and_audio",same);
    result->setProperty("valid",after.result.valid);result->setProperty("paired",after.paired);result->setProperty("candidates",after.result.tested);result->setProperty("rate",dry.rate);result->setProperty("frames",(juce::int64)dry.frames());
    if(!report.replaceWithText(juce::JSON::toString(juce::var(result))))return 2;
    return same?0:1;
}
