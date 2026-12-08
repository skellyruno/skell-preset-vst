#pragma once
#include <JuceHeader.h>
#include "Theme.h"
#include "GraveyardScene.h"
#include "SkellPerformer.h"
#include "SkellHologramResponse.h"
#include "SkellProjectionLight.h"
#include "StageClock.h"
#include "SkellStageBeam.h"
#include "../PluginProcessor.h"
#include <array>
#include <cmath>
#include <limits>

// A full skeletal vocalist on an angular, cinematic stage. Every contour is
// native JUCE geometry on the UI thread: no imported mockups, random spectrum,
// prerecorded animation or new audio-thread allocations.
class SkellIdleDeck final : public juce::Component {
public:
    explicit SkellIdleDeck(SkellPresetAudioProcessor& p):processor(p) {
        projectionMacros={{processor.state.getRawParameterValue("rackSound1"),processor.state.getRawParameterValue("rackSound2"),processor.state.getRawParameterValue("rackSound3"),processor.state.getRawParameterValue("rackSound4")}};
        bypassMode=processor.state.getRawParameterValue("mode");
        setInterceptsMouseClicks(true,true);
        addAndMakeVisible(micMatch);
        micMatch.setTitle("Match from the stage microphone");
        micMatch.setTooltip("Analyze your dry vocal and build a matching preset");
        micMatch.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        micMatch.setWantsKeyboardFocus(true);
        micMatch.onClick=[this]{if(onMicrophoneMatch)onMicrophoneMatch();};
    }
    std::function<void()> onMicrophoneMatch;
    void resized() override {updateMicMatchBounds();}
    unsigned cacheBuildsForTest()const noexcept{return imageBuilds+backdrop.cacheBuildsForTest();}
    bool testMicrophoneMatchTarget(){
        updateMicMatchBounds();
        const auto b=micMatch.getBounds();
        if(b.isEmpty()||!getLocalBounds().contains(b)||getComponentAt(b.getCentre())!=&micMatch||getComponentAt(2,2)==&micMatch)return false;
        if(micMatch.onClick)micMatch.onClick();
        return true;
    }
    // The waveform is a post-FX snapshot. Its last frame must not remain
    // marked LIVE after the host stops sending audio. Called only by the UI
    // timer; no locks, allocations or changes to audio processing.
    void setAudioFresh(bool fresh) {
        if(audioFresh==fresh)return;
        audioFresh=fresh;
        if(!fresh){inputMeter={};outputMeter={};activityLevel=0.f;vocalActivity=0.f;cachedSignal.fill(0.f);waveEnvelope.fill(0.f);stageBands.fill(0.f);projection.reset();lastAnalyzedScope=0;}
        if(isShowing())repaint();
    }
    struct MeterEnvelope {
        float level=0.f;
        float held=0.f;
        int holdFrames=0;
    };
    static void followPeak(MeterEnvelope& meter,float peak) noexcept {
        peak=std::isfinite(peak)?juce::jlimit(0.f,4.f,peak):0.f;
        // Immediate attack, 30 Hz UI-only release; the actual audio buffer
        // and every host automation parameter remain untouched.
        meter.level=peak>=meter.level?peak:
            meter.level*.80f+peak*.20f;
        if(peak>=meter.held && peak>0.f){
            meter.held=peak;
            meter.holdFrames=24; // ~800ms peak-hold at 30Hz
        }else if(meter.holdFrames>0){
            --meter.holdFrames;
        }else{
            meter.held=juce::jmax(meter.level,meter.held*.956f);
        }
    }
    void setMeasuredPeaks(float input,float output,bool localCapture=false) noexcept {
        followPeak(inputMeter,input);
        followPeak(outputMeter,output);
        processor.getLiveWaveform(cachedSignal);
        float maximum=0.f;
        double energy=0.;
        for(auto& sample:cachedSignal){
            sample=std::isfinite(sample)?juce::jlimit(-1.f,1.f,sample):0.f;
            maximum=juce::jmax(maximum,std::abs(sample));
            energy+=static_cast<double>(sample)*sample;
        }
        const float rms=static_cast<float>(std::sqrt(energy/static_cast<double>(cachedSignal.size())));
        // Build one bounded, measured visual envelope per telemetry snapshot.
        // Native bar rectangles avoid creating and stroking hundreds of paths.
        for(size_t n=0;n<waveEnvelope.size();++n){
            const float x=(float)n*(cachedSignal.size()-1)/(waveEnvelope.size()-1);
            const auto i=std::min(cachedSignal.size()-2,(size_t)x);
            const float f=x-(float)i;
            const float a=std::abs(cachedSignal[i]),b=std::abs(cachedSignal[i+1]);
            const float v=a+(b-a)*f;
            const float measured=.65f*v+.35f*std::sqrt(v);
            waveEnvelope[n]+=(measured-waveEnvelope[n])*(measured>waveEnvelope[n]?.85f:.62f);
        }
        const float target=juce::jlimit(0.f,1.f,.38f*maximum+1.75f*rms+.30f*outputMeter.level);
        // Smooth the measured animation on the UI timer, not during paint.
        // Fast attack and gentler release avoid flickering between frames.
        activityLevel=followActivity(activityLevel,target);
        vocalActivity=followActivity(vocalActivity,juce::jlimit(0.f,1.f,inputMeter.level*3.f));
        // Existing full-rate post-MIC/pre-rack mono capture is enabled by the
        // editor. Measure its actual RMS on the message thread; a post-FX
        // peak or a canned pulse is not a substitute for vocal energy.
        if(localCapture||isShowing()){
            std::array<float,skellpreset::visual::LiveSpectrumCapture::capacity> inputSamples{};
            processor.getLiveSpectrumInput(inputSamples);
            projection.update(inputSamples);
        }else projection.reset();
    }
    void pauseAnimation() noexcept {stageClock.pause();}
    void tickAnimation(double nowMs,bool localCapture=false) {
        if(!localCapture && !isShowing()){stageClock.pause();return;}
        crowdPhase=static_cast<float>(stageClock.tick(nowMs,hasAudibleOutput()?activityLevel:0.f));
        const bool bypassed=bypassMode && (int)bypassMode->load(std::memory_order_relaxed)==3;
        projectionVisibility+=( (bypassed?.16f:1.f)-projectionVisibility)*.28f;
        updateSpectrum();
        // Active projection stays at 30 Hz. A silent/settled standby can
        // redraw every other UI tick; elapsed-time animation is preserved.
        const bool settled=std::abs(projectionVisibility-(bypassed?.16f:1.f))<.015f;
        if(!localCapture && !hasAudibleOutput() && projection.level<.001f && settled && (++standbyFrame&1u))return;
        updateMicMatchBounds();
        repaint();
    }
    void updateSpectrum() {
        const auto count=processor.liveScopeSampleCount();
        if(audioFresh && count!=lastAnalyzedScope && (++spectrumTick%3u)==1u){
            lastAnalyzedScope=count;
            std::array<float,skellpreset::visual::LiveSpectrumCapture::capacity> samples{};
            processor.getLiveSpectrumOutput(samples);
            const auto values=stageAnalyzer.analyze(samples,processor.preparedAudioRate());
            for(size_t i=0;i<values.size();++i){
                const float db=20.f*std::log10(std::max(.00025119f,values[i]));
                const float v=juce::jlimit(0.f,1.f,(db+72.f)/72.f);
                stageBands[i]+=(v-stageBands[i])*(v>stageBands[i]?.78f:.33f);
            }
        }
    }
    const auto& spectrumBands() const noexcept {return stageBands;}
    void visibilityChanged() override {stageClock.pause();}
    static float followActivity(float previous,float next) noexcept {
        previous=std::isfinite(previous)?juce::jlimit(0.f,1.f,previous):0.f;
        next=std::isfinite(next)?juce::jlimit(0.f,1.f,next):0.f;
        return previous+(next-previous)*(next>previous?.68f:.22f);
    }
    static float lightingEnergy(bool fresh,float output,float input) noexcept {
        if(!fresh)return 0.f;
        output=std::isfinite(output)?juce::jlimit(0.f,1.f,output):0.f;
        input=std::isfinite(input)?juce::jlimit(0.f,1.f,input):0.f;
        return std::sqrt(juce::jmax(output,input*.72f));
    }
    bool hasFreshAudio() const noexcept {return audioFresh;}
    bool hasAudibleOutput() const noexcept {
        return audioFresh && activityLevel>.0005f;
    }
    static bool testMeterEnvelopeForTest() noexcept {
        MeterEnvelope m;
        followPeak(m,.8f);
        if(std::abs(m.level-.8f)>.0001f || m.held<.8f ||
           m.holdFrames!=24)return false;
        followPeak(m,0.f);
        if(!(m.level<.8f && m.level>.60f) ||
           m.held<.8f || m.holdFrames!=23)return false;
        for(int i=0;i<150;++i)followPeak(m,0.f);
        if(!(m.level<.001f && m.held<.005f && m.holdFrames==0))
            return false;
        MeterEnvelope silent;
        followPeak(silent,0.f);
        followPeak(silent,std::numeric_limits<float>::quiet_NaN());
        if(silent.level!=0.f || silent.held!=0.f || silent.holdFrames!=0)
            return false;
        MeterEnvelope clipped;
        followPeak(clipped,1.2f);
        followPeak(clipped,.2f);
        return clipped.level<1.2f && clipped.held>=1.f &&
            clipped.holdFrames==23;
    }
    bool isAudioFreshForTest() const noexcept {return audioFresh;}
    std::array<float,6> hologramMetricsForTest() const noexcept {
        float wave=0.f;
        for(float v:cachedSignal)wave=juce::jmax(wave,std::abs(v));
        return {{audioFresh?projection.rms:0.f,audioFresh?projection.level:0.f,
            audioFresh?projection.pulse(macroValue(2)):0.f,
            skellpreset::stage::HologramResponse::jitter(macroValue(4)),
            skellpreset::stage::HologramResponse::hazeScale(macroValue(3)),audioFresh?wave:0.f}};
    }
    static float emitterOpacity(float rmsLevel,float pulse) noexcept {
        return .18f+.61f*skellpreset::stage::HologramResponse::unit(rmsLevel)+
            .15f*skellpreset::stage::HologramResponse::unit(pulse);
    }

