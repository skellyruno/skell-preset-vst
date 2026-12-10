#include <JuceHeader.h>
#include <cmath>
#include <cstring>

// Owned, deliberately tiny hosted-effect fixture: gain x0.5, no lookahead.
class SkellHostFixtureProcessor final : public juce::AudioProcessor {
public:
    SkellHostFixtureProcessor()
        : juce::AudioProcessor(BusesProperties()
            .withInput("Input",juce::AudioChannelSet::stereo(),true)
            .withInput("Sidechain",juce::AudioChannelSet::mono(),false)
            .withOutput("Output",juce::AudioChannelSet::stereo(),true)) {
        addParameter(level=new juce::AudioParameterFloat(juce::ParameterID{"gain",1},"Gain",0.f,1.f,.5f));
    }
    void prepareToPlay(double,int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        return l.inputBuses.size()==2 && l.outputBuses.size()==1
            && l.getMainInputChannelSet()==juce::AudioChannelSet::stereo()
            && l.getMainOutputChannelSet()==juce::AudioChannelSet::stereo()
            && (l.inputBuses[1].isDisabled() || l.inputBuses[1]==juce::AudioChannelSet::mono());
    }
    void processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer&) override {
        // If an actual host forwards the expected transport snapshot, switch
        // to quarter gain. The Windows probe must then detect the difference
        // in audio output, not merely inspect an unattached playhead object.
        float gain=level->get();
        if(auto* playhead=getPlayHead())
            if(const auto info=playhead->getPosition()) {
                const auto bpm=info->getBpm();
                const auto samples=info->getTimeInSamples();
                const auto ppq=info->getPpqPosition();
                if(info->getIsPlaying() && bpm && samples && ppq
                   && std::abs(*bpm-96.)<1.e-8 && *samples==48240
                   && std::abs(*ppq-12.008)<1.e-8)
                    gain*=.5f;
            }
        for(int ch=0;ch<buffer.getNumChannels();++ch)
            buffer.applyGain(ch,0,buffer.getNumSamples(),gain);
    }
    bool hasEditor() const override {return false;}
    juce::AudioProcessorEditor* createEditor() override {return nullptr;}
    const juce::String getName() const override {return "Skell Host Fixture"; }
    bool acceptsMidi() const override{return false;}
    bool producesMidi() const override{return false;}
    bool isMidiEffect() const override{return false;}
    double getTailLengthSeconds() const override {return 0.;}
    int getNumPrograms() override{return 1;}
    int getCurrentProgram() override{return 0;}
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override {return "Half Gain";}
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& data) override {
        data.reset();data.append("SHF2",4);const float value=level->get();data.append(&value,sizeof(value));
    }
    void setStateInformation(const void* data,int size) override {
        if(size!=8||std::memcmp(data,"SHF2",4)!=0)return;
        float value=0;std::memcpy(&value,static_cast<const char*>(data)+4,4);
        if(std::isfinite(value)&&value>=0.f&&value<=1.f)level->setValueNotifyingHost(value);
    }
private:
    juce::AudioParameterFloat* level=nullptr;
};
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new SkellHostFixtureProcessor;
}
