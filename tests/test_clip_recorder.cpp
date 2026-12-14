// Integration smoke test: own temp WAV capture, no DAW and no microphone.
// Test is run from JUCE/Windows and verifies real RIFF data, finalization,
// channel count, sample-rate and no drops at normal callback sizes.
#include <JuceHeader.h>
#include "../Source/chain/ClipRecorder.h"
#include <array>
#include <cstdio>
#define REQUIRE(expr) do { if (!(expr)) { std::fprintf(stderr, "Capture test failed: %s\n", #expr); return 1; } } while (false)
#include <cmath>
int main() {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder=juce::File::getSpecialLocation(juce::File::tempDirectory);
    const auto target=folder.getNonexistentChildFile("SkellPresetClipTest",".wav",false);
    skellpreset::capture::ClipRecorder recorder;
    REQUIRE(recorder.start(target,48000.).wasOk());
    REQUIRE(recorder.isRecording());
    if(recorder.reservedFrames()!=192000u)return 1;
    std::array<float,256> left{},right{};
    for(int block=0;block<180;++block) {
        for(int i=0;i<256;++i) {
            const auto phase=(float)(block*256+i)*.039f;
            left[(size_t)i]=.22f*std::sin(phase);
            right[(size_t)i]=.19f*std::sin(phase*.93f);
        }
        recorder.push(left.data(),right.data(),256);
    }
    recorder.stop();
    if(recorder.reservedFrames()!=0u)return 2;
    REQUIRE(!recorder.isRecording());
    REQUIRE(recorder.droppedFrames()==0);
    REQUIRE(recorder.framesWritten()==180ull*256);
    REQUIRE(target.existsAsFile() && target.getSize()>1024);

    juce::AudioFormatManager manager;
    manager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(manager.createReaderFor(target));
    REQUIRE(reader!=nullptr);
    REQUIRE(reader->sampleRate==48000.);
    REQUIRE(reader->numChannels==2);
    REQUIRE(reader->bitsPerSample==24);
    REQUIRE(reader->lengthInSamples==180ll*256);
    juce::AudioBuffer<float> verify(2,512);
    REQUIRE(reader->read(&verify,0,512,0,true,true));
    float energy=0.f;
    for(int i=0;i<512;++i) {
        REQUIRE(std::isfinite(verify.getSample(0,i)));
        REQUIRE(std::isfinite(verify.getSample(1,i)));
        energy+=std::abs(verify.getSample(0,i));
    }
    REQUIRE(energy>10.f);
    reader.reset();
    // The Save dialog permits confirmed replacement. JUCE's file output
    // stream opens at EOF, so a shorter second take must truncate the old WAV.
    const auto originalSize=target.getSize();
    REQUIRE(recorder.start(target,48000.).wasOk());
    REQUIRE(target.getSize()==originalSize);
    recorder.push(left.data(),right.data(),256);
    recorder.stop();
    REQUIRE(target.getSize()<originalSize);
    reader.reset(manager.createReaderFor(target));
    REQUIRE(reader!=nullptr && reader->lengthInSamples==256);
    REQUIRE(reader->read(&verify,0,256,0,true,true));
    for(int i=0;i<256;++i){
        REQUIRE(std::abs(verify.getSample(0,i)-left[(size_t)i])<2.e-7f);
        REQUIRE(std::abs(verify.getSample(1,i)-right[(size_t)i])<2.e-7f);
    }
    reader.reset();
    target.deleteFile();
    const auto second=folder.getNonexistentChildFile("SkellPresetClipRearm",".wav",false);
    if(recorder.start(second,96000.).failed()||recorder.reservedFrames()!=384000u)return 3;
    REQUIRE(recorder.start(second.withFileExtension(".txt"),96000.).failed());
    REQUIRE(recorder.isRecording() && recorder.reservedFrames()==384000u);
    REQUIRE(recorder.start(second,0.).failed());
    REQUIRE(recorder.isRecording() && recorder.reservedFrames()==384000u);
    recorder.push(left.data(),right.data(),256);recorder.stop();
    if(recorder.reservedFrames()!=0u||recorder.framesWritten()!=256u)return 4;
    second.deleteFile();
    // A destination changed by another program cannot discard the new take.
    const auto blocked=folder.getNonexistentChildFile("SkellPresetClipBlocked",".wav",false);
    REQUIRE(recorder.start(blocked,48000.).wasOk());
    REQUIRE(blocked.createDirectory().wasOk());
    recorder.push(left.data(),right.data(),256);
    REQUIRE(recorder.stop().failed());
    const auto recovery=recorder.lastTakeFile();
    REQUIRE(recovery!=blocked && recovery.existsAsFile() && blocked.isDirectory());
    reader.reset(manager.createReaderFor(recovery));
    REQUIRE(reader!=nullptr && reader->lengthInSamples==256);
    reader.reset();recovery.deleteFile();blocked.deleteFile();
    return 0;
}