    static float meterFraction(float peak) noexcept {
        if(!std::isfinite(peak) || peak<=0.f)return 0.f;
        const float db=20.f*std::log10(juce::jmax(.001f,peak));
        return juce::jlimit(0.f,1.f,(db+60.f)/60.f);
    }
    static bool testTelemetryScaleForTest() noexcept {
        using Light=skellpreset::stage::ProjectionLight;
        return testMeterEnvelopeForTest() && skellpreset::stage::HologramResponse::test() && Light::testSharedMasks() &&
            Light::feather(0.f,0.f)==1.f && Light::feather(1.f,0.f)==0.f &&
            Light::feather(.25f,0.f)>Light::feather(.75f,0.f) &&
            Light::columnAlpha(0.f,0.f)==0.f && Light::columnAlpha(0.f,1.f)==0.f &&
            Light::columnAlpha(0.f,.5f)>Light::columnAlpha(.5f,.5f) &&
            emitterOpacity(0.f,0.f)<emitterOpacity(.5f,0.f) &&
            emitterOpacity(.5f,0.f)<emitterOpacity(.5f,.5f) &&
            lightingEnergy(false,1.f,1.f)==0.f &&
            lightingEnergy(true,0.f,0.f)==0.f &&
            lightingEnergy(true,.04f,0.f)>.19f &&
            lightingEnergy(true,0.f,.25f)>.4f &&
            lightingEnergy(true,1.f,1.f)==1.f &&
            lightingEnergy(true,std::numeric_limits<float>::quiet_NaN(),-1.f)==0.f &&
            followActivity(0.f,1.f)>.6f &&
            followActivity(1.f,0.f)>.7f &&
            followActivity(0.f,std::numeric_limits<float>::quiet_NaN())==0.f &&
            meterFraction(0.f)==0.f &&
            meterFraction(-1.f)==0.f &&
            meterFraction(std::numeric_limits<float>::quiet_NaN())==0.f &&
            std::abs(meterFraction(.01f)-1.f/3.f)<.002f &&
            std::abs(meterFraction(.1f)-2.f/3.f)<.002f &&
            meterFraction(1.f)==1.f && meterFraction(2.f)==1.f;
    }
    struct StageLayout {
        juce::Rectangle<float> scope;
        float scale=1.f,originX=0.f,originY=20.f;
        bool valid=false;
    };
    static StageLayout layoutFor(int width,int height) noexcept {
        const float w=(float)width,h=(float)height;
        StageLayout out;
        if(w<=160.f || h<=160.f)return out;
        const float margin=juce::jmax(17.f,juce::jmin(46.f,w*.075f));
        const float bottom=12.f;
        // Only reserve a lower safety margin; the audio-reactive stage owns the canvas.
        const float scopeHeight=1.f; // virtual lower safety margin, not a visible rail
        out.scope={margin,h-bottom-scopeHeight,
                   juce::jmax(1.f,w-2.f*margin),scopeHeight};
        // The stage above the trace is split into the performer's boards and a
        // deep crowd pit. Reserving the pit keeps the audience cinematic
        // instead of a thin strip pressed under the figure's feet.
        const float stageBottom=out.scope.getY()-6.f;
        const float headroom=h>=350.f?juce::jmin(16.f,h*.025f):0.f;
        const float stageTop=12.f+headroom;
        const float available=juce::jmax(0.f,stageBottom-stageTop);
        // Keep enough room for the smallest supported figure before the pit
        // takes its share, so tiny frames still produce a valid layout.
        const float pitMax=juce::jmax(0.f,available-372.f*.30f);
        const float pitHeight=juce::jmin(pitMax,juce::jlimit(28.f,162.f,stageBottom*(w>=580.f && h>=440.f?.16f:w>=580.f?.17f:.21f)));
        const float feet=stageBottom-pitHeight;
        out.scale=juce::jlimit(.30f,1.35f,juce::jmin(
            // Let the performer read as the headliner, using the space recovered
            // from the compact trace and preserving a safe edge at every size.
            (w-2.f*margin)/345.f,(feet-stageTop)/372.f));
        out.originX=w*.5f-151.f*out.scale;
        out.originY=feet-372.f*out.scale;
        out.valid=out.originX>0.f && out.originX+290.f*out.scale<=w &&
            out.originY>=10.f &&
            out.scope.getY()>out.originY+377.f*out.scale &&
            out.scope.getRight()<=w && out.scope.getBottom()<=h;
        return out;
    }
    static juce::Rectangle<float> sceneryBounds(const StageLayout& stage,float width) noexcept {
        return {10.f,10.f,width-20.f,stage.scope.getY()-6.f};
    }
    static float stageHorizon(const StageLayout& stage) noexcept {
        const float feet=stage.originY+372.f*stage.scale;
        return juce::jmax(106.f,feet-juce::jlimit(70.f,190.f,feet*.34f));
    }
    static bool testStageGeometryForTest() noexcept {
        constexpr int sizes[8][2]{{320,240},{580,390},{906,349},{906,535},
                                  {906,561},{1140,680},{2000,1000},{160,160}};
        for(const auto& dimensions:sizes) {
            const auto stage=layoutFor(dimensions[0],dimensions[1]);
            if(dimensions[0]==160) {
                if(stage.valid) return false; // unsupported tiny frame
                continue;
            }
            if(!stage.valid || !(stage.scale>=.30f) ||
               stage.scope.getX()<0.f || stage.scope.getY()<0.f ||
               stage.scope.getRight()>(float)dimensions[0] ||
               stage.scope.getBottom()>(float)dimensions[1] ||
               stage.originX<0.f || stage.originY<0.f)
                return false;
            const auto scenery=sceneryBounds(stage,(float)dimensions[0]);
            const auto moon=skellpreset::stage::Backdrop::moonBounds(scenery,stageHorizon(stage));
            if(!scenery.contains(moon) || moon.getY()<scenery.getY()+8.f ||
               std::abs(moon.getWidth()-moon.getHeight())>.001f)return false;
        }
        return !layoutFor(0,0).valid;
    }
    juce::Rectangle<int> moonBounds() const noexcept {
        const auto stage=layoutFor(getWidth(),getHeight());
        if(!stage.valid)return {};
        return skellpreset::stage::Backdrop::moonBounds(
            sceneryBounds(stage,(float)getWidth()),stageHorizon(stage)).toNearestInt();
    }
    // Only the existing rack macro values are read; no parameter writes,
    // attachments, serialized fields or new controls are involved.
    float macroValue(int number) const noexcept {
        const auto* v=projectionMacros[(size_t)juce::jlimit(0,3,number-1)];
        return v?skellpreset::stage::HologramResponse::bipolar(v->load(std::memory_order_relaxed)):0.f;
    }
    juce::Colour projectionColour() const noexcept {
        const float tone=macroValue(1);
        const auto base=juce::Colour(0xff46efae);
        return base.interpolatedWith(juce::Colour(tone>0.f?0xff7ef4df:0xff9de77b),.40f*std::abs(tone));
    }
    void drawHologramBackdrop(juce::Graphics& g,const StageLayout& stage,juce::Rectangle<float> bounds,
                              float horizon,float centreX,float space,float rmsLevel,float pulse,float low,float high) {
        juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(bounds.toNearestInt());
        g.excludeClipRegion(skellpreset::stage::Backdrop::moonBounds(bounds,horizon).expanded(3.f).getSmallestIntegerContainer());
        const float u=stage.scale,cy=stage.originY+145.f*u;
        const auto tint=projectionColour();
        // Small size buckets keep native alpha-mask blits cheap. Tint and
        // intensity still follow the real signal continuously.
        const int step=juce::jlimit(0,8,juce::roundToInt((space+1.f)*4.f));
        const float radius=130.f*u*(.68f+.08f*step);
        const float visible=projectionVisibility;
        projectionHaze[(size_t)step].draw(g,{centreX-radius,cy-radius*1.02f,2.f*radius,2.04f*radius},tint,(.055f+.20f*rmsLevel+.05f*pulse)*visible);
        const float feet=stage.originY+372.f*u;
        projectionColumn.draw(g,{centreX-106.f*u,stage.originY+19.f*u,230.f*u,feet-stage.originY-19.f*u},tint,(.05f+.31f*rmsLevel+.08f*pulse)*visible,skellpreset::stage::ProjectionLight::column);
        // Measured output waveform. Edge-faded rectangles are far cheaper
        // than a pair of stroked, rounded multi-subpath curves.
        if(audioFresh && visible>.01f){
            const float left=bounds.getX()+18.f,right=bounds.getRight()-18.f;
            const float amplitude=juce::jmin(39.f*u,bounds.getHeight()*.13f);
            const float dx=(right-left)/(waveEnvelope.size()-1);
            const float width=juce::jlimit(.65f,1.4f,dx*.36f);
            for(size_t n=0;n<waveEnvelope.size();++n){
                const float t=(float)n/(waveEnvelope.size()-1),x=left+t*(right-left);
                const float fade=juce::jmin(1.f,juce::jmin(t,1.f-t)*6.f);
                const float half=amplitude*waveEnvelope[n]*fade;
                if(half<.2f)continue;
                g.setColour(tint.withAlpha(.08f*fade*visible));
                g.fillRect(x-width,cy-half,2.f*width,2.f*half);
                g.setColour(tint.withAlpha((.10f+.17f*rmsLevel)*fade*visible));
                g.fillRect(x-width*.5f,cy-half,width,2.f*half);
            }
        }
        // Local particles with deterministic trajectories. High-band energy
        // controls visibility; low-band energy broadens the emitter spill.
        // Never spray across the moon or entire graveyard.
        const float groundRadius=(100.f+36.f*low)*u;
        const int groundStep=juce::jlimit(0,4,juce::roundToInt(low*4.f));
        const float snapped=(100.f+9.f*groundStep)*u;
        projectionGround[(size_t)groundStep].draw(g,{centreX+24.f*u-snapped,feet-22.f*u,2.f*snapped,42.f*u},tint,(.035f+.19f*rmsLevel+.08f*pulse)*visible);
        for(int i=0;i<24;++i){
            const float seed=(float)((i*73+19)%101)/101.f;
            const float rise=std::fmod(seed+crowdPhase*(.023f+.012f*(i%4)),1.f);
            const float angle=seed*6.2831853f+i*.47f;
            const float spread=(.35f+.55f*rise)*groundRadius;
            const float px=centreX+24.f*u+std::sin(angle+crowdPhase*.12f)*spread;
            const float py=feet-(24.f+rise*290.f)*u;
            const float a=(.022f+.16f*high+.055f*rmsLevel)*std::sin(rise*3.14159265f)*visible;
            const float r=juce::jmax(.6f,(.65f+seed*.65f)*u);
            g.setColour(tint.withAlpha(a));g.fillEllipse(px-r,py-r,2.f*r,2.f*r);
        }
    }
    void drawHologramEmitter(juce::Graphics& g,float centreX,float feetY,float u,float rmsLevel,float pulse) {
        const auto tint=projectionColour();
        const float power=emitterOpacity(rmsLevel,pulse)*projectionVisibility,cx=centreX+26.f*u,cy=feetY-7.0f*u;
        const auto top=juce::Rectangle<float>(cx-100.f*u,cy-9.f*u,200.f*u,18.f*u);
        // Fits the original boards, above the crowd boundary. The moon,
        // horizon, audience poses and deck geometry are unmodified.
        const auto halo=top.expanded(23.f*u,13.f*u);
        emitterHalo.draw(g,halo,tint,power*.40f);
        // Visible stacked dark-metal base, seated on the original deck.
        const auto foot=top.translated(0.f,5.4f*u).expanded(4.4f*u,2.f*u);
        g.setColour(juce::Colour(0xff080e0c).withAlpha(.92f));g.fillEllipse(foot);
        g.setColour(juce::Colour(0xff52675b).withAlpha(.59f));g.drawEllipse(foot,.8f*u);
        // Low-profile physical housing with a recessed emitter glass. The
        // sidewall and rim still read when silent, but light follows RMS.
        auto housing=top.translated(0.f,4.6f*u).expanded(3.5f*u,1.7f*u);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff51675e),cx,housing.getY(),juce::Colour(0xff060b09),cx,housing.getBottom(),false));g.fillEllipse(housing);
        g.setColour(juce::Colour(0xff647d70).withAlpha(.48f));g.drawEllipse(housing,juce::jmax(.55f,.75f*u));
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff19352b),cx,top.getY(),juce::Colour(0xff080e0c),cx,top.getBottom(),false));g.fillEllipse(top);
        const auto glass=top.reduced(7.f*u,3.f*u);
        g.setGradientFill(juce::ColourGradient(tint.withAlpha(power*.52f),cx,cy,tint.withAlpha(power*.06f),cx+glass.getWidth()*.5f,cy,true));g.fillEllipse(glass);
        g.setColour(tint.withAlpha(power*.20f));g.drawEllipse(top.expanded(1.6f*u),juce::jmax(1.f,3.7f*u));
        g.setColour(tint.withAlpha(.07f+power*.76f));g.drawEllipse(top,juce::jmax(.8f,1.2f*u));
        g.setColour(juce::Colour(0xffb2ffdc).withAlpha(.06f+power*.63f));g.drawEllipse(glass,juce::jmax(.6f,.85f*u));
        // Dark machined outer ring and six tiny inset emitters, not a
        // floating line. Each LED follows the real projection level.
        g.setColour(juce::Colour(0xff71827b).withAlpha(.55f));
        g.drawEllipse(top.reduced(2.5f*u,.9f*u),juce::jmax(.5f,.7f*u));
        g.setColour(tint.withAlpha(.07f+.21f*power));
        g.drawEllipse(glass.reduced(4.f*u,1.2f*u),juce::jmax(.55f,.85f*u));
        for(int i=0;i<6;++i){
            const float angle=.16f+(float)i*2.82f/5.f;
            const float x=cx+std::cos(angle)*91.f*u,y=cy+std::sin(angle)*7.f*u;
            g.setColour(tint.withAlpha(.09f+power*.59f));
            g.fillRoundedRectangle(x-2.f*u,y-.55f*u,4.f*u,1.1f*u,.5f*u);
        }
    }
    void paint(juce::Graphics& g) override {
        Theme::selectFor(processor.state);
        const float width=(float)getWidth();
        const auto stage=layoutFor(getWidth(),getHeight());
        if(!stage.valid)return;
        Theme::panelBox(g,getLocalBounds().toFloat(),9.f);
        Theme::workspaceFrame(g,getLocalBounds().toFloat());
        const bool live=hasAudibleOutput();
        const float activity=live?activityLevel:0.f;
        const float lightEnergy=lightingEnergy(audioFresh,activity,vocalActivity);
        const float projectionLevel=audioFresh?projection.level:0.f;
        const float projectionPulse=audioFresh?projection.pulse(macroValue(2)):0.f;
        const float projectionGrit=macroValue(4),projectionSpace=macroValue(3);
        const auto accent=Theme::green;
        const auto porcelain=Theme::white;
        auto bandEnergy=[&](int first,int last){float sum=0.f;for(int i=first;i<last;++i)sum+=stageBands[(size_t)i];return sum/(last-first);};
        const std::array<float,3> rigEnergy{{live?bandEnergy(0,12):0.f,live?bandEnergy(12,24):0.f,live?bandEnergy(24,36):0.f}};
        const float crowdEnergy=juce::jlimit(0.f,1.f,.52f*activity+.30f*rigEnergy[1]+.18f*rigEnergy[2]);

        // Minimal midnight performance stage. All lighting is drawn in the
        // native editor; reactive intensity is measured from actual audio.
        const auto stageBounds=sceneryBounds(stage,width);
        const float centreX=width*.5f;
        // Two separate ground lines. `feetY` is where the performer stands;
        // `horizon` is the cemetery skyline, lifted well above the feet so the
        // graves, fence and chapel get a real band of depth instead of being
        // crushed into a strip behind the crowd pit.
        const float feetY=stage.originY+372.f*stage.scale;
        const float horizon=stageHorizon(stage);
        const auto* mode=processor.state.getRawParameterValue("mode");
        const bool bypassed=mode && (int)mode->load()==3;
        backdrop.draw(g,stageBounds,horizon);
        backdrop.atmosphere(g,stageBounds,horizon,crowdPhase,lightEnergy);
        drawHologramBackdrop(g,stage,stageBounds,horizon,centreX,projectionSpace,projectionLevel,projectionPulse,rigEnergy[0],rigEnergy[2]);
        // Cached local key light; eliminate overlapping large radial fills
        // and the hard eclipse rings behind the holographic anatomy.
        {
            juce::Graphics::ScopedSaveState light(g);
            g.reduceClipRegion(stageBounds.toNearestInt());
            g.excludeClipRegion(skellpreset::stage::Backdrop::moonBounds(stageBounds,horizon).expanded(3.f).getSmallestIntegerContainer());
            const float u=stage.scale,lx=centreX-22.f*u,ly=feetY-238.f*u,r=176.f*u;
            projectionKey.draw(g,{lx-r,ly-r,2.f*r,2.f*r},Theme::blue,.035f+.14f*lightEnergy);
        }
        // Keep the cemetery skyline unobstructed. No suspended speaker
        // cabinets or rectangular LED towers. Ground-level spectral lanterns
        // follow measured bands; their glows fade away at silence.
        if(stageBounds.getWidth()>=480.f && stageBounds.getHeight()>235.f){
            juce::Graphics::ScopedSaveState lanterns(g);g.reduceClipRegion(stageBounds.toNearestInt());
            const float u=stage.scale;
            for(int side:{-1,1})for(int i=0;i<6;++i){
                const float lx=centreX+side*(105.f+i*34.f)*u,ly=horizon+7.f*u;
                const float v=live?stageBands[(size_t)(side<0?i*3:35-i*3)]:0.f;
                const auto tint=side<0?Theme::blue:accent;
                const float power=.035f+.35f*v*lightEnergy;
                const float radius=(14.f+24.f*v)*u;
                g.setGradientFill(juce::ColourGradient(tint.withAlpha(power),lx,ly-4.f*u,tint.withAlpha(0.f),lx+radius,ly-4.f*u,true));
                g.fillEllipse(lx-radius,ly-4.f*u-radius,radius*2.f,radius*2.f);
                g.setColour(juce::Colour(0xff101c1b));g.fillEllipse(lx-4.f*u,ly-1.f*u,8.f*u,3.f*u);
                g.setColour(tint.withAlpha(.14f+.76f*v*lightEnergy));g.fillEllipse(lx-1.9f*u,ly-5.f*u,3.8f*u,5.f*u);
            }
        }
        // Volumetric stage beams from the rig above the performer. These are
        // soft screen-blended wedges, not textured sprites, and breathe with
        // measured output so the rig feels alive without ever lying about audio.
        {
            juce::Graphics::ScopedSaveState beams(g);
            g.reduceClipRegion(stageBounds.toNearestInt());
            const float rigY=stageBounds.getY()+3.f;
            const float spread=.55f+.10f*activity;
            for(int beam=0;beam<3;++beam) {
                const float rigX=centreX+(beam-1)*92.f*stage.scale;
                const float targetX=centreX+(beam-1)*205.f*spread+std::sin(crowdPhase*.39f+beam*1.8f)*stage.scale*(8.f+32.f*activity);
                const float targetY=feetY+6.f;
                const auto tint=(beam==1?accent:Theme::blue);
                const float brightness=.035f+lightEnergy*(.22f+.13f*rigEnergy[(size_t)beam]);
                softBeam.draw(g,rigX,rigY,targetX,targetY,86.f*stage.scale,tint,brightness);
            }
        }
        // A broad raised deck with a faceted apron grounds the headliner.
        {
            juce::Graphics::ScopedSaveState boards(g);g.reduceClipRegion(stageBounds.toNearestInt());
            const float u=stage.scale,half=juce::jmin(stageBounds.getWidth()*.39f,350.f*u);
            const float back=feetY-39.f*u,front=feetY+5.f*u;
            const juce::Rectangle<float> geometry(centreX-half,back,2.f*half,front-back);
            const auto imageBounds=geometry.expanded(2.f*u,2.f*u).withBottom(front+10.f*u).getSmallestIntegerContainer();
            if(floorGeometry!=geometry||floorScale!=u){
                for(auto& plate:floorPlates)plate=juce::Image{};
                floorGeometry=geometry;floorScale=u;
            }
            auto& floorPlate=floorPlates[(size_t)Theme::cacheIndex(Theme::current)];
            if(!floorPlate.isValid()){
                ++imageBuilds;
                floorPlate=juce::Image(juce::Image::ARGB,imageBounds.getWidth(),imageBounds.getHeight(),true,juce::SoftwareImageType());
                juce::Graphics art(floorPlate);
                art.addTransform(juce::AffineTransform::translation(-(float)imageBounds.getX(),-(float)imageBounds.getY()));
                juce::Path deck;deck.startNewSubPath(centreX-half*.74f,back);deck.lineTo(centreX+half*.74f,back);
                deck.lineTo(centreX+half,front);deck.lineTo(centreX-half,front);deck.closeSubPath();
                art.setGradientFill(juce::ColourGradient(juce::Colour(0xff283339),centreX,back,juce::Colour(0xff0b1114),centreX,front,false));art.fillPath(deck);
                art.setColour(juce::Colour(0xff526361).withAlpha(.43f));art.strokePath(deck,juce::PathStrokeType(.85f*u));
                // Broken damp stone joints, visible only inside the raised deck.
                {juce::Graphics::ScopedSaveState texture(art);art.reduceClipRegion(deck);
                    for(int n=0;n<70;++n){const float fx=(float)((n*37+11)%101)/101.f,fy=(float)((n*53+7)%97)/97.f;
                        const float y=back+(front-back)*fy,x=centreX-half+2.f*half*fx;
                        art.setColour((n%4?juce::Colour(0xff77857f):juce::Colour(0xff060b0d)).withAlpha(.045f+.07f*fy));
                        art.drawLine(x,y,x+(3.f+(n%7)*1.7f)*u,y+((n%3)-1)*.6f*u,.65f*u);
                    }
                }
                // Thin stage apron and inset bolts make the floor a physical deck.
                art.setGradientFill(juce::ColourGradient(juce::Colour(0xff344047),centreX,front,juce::Colour(0xff080e12),centreX,front+9.f*u,false));
                art.fillRect(centreX-half,front,half*2.f,8.f*u);
                for(int i=0;i<9;++i){const float x=centreX-half+(i+.5f)*half*2.f/9.f;art.setColour(juce::Colour(0xff74847e).withAlpha(.47f));art.fillEllipse(x-1.1f*u,front+2.9f*u,2.2f*u,2.2f*u);}
                for(int k=-4;k<=4;++k){art.setColour(Theme::white.withAlpha(.025f));art.drawLine(centreX+k*half*.16f,back,centreX+k*half*.22f,front,.8f*u);}
            }
            g.setOpacity(1.f);
            g.drawImageAt(floorPlate,imageBounds.getX(),imageBounds.getY());
            for(int i=0;i<18;++i){
                const float x=centreX-half+(i+.5f)*2.f*half/18.f;
                const float v=live?stageBands[(size_t)(i*2)]:0.f;
                g.setColour(accent.withAlpha(.025f+.35f*v*lightEnergy));g.fillEllipse(x-1.7f*u,front-2.f*u,3.4f*u,1.8f*u);
            }
        }
        // Feather the low mist on both axes instead of drawing a strip
        // with a visible straight top or bottom edge.
        lowMist.draw(g,centreX,feetY-16.f*stage.scale,
            stageBounds.getWidth()*.52f,33.f*stage.scale,Theme::muted,.045f+.035f*activity);
        // Restrained floor reflections and soft contact shadow.
        // Static set dressing, with brightness driven by real audio.
        for(int i=0;i<5;++i){
            const float spread=(45.f+i*24.f)*stage.scale;
            const float y=feetY+(3.f+2.6f*i)*stage.scale;
            g.setColour(accent.withAlpha((.020f+.025f*activity)/(1.f+.30f*i)));
            g.drawLine(centreX-spread,y,centreX+spread,y,1.1f*stage.scale);
        }
        g.setColour(Theme::bg.withAlpha(.90f));
        g.fillEllipse(centreX-105.f*stage.scale,feetY-4.f*stage.scale,
                      210.f*stage.scale,10.f*stage.scale);
        // Side-wing floor lights provide separation from the graveyard and
        // make the venue read as a real stage. Drive only from existing bands.
        if(stageBounds.getHeight()>235.f){
            juce::Graphics::ScopedSaveState wings(g);g.reduceClipRegion(stageBounds.toNearestInt());
            for(int side:{-1,1}){
                const float x=centreX+side*stageBounds.getWidth()*.31f,y=feetY-8.f*stage.scale;
                const float r=15.f*stage.scale;const auto tint=side<0?Theme::blue:accent;
                const float power=.025f+lightEnergy*(.12f+.22f*rigEnergy[(size_t)(side<0?0:2)]);
                // Ground fixtures use the same feathered lighting as the
                // overhead shafts, not a hard triangular slab over the graves.
                softBeam.draw(g,x,y,x+(float)side*9.f*stage.scale,y-118.f*stage.scale,49.f*stage.scale,tint,power);
                g.setColour(juce::Colour(0xff182124));g.fillRoundedRectangle(x-r,y-4.f*stage.scale,r*2.f,7.f*stage.scale,2.f*stage.scale);
                g.setColour(tint.withAlpha(.20f+power));g.drawLine(x-r*.6f,y-2.f*stage.scale,x+r*.6f,y-2.f*stage.scale,1.2f);
            }
        }
        // Soft spotlight pool on the boards beneath the performer. It is the
        // brightest floor element and gives the figure real stage presence.
        {
            const int poolStep=juce::jlimit(0,8,juce::roundToInt(activity*8.f));
            const float poolW=195.f*stage.scale,poolH=(.28f+.10f*poolStep/8.f)*poolW;
            floorMist[(size_t)poolStep].draw(g,centreX,feetY+poolH*.16f,
                poolW,poolH*.68f,Theme::blue.interpolatedWith(accent,.3f),.055f+.25f*lightEnergy);
            // Mirrored figure glint, kept subtle and tied to measured peak.
            g.setGradientFill(juce::ColourGradient(
                Theme::white.withAlpha(.035f+.17f*lightEnergy),centreX,feetY,
                Theme::bg.withAlpha(0.f),centreX,feetY+26.f*stage.scale,false));
            g.fillEllipse(centreX-26.f*stage.scale,feetY-2.f*stage.scale,
                          52.f*stage.scale,30.f*stage.scale);
        }

        // Main character: a full-body skeletal vocalist built in its own
        // procedural module. Model space is 345x372 with the floor at y=368,
        // exactly the box layoutFor() reserves, so the figure stays grounded
        // from 320x240 up to 2000x1000 without per-size tuning.
        {
            juce::Graphics::ScopedSaveState performerLayer(g);
            g.reduceClipRegion(stageBounds.toNearestInt());
            drawHologramEmitter(g,centreX,feetY,stage.scale,projectionLevel,projectionPulse);
            performer.draw(g,stage.originX,stage.originY,stage.scale,
                           activity,crowdPhase,vocalActivity,projectionLevel,projectionPulse,projectionGrit,projectionVisibility);
        }

        // A deep, cheering skeleton pit between the camera and the boards: we
        // look over their shoulders at the performer. Every figure is a very
        // dark silhouette rimmed by stage spill, so the pit reads as a mass of
        // bone and raised arms instead of a tiled pattern. Motion follows the
        // measured output; a slow ambient sway keeps the crowd alive between
        // phrases and never claims audio that is not there.
        {
            juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(stageBounds.toNearestInt());
            // Lit boards under the feet before the pit begins.
            const float pitTop=feetY+juce::jmax(4.f,8.f*stage.scale);
            const float pitBottom=stageBounds.getBottom();
            const float depth=juce::jmax(0.f,pitBottom-pitTop);
            if(depth>10.f){
                // The stage floor is what the crowd is silhouetted against:
                // a lit, slightly green-grey ramp that keeps the near rows
                // readable without any figure being bright itself.
                g.setGradientFill(juce::ColourGradient(
                    juce::Colour(0xff222c29).withAlpha(.82f),centreX,pitTop,
                    juce::Colour(0xff070b0e),centreX,pitBottom,false));
                g.fillRect(stageBounds.getX(),pitTop,stageBounds.getWidth(),depth);
                // Warm key spill from the performer's pool plus a cold balcony
                // glow at the edges, both audio-tinted.
                g.setGradientFill(juce::ColourGradient(
                    Theme::green.withAlpha(.07f+.06f*activity),centreX,pitTop,
                    Theme::bg.withAlpha(0.f),centreX,pitTop+depth*.55f,true));
                g.fillRect(stageBounds.getX(),pitTop,stageBounds.getWidth(),depth*.6f);
                ensureCrowd();
                if(std::abs(crowdCacheDepth-depth)>.05f){
                    for(auto& palette:crowdPalettes)for(auto& sprite:palette)sprite=juce::Image{};
                    crowdCacheDepth=depth;
                }
                auto& crowdSprites=crowdPalettes[(size_t)Theme::cacheIndex(Theme::current)];
                const float idleSway=.23f+.77f*activity;
                for(int row=0;row<crowdLayers;++row) {
                    const float t=crowdLayers>1?(float)row/(float)(crowdLayers-1):0.f;
                    // Far rows are small and high, near rows large and cropped
                    // by the bottom of the stage. The pit starts narrow so the
                    // cemetery keeps its own band of picture above the crowd.
                    const float heightPix=depth*(.48f+1.05f*t*t);
                    if(heightPix<6.f)continue;
                    // Near figures are only slightly lighter than far ones, so
                    // depth comes from size and overlap rather than brightness.
                    const auto bodyColour=juce::Colour(0xff04070a).withAlpha(.78f+.16f*t);
                    const auto rowRim=porcelain.interpolatedWith(Theme::blue,.29f).withAlpha(.18f+.48f*t);
                    const auto edgeGlow=accent.withAlpha(.025f+.07f*activity);
                    for(int i=0;i<crowdCount;++i) {
                        const auto& figure=crowd[(size_t)i];
                        if(figure.layer!=row)continue;
                        // Individual timing, irregular emphasis and smaller idle gestures.
                        const float motion=crowdPhase*figure.rate+figure.phase;
                        const float wave=(.50f*std::sin(motion*.62f)+.32f*std::sin(motion*1.17f+figure.phase)
                            +.18f*std::sin(motion*1.91f))*idleSway;
                        const float bob=std::sin(motion*.93f+figure.phase*1.7f)*idleSway;
                        const float hgt=heightPix*figure.sizeJitter;
                        const float unit=hgt/figure.height;
                        const float x=stageBounds.getX()+stageBounds.getWidth()*figure.x
                            +wave*(3.2f+2.4f*crowdEnergy)*unit;
                        // Vertical jitter inside the row prevents ruled lines.
                        const float headY=pitTop+depth*(.09f+.56f*t)+figure.yJitter*depth*.19f
                            -std::abs(bob)*(2.2f+2.4f*crowdEnergy)*unit;
                        // Feet stay at the ground depth while the knees absorb the body bob.
                        const float base=pitTop+depth*(.09f+.56f*t)+figure.yJitter*depth*.19f+hgt;
                        const float ry=hgt*figure.headRatio;
                        const float rx=ry*(.67f+.19f*figure.turn);
                        const auto rimColour=rowRim.interpolatedWith(Theme::green.withAlpha(rowRim.getFloatAlpha()),.06f+.10f*figure.turn).withMultipliedAlpha(.72f+.38f*figure.turn);
                        const float armW=juce::jmax(1.1f,hgt*.045f);
                        const float shoulderY=headY+ry*1.35f;
                        const float shoulderW=rx*(1.75f+.35f*figure.turn);
                        // Prewarm the static anatomy for every figure at the current
                        // geometry/theme. A swaying figure just beyond the edge can
                        // enter the viewport several seconds later; allocating its
                        // sprite then caused a measurable steady-animation spike.
                        const bool offscreen=x+ry*6.f<stageBounds.getX() || x-ry*6.f>stageBounds.getRight() || headY-ry*5.f>pitBottom;
                        if(offscreen && crowdSprites[(size_t)i].isValid())continue;
                        // Distant silhouettes do not need sub-pixel anatomy,
                        // multiple stroked paths or a rotated graphics context.
                        // Near rows retain the full articulated skeleton art.
                        if(ry<2.6f) {
                            auto& sprite=crowdSprites[(size_t)i];
                            const int sw=juce::jmax(8,(int)std::ceil(ry*10.f+8.f));
                            const int sh=juce::jmax(8,(int)std::ceil(hgt+ry*5.f+8.f));
                            if(!sprite.isValid()){
                                ++imageBuilds;
                                sprite=juce::Image(juce::Image::ARGB,sw,sh,true,juce::SoftwareImageType());
                                juce::Graphics art(sprite);
                                const float localX=sw*.5f,localHeadY=ry*3.f+3.f,localBase=localHeadY+hgt;
                                const float localShoulderY=localHeadY+ry*1.35f;
                                
                            art.setColour(bodyColour);
                            art.fillEllipse(localX-rx,localHeadY-ry,2.f*rx,2.f*ry);
                            // Even distant figures have tapered shoulders,
                            // a cervical stem and separate angled arms.
                            juce::Path distant;
                            distant.startNewSubPath(localX-rx*.45f,localHeadY+ry*.6f);
                            distant.quadraticTo(localX-shoulderW,localShoulderY,localX-rx*.30f,localShoulderY+ry*2.8f);
                            distant.lineTo(localX+rx*.30f,localShoulderY+ry*2.8f);
                            distant.quadraticTo(localX+shoulderW,localShoulderY,localX+rx*.45f,localHeadY+ry*.6f);
                            distant.closeSubPath();art.fillPath(distant);
                            art.setColour(rimColour.withMultipliedAlpha(.82f));
                            art.drawLine(localX,localHeadY+ry,localX,localShoulderY+ry*3.7f,.65f);
                            for(int rib=0;rib<3;++rib){const float y=localShoulderY+ry*(.6f+rib*.6f);art.drawLine(localX-rx*(1.25f-rib*.22f),y,localX+rx*(1.25f-rib*.22f),y,.55f);}
                            art.setColour(bodyColour);art.fillEllipse(localX-rx*.8f,localShoulderY+ry*3.f,rx*1.6f,ry*.7f);
                            art.drawLine(localX-rx*.4f,localShoulderY+ry*3.5f,localX-rx*.7f,localBase,1.f);
                            art.drawLine(localX+rx*.4f,localShoulderY+ry*3.5f,localX+rx*.7f,localBase,1.f);
                            for(int side:{-1,1}){
                                const float sign=(float)side;
                                const bool up=figure.pose==0 || (figure.pose==1 && ((side>0)==figure.phoneSide));
                                const float elbowX=localX+sign*shoulderW*1.2f,elbowY=localShoulderY+ry*.4f;
                                art.drawLine(localX+sign*rx*.65f,localShoulderY,elbowX,elbowY,.8f);
                                art.drawLine(elbowX,elbowY,elbowX+sign*rx*.6f,elbowY+(up?-ry*2.6f:ry*1.7f),.7f);
                            }
                            }
                            g.setOpacity(1.f);g.drawImageAt(sprite,juce::roundToInt(x-sw*.5f),juce::roundToInt(headY-ry*3.f-3.f));
                            continue;
                        }
                        // Raised arms behind the skull. Any visible phone must
                        // be physically attached to the corresponding hand.
                        float phoneX=0.f,phoneY=0.f;bool phoneHeld=false;
                        for(int side:{-1,1}) {
                            const float sign=(float)side;
                            const float sx=x+sign*rx*.80f;
                            const float wristMotion=std::sin(motion*(1.08f+.11f*sign)+sign*1.31f)*idleSway;
                            const float elbowMotion=std::sin(motion*.72f+sign*1.6f)*idleSway;
                            float ex,ey,hx,hy;
                            if(figure.pose==0) {
                                ex=x+sign*rx*1.8f;ey=headY+ry*.35f;
                                hx=x+sign*(rx*2.1f+wave*rx*.5f);hy=headY-hgt*.24f;
                            } else if(figure.pose==1) {
                                const bool up=(side>0)==figure.phoneSide;
                                ex=x+sign*rx*(up?1.5f:2.0f);ey=headY+ry*(up?.20f:1.20f);
                                hx=ex+sign*rx*.35f;hy=ey+(up?-hgt*.26f:hgt*.09f);
                            } else if(figure.pose==2) {
                                ex=x+sign*rx*1.5f;ey=shoulderY+ry*.55f;
                                hx=x+sign*rx*(.55f+std::abs(wave)*.55f);hy=ey-ry*.32f;
                            } else if(figure.pose==3) {
                                ex=x+sign*rx*1.6f;ey=headY+ry*.45f;
                                hx=ex+sign*rx*.20f;hy=ey-hgt*.18f;
                            } else {
                                ex=x+sign*rx*1.35f;ey=shoulderY+ry*1.8f;
                                hx=ex-sign*rx*.20f;hy=ey+ry*1.75f;
                            }
                            ex+=sign*rx*.24f*elbowMotion;
                            ey+=ry*.32f*elbowMotion;
                            hx+=rx*.44f*wristMotion;hy+=ry*.52f*wristMotion;
                            // Maintain stable upper/forearm lengths rather than stretching the bones.
                            const float upper=ry*2.05f,lower=ry*2.15f;
                            auto extend=[](float ax,float ay,float& bx,float& by,float len){
                                const float dx=bx-ax,dy=by-ay,d=std::sqrt(dx*dx+dy*dy);
                                if(d>.001f){bx=ax+dx*len/d;by=ay+dy*len/d;}
                            };
                            extend(sx,shoulderY,ex,ey,upper);extend(ex,ey,hx,hy,lower);
                            // Conservative bounds include stroke, fingers and
                            // phone halo. Skip only fully clipped gestures.
                            const float margin=juce::jmax(8.f,ry*4.f);
                            if(std::min({shoulderY,ey,hy})-margin>pitBottom ||
                               std::max({sx,ex,hx})+margin<stageBounds.getX() ||
                               std::min({sx,ex,hx})-margin>stageBounds.getRight())continue;
                            g.setColour(bodyColour);
                            g.drawLine(sx,shoulderY,ex,ey,armW+2.2f);
                            g.drawLine(ex,ey,hx,hy,armW+2.2f);
                            g.setColour(rimColour.withMultipliedAlpha(.62f));
                            g.drawLine(sx,shoulderY,ex,ey,armW*.54f);
                            g.drawLine(ex,ey,hx,hy,armW*.58f);
                            g.setColour(rimColour.withMultipliedAlpha(.48f));
                            g.drawLine(ex+sign*armW*.38f,ey,hx+sign*armW*.25f,hy,juce::jmax(.45f,armW*.19f));
                            g.fillEllipse(ex-armW*.42f,ey-armW*.42f,armW*.84f,armW*.84f);
                            if(figure.phone>0.f && ((side>0)==figure.phoneSide) && hy<headY+ry){phoneX=hx;phoneY=hy;phoneHeld=true;}
                            g.fillEllipse(hx-armW*.6f,hy-armW*.7f,armW*1.2f,armW*1.4f);
                            // Fingers follow the forearm direction rather than all pointing skyward.
                            const float dx=(hx-ex)/lower,dy=(hy-ey)/lower;
                            if(ry>4.f && hy-armW*3.f<pitBottom)for(int finger=0;finger<4;++finger){
                                const float f=(finger-1.5f)*armW*.36f;
                                g.drawLine(hx-dy*f,hy+dx*f,hx+dx*armW*1.45f-dy*f*1.5f,
                                    hy+dy*armW*1.45f+dx*f*1.5f,juce::jmax(.45f,armW*.19f));
                            }
                        }
                        const float pelvisY=shoulderY+ry*3.7f;
                        // The near rows extend below the stage clip. Do not
                        // tessellate invisible legs; preserve all visible poses.
                        if(pelvisY+ry*.5f-juce::jmax(1.f,rx*.42f)<pitBottom)for(int side:{-1,1}){
                            const float sign=(float)side,hip=x+sign*rx*.45f;
                            const float kneeX=hip+sign*rx*(.33f+.14f*wave),kneeY=pelvisY+(base-pelvisY)*.55f;
                            const float footX=x+sign*rx*(.85f+.21f*figure.turn);
                            g.setColour(bodyColour);g.drawLine(hip,pelvisY+ry*.5f,kneeX,kneeY,juce::jmax(1.f,rx*.42f));g.drawLine(kneeX,kneeY,footX,base,juce::jmax(1.f,rx*.30f));
                            g.setColour(rimColour.withMultipliedAlpha(.38f));g.drawLine(hip,pelvisY+ry*.5f,kneeX,kneeY,juce::jmax(.5f,rx*.15f));g.drawLine(kneeX,kneeY,footX,base,juce::jmax(.5f,rx*.12f));
                        }
                        // The fixed rear anatomy is individually rasterized at logical resolution.
                        // Limbs, phone positions, head/torso movement and stage lights stay live.
                        auto& sprite=crowdSprites[(size_t)i];
                        const int sw=juce::jmax(12,(int)std::ceil(ry*6.f+8.f));
                        const int sh=juce::jmax(12,(int)std::ceil(ry*8.f+8.f));
                        if(!sprite.isValid()){
                            ++imageBuilds;
                            sprite=juce::Image(juce::Image::ARGB,sw,sh,true,juce::SoftwareImageType());
                            juce::Graphics art(sprite);
                            const float localX=sw*.5f,localHeadY=ry*1.5f+3.f,localShoulderY=localHeadY+ry*1.35f;
                        // Back, shoulders and neck as one silhouette; only the
                        // shoulder line catches light, which is what sells a
                        // crowd seen from behind.
                        juce::Path body;
                        body.startNewSubPath(localX-rx*.54f,localShoulderY+ry*3.6f);
                        body.lineTo(localX-shoulderW*.96f,localShoulderY+ry*.30f);
                        body.quadraticTo(localX-shoulderW*.58f,localShoulderY-ry*.42f,localX-rx*.62f,localShoulderY);
                        body.lineTo(localX-rx*.66f,localHeadY+ry*.60f);
                        body.lineTo(localX+rx*.66f,localHeadY+ry*.60f);
                        body.lineTo(localX+rx*.62f,localShoulderY);
                        body.quadraticTo(localX+shoulderW*.58f,localShoulderY-ry*.42f,localX+shoulderW*.96f,localShoulderY+ry*.30f);
                        body.lineTo(localX+rx*.54f,localShoulderY+ry*3.6f);
                        body.closeSubPath();
                        art.setGradientFill(juce::ColourGradient(bodyColour.interpolatedWith(rimColour,.10f),localX-rx*1.6f,localHeadY+ry,bodyColour,localX+rx*1.8f,localHeadY+ry*4.f,false));
                        art.fillPath(body);
                        const float localPelvisY=localShoulderY+ry*3.7f;
                        art.fillEllipse(localX-rx*.85f,localPelvisY,rx*1.7f,ry*.85f);
                        // Near bodies show the rear skeleton rather than
                        // featureless black coats. No detail on subpixel heads.
                        if(ry>2.6f) {
                            const float spineY=localShoulderY+ry*.25f;
                            for(int rib=0;rib<4;++rib){
                                const float y=spineY+ry*(.55f+rib*.49f),w=shoulderW*(.86f-.10f*rib);
                                juce::Path bones;
                                // Two rear rib arcs with a gap at the spine and varied depth.
                                for(int side:{-1,1}){const float d=(float)side;
                                    bones.startNewSubPath(localX+d*rx*.18f,y);bones.cubicTo(localX+d*w*.5f,y-ry*.20f,localX+d*w,y+ry*.18f,localX+d*w*.89f,y+ry*.53f);}
                                
                                art.setColour(rimColour.withMultipliedAlpha(.55f));art.strokePath(bones,juce::PathStrokeType(juce::jmax(.55f,ry*.10f)));
                            }
                            for(int v=0;v<4;++v) {
                                const float vy=spineY+v*ry*.48f;
                                art.setColour(rimColour.withMultipliedAlpha(.62f-.08f*v));
                                art.fillRoundedRectangle(localX-rx*.20f,vy,rx*.40f,ry*.29f,ry*.10f);
                            }
                            for(int side:{-1,1}) {
                                const float sign=(float)side;
                                juce::Path blade;
                                blade.startNewSubPath(localX+sign*rx*.48f,spineY+ry*.12f);
                                blade.quadraticTo(localX+sign*shoulderW*.90f,spineY+ry*.15f,
                                                  localX+sign*rx*.87f,spineY+ry*1.36f);
                                blade.quadraticTo(localX+sign*rx*.40f,spineY+ry*.96f,
                                                  localX+sign*rx*.48f,spineY+ry*.12f);
                                blade.closeSubPath();
                                art.setColour(rimColour.withMultipliedAlpha(.32f));
                                art.fillPath(blade);
                            }
                        }
                        // Rim: shoulder crest then the skull dome.
                        art.setColour(rimColour);
                        juce::Path shoulders;
                        shoulders.startNewSubPath(localX-shoulderW*.94f,localShoulderY+ry*.34f);
                        shoulders.quadraticTo(localX-shoulderW*.56f,localShoulderY-ry*.44f,localX-rx*.60f,localShoulderY);
                        art.strokePath(shoulders,juce::PathStrokeType(juce::jmax(.7f,hgt*.014f)));
                        juce::Path shouldersR;
                        shouldersR.startNewSubPath(localX+rx*.60f,localShoulderY);
                        shouldersR.quadraticTo(localX+shoulderW*.56f,localShoulderY-ry*.44f,localX+shoulderW*.94f,localShoulderY+ry*.34f);
                        art.strokePath(shouldersR,juce::PathStrokeType(juce::jmax(.7f,hgt*.014f)));
                        // Near skulls use shaped craniums; distant ones remain cheap silhouettes.
                        juce::Path backSkull;
                        backSkull.startNewSubPath(localX,localHeadY-ry);
                        const float asym=(figure.turn-.5f)*rx*.30f;
                        backSkull.cubicTo(localX-rx*1.13f+asym,localHeadY-ry*1.08f,localX-rx*1.16f,localHeadY+ry*.12f,localX-rx*.70f,localHeadY+ry*.61f);
                        backSkull.quadraticTo(localX+asym,localHeadY+ry*.98f,localX+rx*.62f,localHeadY+ry*.66f);
                        backSkull.cubicTo(localX+rx*1.18f,localHeadY+ry*.15f,localX+rx*1.12f+asym,localHeadY-ry*.94f,localX,localHeadY-ry);
                        backSkull.closeSubPath();
                        art.setGradientFill(juce::ColourGradient(rimColour.withMultipliedAlpha(.62f),localX-rx,localHeadY-ry,bodyColour,localX+rx,localHeadY+ry,false));
                        art.fillPath(backSkull);
                        // Asymmetric occipital planes and mastoid ridge give each head volume.
                        {juce::Graphics::ScopedSaveState shade(art);art.reduceClipRegion(backSkull);
                         art.setGradientFill(juce::ColourGradient(rimColour.withMultipliedAlpha(.32f),localX-rx*.45f,localHeadY-ry*.65f,bodyColour.withAlpha(0.f),localX+rx*.7f,localHeadY+ry*.55f,true));
                         art.fillEllipse(localX-rx,localHeadY-ry,2.f*rx,2.f*ry);}

                        if(ry>4.f){
                            juce::Graphics::ScopedSaveState skullClip(art);art.reduceClipRegion(backSkull);
                            const float sutureX=localX+(figure.turn-.5f)*rx*.60f;
                            juce::Path seam;seam.startNewSubPath(sutureX,localHeadY-ry);seam.lineTo(sutureX-rx*.12f,localHeadY-ry*.56f);seam.lineTo(sutureX+rx*.08f,localHeadY-ry*.28f);seam.lineTo(sutureX,localHeadY+ry*.08f);
                            art.setColour(bodyColour.withMultipliedAlpha(.58f));art.strokePath(seam,juce::PathStrokeType(.65f));
                            art.setColour(rimColour.withMultipliedAlpha(.21f));art.fillEllipse(localX-rx*.72f,localHeadY-ry*.65f,rx*.68f,ry*.48f);
                            for(int pore=0;pore<6;++pore){const float px=localX+rx*((float)((pore*31+i*11)%19)/10.f-.9f),py=localHeadY+ry*((float)((pore*17+i*7)%17)/10.f-.8f);art.setColour(bodyColour.withMultipliedAlpha(.27f));art.fillEllipse(px,py,.65f,.5f);}
                        }
                        juce::Path crescent;
                        crescent.addCentredArc(localX,localHeadY,rx,ry,0.f,
                            juce::MathConstants<float>::pi*1.06f,
                            juce::MathConstants<float>::pi*1.94f,true);
                        art.setColour(rimColour);
                        art.strokePath(crescent,juce::PathStrokeType(juce::jmax(.7f,hgt*.016f)));
                        // Rear-facing skull: occipital shadow and cervical joint, not a face.
                        if(ry>2.6f) {
                            art.setColour(juce::Colour(0xff0b1012));
                            art.fillEllipse(localX-rx*.45f,localHeadY+ry*.38f,rx*.90f,ry*.37f);
                            art.setColour(rimColour.withMultipliedAlpha(.58f));
                            art.drawLine(localX,localHeadY+ry*.64f,localX,localShoulderY+ry*.35f,juce::jmax(.65f,rx*.21f));
                            if(ry>4.5f) {
                                art.setColour(rimColour.withMultipliedAlpha(.55f));
                                art.drawLine(localX-rx*.92f,localHeadY-ry*.10f,localX-rx*.92f,localHeadY+ry*.55f,
                                           juce::jmax(.6f,hgt*.016f));
                            }
                        }
                        }
                        g.setOpacity(1.f);g.drawImageAt(sprite,juce::roundToInt(x-sw*.5f),juce::roundToInt(headY-ry*1.5f-3.f));
                        // Concert phone lights: the brightest thing in the pit.
                        if(phoneHeld) {
                            const float glow=juce::jlimit(.18f,1.f,.28f+.72f*activity);
                            const float pw=juce::jmax(1.8f,rx*.48f),ph=pw*1.75f;
                            const auto phone=juce::Rectangle<float>(phoneX-pw*.5f,phoneY-ph*.85f,pw,ph);
                            g.setGradientFill(juce::ColourGradient(Theme::blue.withAlpha(.18f*glow),phone.getCentre(),Theme::blue.withAlpha(0.f),phone.getCentre().translated(ph*1.4f,0.f),true));
                            g.fillEllipse(phone.expanded(ph));
                            g.setColour(bodyColour);g.fillRoundedRectangle(phone,.5f);
                            g.setColour(Theme::blue.withAlpha(.55f+.30f*glow));g.fillRoundedRectangle(phone.reduced(.3f),.35f);
                        }
                        if(row>=crowdLayers-2) {
                            g.setColour(edgeGlow);
                            g.drawLine(x-shoulderW*.9f,shoulderY+ry*.4f,
                                       x-shoulderW*.72f,base+hgt*.3f,
                                       juce::jmax(.6f,hgt*.014f));
                        }
                    }
                }
                // Cold haze rolling off the pit and a warm lip line.
                g.setGradientFill(juce::ColourGradient(
                    Theme::blue.withAlpha(.05f+.04f*activity),centreX,pitBottom,
                    Theme::bg.withAlpha(0.f),centreX,pitTop+depth*.30f,false));
                g.fillRect(stageBounds.getX(),pitTop+depth*.30f,
                           stageBounds.getWidth(),pitBottom-pitTop-depth*.30f);
                // A diffuse stage edge replaces the artificial hard green seam.
                g.setGradientFill(juce::ColourGradient(accent.withAlpha(.025f+.055f*lightEnergy),centreX,pitTop,
                    accent.withAlpha(0.f),centreX,pitTop+12.f,false));
                g.fillRect(stageBounds.getX(),pitTop,stageBounds.getWidth(),12.f);
            }
        }
        // The cemetery itself is the live display. Earlier vertical spectrum
        // meters and the continuous waveform rail obscured the graves and
        // divided the audience from the stage. Ground-level lanterns above
        // already represent measured spectrum bands; here the stage edge
        // reflects measured amplitude as isolated pools of light.
        if(live){
            juce::Graphics::ScopedSaveState reflections(g);
            g.reduceClipRegion(stageBounds.toNearestInt());
            const float u=stage.scale;
            for(int i=0;i<12;++i){
                const float x=centreX+(i-5.5f)*stageBounds.getWidth()*.057f;
                const float y=feetY+3.f*u;
                const float value=juce::jlimit(0.f,1.f,stageBands[(size_t)(i*3)]);
                const float power=.12f*lightEnergy*value;
                if(power<.004f)continue;
                const float r=(12.f+14.f*value)*u;
                g.setGradientFill(juce::ColourGradient(accent.withAlpha(power),x,y,accent.withAlpha(0.f),x+r,y,true));
                g.fillEllipse(x-r,y-3.f*u,2.f*r,7.f*u);
            }
        }
        const auto status=juce::Rectangle<float>(stageBounds.getX()+15.f,
            stageBounds.getY()+13.f,118.f,24.f);
        g.setColour(Theme::bg.withAlpha(.84f));
        g.fillRoundedRectangle(status,6.f);
        const auto lamp=bypassed?Theme::amber:live?accent:Theme::muted;
        if(live && !bypassed){
            g.setColour(lamp.withAlpha(.13f+.18f*activity));
            g.fillEllipse(status.getX()+6.f,status.getCentreY()-7.f,14.f,14.f);
        }
        g.setColour(lamp);
        g.fillEllipse(status.getX()+10.f,status.getCentreY()-3.f,6.f,6.f);
        Theme::text(g,bypassed?"BYPASS":live?"LIVE SET":"STANDBY",
            {juce::roundToInt(status.getX()+23.f),juce::roundToInt(status.getY()),
             92,24},10.7f,lamp,true);

    }
