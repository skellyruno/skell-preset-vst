#include "SlotEditor.h"
#include "HardwareLayout.h"
#include "SkellEffectIdentity.h"
#include "../chain/EffectRegistry.h"

namespace {
void meter(juce::Graphics& g,juce::Rectangle<float> r,float amount,
           const juce::String& name,const juce::String& value,bool vertical=false) {
    Theme::panelBox(g,r,6.f);
    Theme::text(g,name,(r.getHeight()<60.f?r.reduced(12.f,6.f).withWidth(r.getWidth()*.48f):r.reduced(12.f,8.f)).withHeight(19.f).toNearestInt(),r.getHeight()<60.f?9.f:10.5f,Theme::muted,true);
    auto rail=r.reduced(15.f,36.f);
    if(vertical)rail=rail.withWidth(20.f).withCentre({r.getCentreX(),r.getCentreY()});
    else if(r.getHeight()<60.f)rail={r.getX()+15.f,r.getBottom()-12.f,r.getWidth()-30.f,6.f};
    else rail=rail.withHeight(15.f).withY(r.getCentreY()-3.f);
    constexpr int segments=26;
    const float level=juce::jlimit(0.f,1.f,amount);
    // Recessed meter glass; no change to measured amount or scale.
    g.setColour(Theme::bg.withAlpha(.92f));g.fillRoundedRectangle(rail.expanded(3.f,3.f),2.f);
    g.setColour(Theme::stroke.withAlpha(.55f));g.drawRoundedRectangle(rail.expanded(3.f,3.f),2.f,.7f);
    for(int i=0;i<segments;++i) {
        const float f=(float)i/(float)segments;
        const auto lit=i>23?Theme::red:i>19?Theme::amber:Theme::green;
        // Only actual signal level uses clipping colours; gain reduction
        // uses a uniform amber scale rather than implying audio clipping.
        const auto ink=name=="REDUCTION"?Theme::amber:lit;
        g.setColour(f<level?ink.withAlpha(.87f):Theme::stroke.withAlpha(.29f));
        if(vertical) {
            const float h=rail.getHeight()/segments;
            g.fillRoundedRectangle(rail.getX(),rail.getBottom()-(i+1)*h,rail.getWidth(),h-2.f,1.f);
        } else {
            const float w=rail.getWidth()/segments;
            g.fillRoundedRectangle(rail.getX()+i*w,rail.getY(),w-2.f,rail.getHeight(),1.f);
        }
    }
    Theme::fittedText(g,value,{(int)(r.getHeight()<60.f?r.getCentreX():r.getX()+8.f),(int)(r.getHeight()<60.f?r.getY()+3.f:r.getBottom()-28.f),(int)(r.getHeight()<60.f?r.getWidth()*.5f-8.f:r.getWidth()-16.f),22},
                      r.getHeight()<60.f?12.f:15.f,Theme::white,true,juce::Justification::centred);
}
void reductionNeedle(juce::Graphics& g,juce::Rectangle<float> r,float db,bool active){
    Theme::panelBox(g,r,6.f);
    auto glass=r.reduced(5.f);
    g.setGradientFill(juce::ColourGradient(Theme::panelAlt.interpolatedWith(Theme::amber,.105f),glass.getTopLeft(),Theme::bg,glass.getBottomRight(),false));
    g.fillRoundedRectangle(glass,4.f);
    g.setColour(Theme::amber.withAlpha(.28f));g.drawRoundedRectangle(glass,4.f,.8f);
    Theme::fittedText(g,"REDUCTION / dB",glass.withHeight(20.f).toNearestInt(),10.5f,Theme::muted,true,juce::Justification::centred);
    const float cx=glass.getCentreX(),cy=glass.getY()+glass.getHeight()*.71f;
    const float radius=std::min(glass.getWidth()*.46f,glass.getHeight()*.49f);
    constexpr float a0=-1.12f,a1=1.12f;
    const auto pt=[&](float angle,float rad){return juce::Point<float>{cx+std::sin(angle)*rad,cy-std::cos(angle)*rad};};
    juce::Path arc;arc.addCentredArc(cx,cy,radius,radius,0.f,a0,a1,true);
    g.setColour(Theme::amber.withAlpha(.53f));g.strokePath(arc,juce::PathStrokeType(1.1f));
    for(int n=0;n<=12;++n){const float a=a0+(a1-a0)*n/12.f;const auto i=pt(a,radius-(n%3==0?7.f:3.5f)),o=pt(a,radius);
        g.setColour(Theme::muted.withAlpha(n%3==0?.95f:.45f));g.drawLine(i.x,i.y,o.x,o.y,n%3==0?1.f:.65f);
        if(n%3==0){const auto label=pt(a,radius-16.f);Theme::text(g,juce::String(n*2),{(int)label.x-12,(int)label.y-6,24,12},9.f,Theme::muted,false,juce::Justification::centred);}}
    if(active){const float a=a0+(a1-a0)*juce::jlimit(0.f,1.f,db/24.f);const auto tip=pt(a,radius-8.f);g.setColour(Theme::amber.withAlpha(.15f));g.drawLine(cx,cy,tip.x,tip.y,4.f);g.setColour(Theme::amber);g.drawLine(cx,cy,tip.x,tip.y,1.6f);}
    g.setColour(Theme::stroke.brighter(.25f));g.fillEllipse(cx-4.f,cy-4.f,8.f,8.f);g.setColour(Theme::bg);g.fillEllipse(cx-2.f,cy-2.f,4.f,4.f);
    Theme::fittedText(g,active?juce::String(db,1)+" dB":"STANDBY",glass.withTrimmedTop(glass.getHeight()*.77f).toNearestInt(),15.f,active?Theme::amber:Theme::muted,true,juce::Justification::centred);
}

}

void SlotEditor::paintHardware(juce::Graphics& g,int type) {
    using namespace skellpreset::face;
    const auto panel=juce::Rectangle<float>(19.f,142.f,868.f,378.f);
    skellpreset::identity::chassis(g,panel,skellpreset::identity::plate(type).form);
    // Independent instrument banks on the dual pitch/formant and three-band
    // faces. Recessed borders sit behind the unchanged JUCE hit targets.
    if(type==30){
        for(float x:{57.f,422.f})skellpreset::identity::chassis(g,{x,150.f,320.f,360.f},skellpreset::identity::Form::pitch);
    }else if(type==17){
        for(int band=0;band<4;++band){const float x=28.f+band*216.f;g.setColour(Theme::bg.withAlpha(.24f));g.fillRoundedRectangle(x,155.f,209.f,314.f,6.f);g.setColour(Theme::stroke.withAlpha(.46f));g.drawRoundedRectangle(x,155.f,209.f,314.f,6.f,.8f);}
    }
    auto labels=titlesForHardware(type);
    for(int i=0;i<4;++i) {
        if(!visible(type,i))continue;
        const auto r=control(type,i);
        const auto& id=skellpreset::identity::plate(type);
        if(wideInstrument(type)||type==2||type==36||type==5||type==6||limiter(type)||type==48){
            const auto well=r.toFloat().expanded(3.f,4.f);
            const auto tint=skellpreset::identity::accent(id.form);
            g.setGradientFill(juce::ColourGradient(Theme::bg.withAlpha(.17f),well.getTopLeft(),Theme::panelAlt.withAlpha(.15f),well.getBottomRight(),false));
            g.fillRoundedRectangle(well,5.f);g.setColour(Theme::stroke.withAlpha(.42f));g.drawRoundedRectangle(well,5.f,.75f);
            g.setColour(tint.withAlpha(.24f));g.drawHorizontalLine((int)well.getBottom()-2,well.getX()+8.f,well.getRight()-8.f);
        }
        Theme::fittedText(g,labels[(size_t)i].toUpperCase(),
            {r.getX()-3,r.getY()-25,r.getWidth()+6,20},12.f,Theme::white,true,juce::Justification::centred);
    }
    const float peak=processor.getSlotPeak(slot);
    const float db=skellpreset::dsp::gainToDb(peak);
    const float level=juce::jlimit(0.f,1.f,(db+60.f)/60.f);
    const float reduction=processor.getSlotGainReductionDb(slot);
    const auto output=peak>0.00001f?juce::String(db,1)+" dBFS":juce::String("-inf dBFS");
    const auto gr=juce::String(reduction,1)+" dB";
    const bool active=livePanel.hasFreshCapture();
    const auto levelName=active?"OUTPUT":"LAST PEAK";
    const auto grName=active?"REDUCTION":"LAST GR";
    if(limiter(type)) {
        meter(g,{754.f,177.f,106.f,310.f},active?level:0.f,levelName,output,true);
        meter(g,{61.f,471.f,639.f,43.f},active?reduction/24.f:0.f,grName,gr);
    } else if(type==48) {
        meter(g,{60.f,471.f,385.f,43.f},active?level:0.f,levelName,output);
        meter(g,{461.f,471.f,385.f,43.f},active?reduction/24.f:0.f,grName,gr);
    } else if(dynamics(type)) {
        // Wide reduction meter above the two timing controls. Atomic telemetry
        // comes from this slot's actual envelope, never a transfer-curve proxy.
        const bool measured=type==2 || type==36 || type==43;
        if(type==2 || type==36){
            livePanel.paintCompressorTransfer(g,{42.f,154.f,270.f,182.f},processor,slot,type);
            livePanel.paintHistory(g,{324.f,154.f,356.f,182.f},true);
            reductionNeedle(g,{690.f,154.f,170.f,182.f},livePanel.measuredReductionDb(),active);
        }else livePanel.paintHistory(g,{548.f,169.f,306.f,88.f},measured);
        if(type==36)Theme::text(g,"SOFT KNEE",{430,107,116,20},11.5f,Theme::white,true);
    } else if(type==4 || type==29) {
        livePanel.paintHistory(g,{342.f,170.f,496.f,83.f},false);
        const bool fresh=livePanel.hasFreshCapture();
        const bool open=fresh && peak>.0001f;
        g.setColour(open?Theme::green:Theme::stroke);
        g.fillEllipse(330.f,485.f,6.f,6.f);
        Theme::text(g,!fresh?"WAITING FOR AUDIO":open?"OUTPUT PRESENT":"OUTPUT SILENT",{346,477,470,22},11.f,Theme::muted,true);
    } else if(type==11 || type==28) {
        const float hz=type==11?3500.f+8000.f*processor.getSlotParam(slot,0):
            1800.f+6200.f*processor.getSlotParam(slot,0);
        livePanel.paintSibilance(g,{342.f,160.f,271.f,96.f},hz);
        meter(g,{624.f,171.f,214.f,81.f},active?(type==11?reduction/24.f:level):0.f,
              type==11?grName:levelName,type==11?gr:output);
    } else if(space(type)) {
        if(type==6)livePanel.paintSpace(g,{42.f,154.f,818.f,182.f});
        else {
            const auto glass=juce::Rectangle<float>(344.f,166.f,493.f,109.f);
            if(type==18)livePanel.paintSpace(g,glass);else livePanel.paintEchoInstrument(g,glass);
            // This is the measured slot output, not an isolated wet-return peak.
            meter(g,{66.f,478.f,215.f,37.f},livePanel.hasFreshCapture()?level:0.f,livePanel.hasFreshCapture()?"OUTPUT":"LAST PEAK",output);
        }
    } else if(type==30) {
        // The real parameter captions above the controls already identify
        // both channels; no duplicate PITCH / FORMANT engraving.
    } else if(type==17) {
        for(int band=0;band<3;++band) {
            const int x=45+band*216;
            Theme::text(g,juce::StringArray{"LOW","MID","HIGH"}[band],{x,166,180,28},18.f,Theme::green,true,
                        juce::Justification::centred);
        }
        Theme::text(g,"TIMING",{693,166,170,28},18.f,Theme::muted,true,juce::Justification::centred);
        meter(g,{64.f,476.f,771.f,39.f},active?level:0.f,levelName,output);
    } else if(type==44) {
        std::array<float,skellpreset::visual::LiveSpectrumCapture::capacity> input{},spectrumOutput{};
        processor.getLiveSpectrumInput(input);processor.getLiveSpectrumOutput(spectrumOutput);
        const auto inLevels=suiteSpectrumAnalyzer.analyze(input,processor.preparedAudioRate());
        const auto outLevels=suiteSpectrumAnalyzer.analyze(spectrumOutput,processor.preparedAudioRate());
        Theme::text(g,"RACK INPUT / OUTPUT",{42,410,180,14},9.f,Theme::muted,true);
        for(int band=0;band<skellpreset::visual::LiveSpectrumAnalyzer::bands;++band) {
            const float x=239.f+band*17.f;
            const float before=juce::jlimit(0.f,1.f,(skellpreset::dsp::gainToDb(inLevels[(size_t)band])+72.f)/72.f);
            const float after=juce::jlimit(0.f,1.f,(skellpreset::dsp::gainToDb(outLevels[(size_t)band])+72.f)/72.f);
            g.setColour(Theme::muted.withAlpha(.55f));g.fillRect(x,447.f-before*32.f,5.f,before*32.f);
            g.setColour(Theme::green.withAlpha(.6f));g.fillRect(x+6.f,447.f-after*32.f,5.f,after*32.f);
        }
        const char* returns[]{"MAGIC","SPACE","ATTACK","ATTITUDE","PRESENCE"};
        for(int i=0;i<5;++i) {
            const float rms=processor.getSuiteReturnRms(slot,i);
            const float fraction=juce::jlimit(0.f,1.f,(skellpreset::dsp::gainToDb(rms)+55.f)/55.f);
            meter(g,{43.f+165.f*i,460.f,156.f,49.f},active?fraction:0.f,returns[i],
                  active?(rms>.00001f?juce::String(skellpreset::dsp::gainToDb(rms),1)+" dBFS":"-inf dBFS"):juce::String("NO SIGNAL"));
        }
    } else if(type==31 || type==40 || type==42) {
        meter(g,{65.f,477.f,773.f,38.f},active?level:0.f,levelName,output);
    } else if(saturator(type)) {
        // Dedicated saturation face. Drive and Character are the only two
        // parameters the DSP reads, so the centre of the panel is a truthful
        // tanh transfer curve computed from the same drive/blend the audio
        // path uses, not a decorative ring.
        const float driveParam=processor.getSlotParam(slot,0);
        const float character=processor.getSlotParam(slot,1);
        const float macroGrit=processor.state.getRawParameterValue("macro4")->load();
        const float drive=std::pow(10.f,(driveParam*24.f+10.f*(macroGrit-.5f))/20.f);
        const float blend=.5f+character;
        const float denom=std::max(.5f,drive*.6f);
        const auto screen=juce::Rectangle<float>(42.f,154.f,270.f,182.f);
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff070d0a),screen.getTopLeft(),
            juce::Colour(0xff020504),screen.getBottomRight(),false));
        g.fillRoundedRectangle(screen,7.f);
        g.setColour(Theme::stroke.withAlpha(.55f));
        g.drawRoundedRectangle(screen,7.f,1.f);
        // Graticule plus the 1:1 reference diagonal.
        const auto plot=juce::Rectangle<float>(54.f,179.f,246.f,145.f);
        g.setColour(Theme::stroke.withAlpha(.22f));
        for(int line=1;line<4;++line) {
            const float f=(float)line/4.f;
            g.drawVerticalLine((int)(plot.getX()+plot.getWidth()*f),plot.getY(),plot.getBottom());
            g.drawHorizontalLine((int)(plot.getY()+plot.getHeight()*f),plot.getX(),plot.getRight());
        }
        g.setColour(Theme::muted.withAlpha(.26f));
        g.drawLine(plot.getX(),plot.getBottom(),plot.getRight(),plot.getY(),.9f);
        // Drawn transfer function matching tanh(x*drive*blend)/denom. The
        // Both axes are fixed to +/-1 full scale; the model and measured
        // slot I/O now share the same physical scale.
        const float yScale=plot.getHeight()*.5f;
        juce::Path curve;
        for(int i=0;i<=96;++i) {
            const float t=(float)i/96.f;
            const float inLevel=t*2.f-1.f;
            const float outLevel=std::tanh(inLevel*drive*blend)/denom;
            const float x=plot.getX()+plot.getWidth()*t;
            const float y=juce::jlimit(plot.getY(),plot.getBottom(),
                                       plot.getCentreY()-outLevel*yScale);
            if(i==0)curve.startNewSubPath(x,y);else curve.lineTo(x,y);
        }
        g.setColour(juce::Colour(0xffc77996).withAlpha(.16f));
        g.strokePath(curve,juce::PathStrokeType(6.f,
            juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        g.setColour(juce::Colour(0xffc77996).withAlpha(.90f));
        g.strokePath(curve,juce::PathStrokeType(2.f,
            juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        // Overlay actual paired samples with a fixed full-scale axis. Keep the
        // normalized core model in its own legend so users can distinguish it.
        livePanel.paintDriveTransferTrace(g,plot);
        Theme::text(g,"CORE SHAPE / LIVE I/O +/-1",{54,159,246,16},10.f,Theme::muted,true);
        livePanel.paintDriveSpectrum(g,{326.f,154.f,534.f,182.f});
    } else {
        // Individual instrument glass and typography. All plotted values
        // still originate from the selected slot's measured telemetry.
        using Form=skellpreset::identity::Form;
        const auto& id=skellpreset::identity::plate(type);
        const auto ink=skellpreset::identity::accent(id.form);
        using Scope=SkellLiveEffectPanel::ScopeMode;
        const bool temporal=id.form==Form::pulse || type==14 || type==21 || type==47;
        const bool spectral=!temporal && (id.form==Form::spectrum||id.form==Form::radio||id.form==Form::forge||id.form==Form::curve||id.form==Form::vocal);
        const bool history=id.form==Form::press||id.form==Form::gate||id.form==Form::ceiling;
        const auto mode=spectral?Scope::spectrum:temporal?Scope::waveform:Scope::stereo;
        const bool wide=wideInstrument(type);
        const auto instrument=wide?juce::Rectangle<float>(42.f,154.f,818.f,type==59?350.f:182.f):
            type==8?juce::Rectangle<float>(324.f,165.f,536.f,327.f):juce::Rectangle<float>(238.f,165.f,430.f,327.f);
        skellpreset::identity::chassis(g,instrument,id.form);
        const float x=instrument.getX(),y=instrument.getY(),w=instrument.getWidth(),h=instrument.getHeight();
        const bool fresh=livePanel.hasFreshCapture();
        skellpreset::identity::sigil(g,{x+13.f,y+9.f,wide?17.f:23.f,wide?17.f:23.f},id.form,ink.withAlpha(.85f));
        Theme::fittedText(g,id.function,{(int)x+45,(int)y+4,(int)w-(wide?290:65),wide?26:34},wide?12.f:14.f,Theme::white,true);
        if(wide){
            // Compact status meter shares the header rail, leaving the entire
            // instrument width available for the measured time/frequency plot.
            const auto rail=juce::Rectangle<float>(x+w-214.f,y+13.f,104.f,6.f);
            g.setColour(Theme::bg);g.fillRoundedRectangle(rail,2.f);g.setColour(Theme::stroke.withAlpha(.55f));g.drawRoundedRectangle(rail,2.f,.7f);
            if(fresh){g.setColour(ink.withAlpha(.85f));g.fillRoundedRectangle(rail.withWidth(level*rail.getWidth()),2.f);}
            Theme::fittedText(g,(fresh?juce::String("OUT "):juce::String("LAST "))+output,{(int)(x+w-102),(int)y+3,92,24},10.f,Theme::muted,true,juce::Justification::centredRight);
            auto glass=juce::Rectangle<float>(x+10.f,y+32.f,w-20.f,h-42.f);
            if(history)livePanel.paintHistory(g,glass,false);
            else livePanel.paintInstrumentScope(g,glass,mode,ink);
        }else{
            g.setColour(ink.withAlpha(.26f));g.drawHorizontalLine((int)y+43,x+13.f,x+w-13.f);
            auto glass=juce::Rectangle<float>(x+14.f,y+57.f,w-28.f,208.f);
            if(history)livePanel.paintHistory(g,glass,false);
            else livePanel.paintInstrumentScope(g,glass,mode,ink);
            meter(g,{x+14.f,y+h-51.f,w-28.f,41.f},fresh?level:0.f,fresh?"OUTPUT":"LAST PEAK",output);
        }

    }
}