private:
    // Transparent, keyboard-accessible hit target. The mic artwork remains
    // the actual performer; hover/focus adds only a subtle local halo.
    class MicMatchTarget final:public juce::Button {
    public:
        MicMatchTarget():juce::Button("Stage microphone — Match"){}
        void paintButton(juce::Graphics& g,bool over,bool down)override{
            if(!over&&!down&&!hasKeyboardFocus(true))return;
            const auto r=getLocalBounds().toFloat().reduced(1.f);
            g.setColour(Theme::green.withAlpha(down?.20f:.09f));g.fillRoundedRectangle(r,6.f);
            g.setColour(Theme::green.withAlpha(.75f));g.drawRoundedRectangle(r,6.f,1.f);
        }
    } micMatch;
    void updateMicMatchBounds(){
        const auto stage=layoutFor(getWidth(),getHeight());
        micMatch.setVisible(stage.valid);
        if(stage.valid)micMatch.setBounds(skellpreset::stage::Performer::microphoneHitBounds(stage.originX,stage.originY,stage.scale,hasAudibleOutput()?activityLevel:0.f,crowdPhase).getIntersection(getLocalBounds()));
    }
    // Native-size fog plates avoid repainting two highly flattened gradients
    // each frame. The floor pool uses nine bounded height steps; opacity stays live.
    struct MistPlate {
        juce::Image plate;juce::Colour tint;
        void draw(juce::Graphics& g,float cx,float cy,float rx,float ry,juce::Colour colour,float opacity){
            if(rx<=0.f||ry<=0.f||opacity<=0.f)return;
            const int w=juce::jmax(1,juce::roundToInt(2.f*rx)),h=juce::jmax(1,juce::roundToInt(2.f*ry));
            if(plate.getWidth()!=w||plate.getHeight()!=h||tint!=colour){
                tint=colour;plate=juce::Image(juce::Image::ARGB,w,h,true);juce::Graphics art(plate);
                skellpreset::stage::Backdrop::softMist(art,w*.5f,h*.5f,w*.5f,h*.5f,tint,1.f);
            }
            juce::Graphics::ScopedSaveState state(g);g.setOpacity(opacity);
            g.drawImageAt(plate,juce::roundToInt(cx-w*.5f),juce::roundToInt(cy-h*.5f));
        }
    };
    MistPlate lowMist;std::array<MistPlate,9> floorMist;
    SkellStageBeam softBeam;
    std::array<juce::Image,Theme::paletteCount> floorPlates;
    unsigned imageBuilds=0;
    juce::Rectangle<float> floorGeometry;
    float floorScale=-1.f;
    skellpreset::stage::Backdrop backdrop;
    skellpreset::stage::Performer performer;
    SkellPresetAudioProcessor& processor;
    bool audioFresh=false;
    MeterEnvelope inputMeter,outputMeter;
    float activityLevel=0.f,crowdPhase=0.f,vocalActivity=0.f;
    skellpreset::stage::StageClock stageClock;
    std::array<float,128> cachedSignal{};
    std::array<float,160> waveEnvelope{};
    std::array<skellpreset::stage::ProjectionLight,9> projectionHaze;
    std::array<skellpreset::stage::ProjectionLight,5> projectionGround;
    skellpreset::stage::ProjectionLight projectionColumn,projectionKey,emitterHalo;
    unsigned standbyFrame=0;
    float projectionVisibility=1.f;
    std::atomic<float>* bypassMode=nullptr;
    skellpreset::stage::HologramResponse projection;
    std::array<std::atomic<float>*,4> projectionMacros{};
    skellpreset::visual::LiveSpectrumAnalyzer stageAnalyzer;
    std::array<float,skellpreset::visual::LiveSpectrumAnalyzer::bands> stageBands{};
    unsigned spectrumTick=0,lastAnalyzedScope=0;

    // Crowd figures are generated once and reused every frame. Keeping the
    // geometry data here avoids per-frame hashing; artwork is cached per size/theme and the
    // same figure keeps the same pose, depth and phone light across repaints.
    struct CrowdFigure {
        float x=0.f,height=26.f,headRatio=.115f,phase=0.f,rate=1.f,sizeJitter=1.f;
        float yJitter=0.f,tilt=0.f,turn=.5f;
        int layer=0,pose=0;
        float phone=0.f;
        bool phoneSide=false;
    };
    static constexpr int crowdLayers=4;
    static constexpr int crowdCount=136;
    std::array<CrowdFigure,crowdCount> crowd{};
    bool crowdBuilt=false;
    std::array<std::array<juce::Image,crowdCount>,Theme::paletteCount> crowdPalettes{};
    float crowdCacheDepth=-1.f;
    void ensureCrowd() {
        if(crowdBuilt)return;
        crowdBuilt=true;
        int index=0;
        // Slots per row, farthest (top) to nearest (bottom). Distant rows hold
        // more people at a tighter spacing; near rows are wider and sparser,
        // which is what sells the perspective.
        constexpr int perRow[crowdLayers]{44,38,31,23};
        constexpr float spread[crowdLayers]{1.02f,1.08f,1.16f,1.28f};
        for(int layer=0;layer<crowdLayers && index<crowdCount;++layer) {
            const int people=perRow[layer];
            for(int i=0;i<people && index<crowdCount;++i,++index) {
                auto& f=crowd[(size_t)index];
                const int seed=layer*997+i*131;
                auto rnd=[seed](int offset){ return skellpreset::stage::hash01(seed+offset); };
                f.layer=layer;
                // Staggered spacing with deterministic jitter avoids a grid,
                // and the wider near rows bleed past the stage edges.
                const float even=(i+.5f+(rnd(0)-.5f)*1.40f)/people;
                f.x=.5f+(even-.5f)*spread[layer];
                // Height is a modest jitter around the row size; the skull is
                // always a small fraction of the figure so nobody reads as a
                // giant balloon head.
                f.height=24.f+rnd(7)*12.f;
                f.headRatio=.075f+rnd(17)*.042f;
                f.sizeJitter=.69f+rnd(27)*.60f;
                f.phase=rnd(37)*6.2831f;
                f.rate=.86f+rnd(47)*.34f;
                f.pose=(int)(rnd(57)*6.f)%6;
                f.turn=rnd(97);
                f.yJitter=(rnd(91)-.5f)*1.24f;
                f.tilt=(rnd(63)-.5f)*1.8f;
                // Phone lights thin out with distance so the pit glitters
                // toward the front rather than uniformly.
                const float chance=layer==3?.44f:layer==2?.32f:layer==1?.21f:.12f;
                if(rnd(67)<chance)f.phone=.5f+rnd(77)*.5f;
                f.phoneSide=rnd(87)>.5f;
            }
        }
    }
};
